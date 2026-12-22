# DRM3R

A drummer for your iPad DAW. DRM3R is an AUv3 **MIDI FX** plugin: it makes no sound itself, it plays the drum sampler that comes after it.

11 genres, 3 drummers in each. Every drummer has their own take on the genre's 15 grooves plus 10 grooves nobody else plays: 825 in all, and each one can be reshuffled.

## Install (Windows PC, no Mac)

1. Download [`DRM3R.ipa`](https://github.com/maxxpower18/drm3r/raw/builds/DRM3R.ipa), always the latest build that passed every check.
2. On the iPad, turn on **Settings > Privacy & Security > Developer Mode**.
3. Sideload the `.ipa` with Sideloadly. If it offers to remove app extensions or PlugIns, **don't**: the plugin *is* the extension.
4. Trust your Apple ID under **Settings > General > VPN & Device Management**.
5. Open the DRM3R app once, so iPadOS notices the plugin. The app has a small built-in kit, so **Preview** makes sound there.

With a free Apple ID the install lasts 7 days; sideload again over the top to renew it.

## Use it

Put DRM3R in the MIDI FX slot of the track that holds your drum sampler, and press play.

- **Slots**: 20 grooves with names. Keys C2 to G3 switch between them (G#3 = fill, A3 = stop). Arrange a song with a MIDI clip of slot notes, or tap slots live; a tapped slot waits for the next bar.
- **Shuffle**: a new variation of the same groove by the same drummer. **Back** returns to the one before.
- **Pad**: right is busier, up is louder. The knobs below shape swing, feel, humanize, dynamics, ghost notes, hats and fills.
- **Your own kick and snare**: tap steps in the Kick or Snare row. High in the step is an accent, low is soft. The drummer keeps playing everything else.
- **Mute** a part by tapping its name; tap the triangle to hear that drum.
- **Drag**: choose how many bars, then hold the purple bar and drag it to a track. Tap it to share the file instead.
- **Drummer off**: once your clips are on the track, switch the drummer off. Your own MIDI then plays straight through to the sampler.
- **Kit map**: pick a drum, tap pads until you hear it, then Next drum.

## How it is built

`Source/engine` is plain C++ with no dependencies: the grooves (`content/`), the performer (feel, touch, fills) and the real-time player. `tests` checks that every groove is unique and playable with two hands, among other things. `Source/plugin` is the JUCE plugin and screen. `tools/SimHost` loads the finished AUv3 in an iPad simulator on every build.

Fonts: Big Shoulders Display and Barlow (SIL Open Font License, see `Assets`).
