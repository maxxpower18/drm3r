# DRM3R

A drummer for your iPad DAW. DRM3R is an AUv3 **MIDI FX** plugin: it makes no sound itself, it plays the drum sampler that comes after it.

11 genres, 3 drummers in each. Every drummer has their own take on the genre's 15 grooves plus 10 grooves nobody else plays: 825 in all, and each one can be reshuffled.

## Install (Windows PC, no Mac)

1. Download [`DRM3R.ipa`](https://github.com/maxxpower18/drm3r/raw/builds/DRM3R.ipa), always the latest build.
2. On the iPad, turn on **Settings > Privacy & Security > Developer Mode**.
3. Sideload the `.ipa` with Sideloadly. If it offers to remove app extensions or PlugIns, **don't**: the plugin *is* the extension.
4. Trust your Apple ID under **Settings > General > VPN & Device Management**.
5. Open the DRM3R app once, so iPadOS notices the plugin. The app has a small built-in kit, so **Preview** makes sound there.

With a free Apple ID the install lasts 7 days; sideload again over the top to renew it.

## Use it

Put DRM3R in the MIDI FX slot of the track that holds your drum sampler, and press play.

- **Slots**: 20 grooves with names. Keys C2 to G3 switch between them (G#3 = fill, A3 = stop). Arrange a song with a MIDI clip of slot notes, or tap slots live; a tapped slot waits for the next bar.
- **Song**: opens the song builder; tap **Song** again or **Done** to close it. Tap slots to line them up, drag parts to reorder them, and tap a part to set its length. **Suggest** makes a song from your slot names. The drummer leads into each next part: a bigger build into a louder one, a pull-back into a quieter one, or choose it yourself. End with one hit, a big finish or nothing. Then drag the purple bar to get the whole drum track as one clip, or turn on **Play with my project** and the song follows your DAW from the bar you choose.
- **Shuffle**: a new variation of the same groove by the same drummer. **Back** returns to the ones before. Close the **padlock** on a part to keep it while the rest is shuffled (hats and cymbals share one, so do toms and perc).
- **Star**: keeps the groove as you hear it, with its shuffle, pad and knob settings. **Favorites** lists them; tap one to put it in the current slot of any project.
- **Pad**: right is busier, left is simpler. Up is louder and looser (hats open up), down is softer and tighter (hats close, crashes become rides, accents drop more than ghost notes). The small ring marks the groove as written; double-tap to go back to it. The knobs below shape swing, feel, humanize, dynamics, ghost notes, hats and fills.
- **Your own kick and snare**: tap steps in the Kick or Snare row. High in the step is an accent, low is soft. The drummer keeps playing everything else.
- **Mute** a part by tapping its name; tap the triangle to hear that drum.
- **Drag**: next to the logo. Choose how many bars, then hold the purple bar and drag it to a track. Tap it to share the file instead.
- **Drummer off**: once your clips are on the track, switch the drummer off. Your own MIDI then plays straight through to the sampler.
- **Kit map**: nine basic drums. Pick one, tap pads until you hear it, then Next drum. Under **Extras** you can add up to eight more: name it, choose what it plays, tap its pad, switch it on or off. Parts for drums you don't have move to the nearest one you do. **Loudness** evens out a drum that is too loud or too quiet in your sampler; turning it up lifts soft hits the most, so accents keep their room. Save as many kit maps as you like.
- **Presets**: a snapshot of everything, or everything but the kit map when loading.

Presets, kit maps and favorites are stored with the plugin on the iPad, so every project sees them. Sideloading again over the top keeps them; deleting the app deletes them. Each project also saves its own copy of the full set-up. The standalone app keeps a separate list.

## How it is built

`Source/engine` is plain C++ with no dependencies: the grooves (`content/`), the performer (feel, touch, fills) and the real-time player. `tests` checks that every groove is unique and playable with two hands, among other things. `Source/plugin` is the JUCE plugin and screen. `tools/PluginCheck` drives the screen and tests presets, `tools/Audit` measures how human the playing is, and `tools/SimHost` loads the finished AUv3 in an iPad simulator on every build.

Fonts: Big Shoulders Display and Barlow (SIL Open Font License, see `Assets`).
