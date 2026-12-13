#!/bin/sh
set -eu
if [ "$#" -ne 1 ]; then
  echo 'Usage: sh firmware/tools/test-host.sh WORK_DIR' >&2
  exit 2
fi
: "${IDF_PATH:?Activate ESP-IDF 6.0.2}"
firmware=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
main="$firmware/devices/esp32s3-touch-amoled-175c/main"
board="$firmware/devices/esp32s3-touch-amoled-175c/board/round_display"
tests="$firmware/tests"
host_cxx=${CXX:-clang++}
if [ -z "${CXX:-}" ] && [ "$(uname -s)" = Darwin ]; then
  host_cxx=/usr/bin/clang++
fi
mkdir -p -- "$1"
work=$(mktemp -d "$1/firmware-host.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
# The SDK error types need a config header even when testing only host policy.
printf '%s\n' '#pragma once' > "$work/sdkconfig.h"
for name in music_screen music_toys transition_decode frame_region voice_capture voice_chat wake_listening audio_cue daily_policy device_lan_address_lookup device_lan_discovery feeding focus_menu aquarium lift_wake motion_gesture \
  playful_interactions sleep_wake display_policy touch_gesture; do
  "$host_cxx" -std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined \
    -DVP8_PLAYFUL_INTERACTIONS=1 \
    -I "$main" -I "$board/include" -I "$(dirname "$board")/round_audio/include" \
    -I "$firmware/components/protocol/include" -I "$firmware/components/playback/include" \
    -I "$work" -I "$IDF_PATH/components/esp_common/include" -I "$tests/fixtures" \
    "$tests/${name}_test.cpp" -o "$work/$name"
  "$work/$name"
  printf '%s\n' "$name passed"
done

python3 "$main/../board/round_audio/sounds/render_music.py" "$work/music" --pcm
"$host_cxx" -std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I "$main" -I "$(dirname "$board")/round_audio/include" "$tests/music_player_test.cpp" -o "$work/music_player"
"$work/music_player" "$work/music/grove.ima" "$work/music/breeze.ima"
echo 'music_player passed'
for ab in 0 1; do
  "$host_cxx" -std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined \
    -DPET_RESOURCES=1 -DPET_STORAGE_V2=1 -DPET_MUSIC_AB="$ab" \
    -I "$main" -I "$(dirname "$board")/round_audio/include" "$tests/music_player_test.cpp" -o "$work/music_resources"
  "$work/music_resources" "$work/music/grove.ima" "$work/music/breeze.ima" "$work/music/grove.pcm" "$work/music/breeze.pcm"
  echo "music_resources (comparison=$ab) passed"
done

for name in playback_control_test playback_loopback; do
  "$host_cxx" -std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined \
    -I "$main" -I "$firmware/components/protocol/include" \
    "$main/playback_control.cpp" "$tests/$name.cpp" -o "$work/$name"
done
"$work/playback_control_test"
python3 "$tests/test_playback_loopback.py" "$work/playback_loopback"

"$host_cxx" -std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -DPET_RESOURCES=1 -DPET_STORAGE_V2=1 -I "$main" -I "$firmware/components/protocol/include" \
  "$tests/resource_store_test.cpp" -o "$work/resource_store"
"$work/resource_store"
echo 'resource_store passed'
