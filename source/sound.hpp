#pragma once

// Discreet UI navigation sounds (Switch audio output, generated tones only,
// no audio files). Registered as Aurore's AudioPlayer so focus moves, clicks
// and back actions play a soft short tone. Switchable in Settings
// (sound_enabled in config.ini). Tones are appended to the audio output from
// the calling thread (no worker thread); if the audio output cannot be
// opened, the player stays silent: the UI never fails because of sound.

namespace alkuone::sound {

// Register the player and apply the on/off setting. Safe to call once.
void init(bool enabled);
// Turn sounds on or off (takes effect immediately).
void setEnabled(bool enabled);
bool enabled();

} // namespace alkuone::sound
