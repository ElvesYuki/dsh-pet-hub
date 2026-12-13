#!/bin/sh
set -eu

if [ "$#" -lt 3 ] || [ "$#" -gt 12 ]; then
  echo 'Usage: sh firmware/tools/build-device.sh BUILD_DIR MUSE_CHECKOUT FIRMWARE_VERSION [--audio-cues] [--music-ab] [--chat-preview] [--voice-wake] [--aquarium] [--storage-v2|--resources] [--feeding-assets DIRECTORY] [--frame-regions RESOURCE_IMAGE]' >&2
  exit 2
fi
firmware=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
require_dir() {
  CDPATH='' cd -- "$1" && pwd
}
mkdir -p "$1"
build_dir=$(require_dir "$1")
muse=$(require_dir "$2")
version=$3
audio=OFF
music_ab=OFF
chat=OFF
wake=OFF
aquarium=OFF
storage=OFF
resources=OFF
feeding=
image=
regions=OFF
shift 3
while [ "$#" -gt 0 ]; do
  case "$1" in
    --music-ab) music_ab=ON; shift ;;
    --audio-cues) audio=ON; shift ;;
    --chat-preview) chat=ON; shift ;;
    --voice-wake) wake=ON; shift ;;
    --storage-v2|--resources)
      [ "$storage" = OFF ] || exit 2
      storage=ON
      if [ "$1" = --resources ]; then resources=ON; fi
      shift ;;
    --aquarium) aquarium=ON; shift ;;
    --frame-regions) image=$2; shift 2 ;;
    --feeding-assets)
      [ "$#" -ge 2 ] && [ -n "$2" ] || exit 2
      feeding=$(require_dir "$2")
      shift 2 ;;
    *) echo "Unknown build option: $1" >&2; exit 2 ;;
  esac
done
# IDF keeps sdkconfig across reconfiguration. Never combine a stale table with a new reader.
if [ -f "$build_dir/sdkconfig" ]; then
  layout=partitions.csv
  if [ "$storage" = ON ]; then layout=partitions.storage.csv; fi
  if [ "$resources" = ON ]; then layout=partitions.resources.csv; fi
  if ! grep -Fxq "CONFIG_PARTITION_TABLE_CUSTOM_FILENAME=\"config/$layout\"" "$build_dir/sdkconfig"; then
    echo 'Flash layout differs from sdkconfig. Use a fresh build directory.' >&2
    exit 2
  fi
fi
if [ -n "${IDF_PATH:-}" ]; then
  PATH="$IDF_PATH/tools:$PATH"
  export PATH
fi
if [ -n "$image" ]; then
  [ "$resources" = ON ] && [ "$aquarium" = ON ] || exit 2
  python3 "$firmware/tools/frame_regions.py" "$image" > "$build_dir/regions.inc.tmp"
  mv "$build_dir/regions.inc.tmp" "$build_dir/regions.inc"
  regions=ON
fi
exec idf.py -C "$firmware/devices/esp32s3-touch-amoled-175c" -B "$build_dir" \
  -D IDF_TARGET=esp32s3 -D "PET_FRAME_REGIONS=$regions" -D "VP8_MUSE=$muse" -D "VP8_OTA_VERSION=$version" \
  -D VP8_PIPELINE=ON -D VP8_VISUAL_PROBE=ON -D VP8_FLASH_PROBE=ON -D VP8_RETAINED=ON -D VP8_FAST_TOUCH=ON \
  -D VP8_OTA=ON -D VP8_BOOT_PAIRING=ON -D VP8_USB_ENROLL=ON -D VP8_BATTERY_QUERY=ON -D VP8_SENSOR_QUERY=ON \
  -D VP8_LOCAL_MOTION=ON -D VP8_SLEEP_WAKE=ON -D VP8_LIFT_WAKE=ON -D VP8_FOCUS_MENU=ON \
  -D VP8_DESKTOP_INTERNET=ON -D VP8_VPC1_LAN=ON -D VP8_TOUCH_SWIPE=ON -D VP8_PLAYFUL_INTERACTIONS=ON \
  -D "PET_MUSIC_AB=$music_ab" -D "PET_AUDIO_CUES=$audio" -D "PET_CHAT_PREVIEW=$chat" -D "PET_VOICE_WAKE=$wake" -D "PET_AQUARIUM=$aquarium" \
  -D "PET_RESOURCES=$resources" -D "PET_STORAGE_V2=$storage" -D "PET_FEEDING_INPUT=$feeding" build
