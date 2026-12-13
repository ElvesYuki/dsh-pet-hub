#pragma once

#include "voice_capture.h"
#include "music_player.h"
#if PET_CHAT_PREVIEW
#include "voice_chat.h"
#endif

namespace round_audio {
#if PET_MUSIC_AB
// Borrow verified, immutable PSRAM tracks for the worker lifetime.
void start(std::array<std::span<const uint8_t>, 2> tracks);
#else
void start();
#endif
bool available();
bool enabled();
bool set_enabled(bool value);
int volume_level();
void step_volume(bool up);
bool button();
void toggle_music();
void skip_music(bool forward);
void select_music(unsigned track);
void stop_music();
MusicPosition music_position();
unsigned music_blocks(unsigned track);
void service_music();
unsigned music_level();
bool arm_voice_comparison();
bool begin_voice();
void release_voice();
void cancel_voice();
VoiceState voice_state();
#if PET_CHAT_PREVIEW
bool begin_chat();
void release_chat();
void cancel_chat();
ChatState chat_state();
#endif
#if PET_VOICE_WAKE
void listen_for_wake(bool enabled);
bool take_voice_wake();
#endif
void disconnect();
void presented(unsigned role, unsigned action);
} // namespace round_audio
