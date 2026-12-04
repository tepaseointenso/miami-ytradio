# Changelog

## v1.0.4 (unreleased)

### Added
- **Shuffle.** A new button on the settings page plays the playlist in random order, with no repeats until every
  song has played. **R2** / **L2** follow the same order, songs added later are mixed in, and the setting is kept
  after restarting the payload. With shuffle on, a newly loaded playlist starts at a random song.

### Changed
- **Faster R2 / L2.** Each press now shows the next song's name on the wheel at once, and the music changes 0.5 s
  after the last press. You can press R2 or L2 several times in a row to skip ahead quickly.
- **Live title** (`live_label=1`): the wheel's text now changes on every press, with no waiting between updates.
  A very short cut in the music on each press remains.
- Sending a newer version while the game is running now also replaces the code injected into the game safely.

### Fixed
- The **Copy** button for the YouTube sign-in code now works when the page is opened by the console's address
  (plain http). If the browser still refuses, the code is selected so you can copy it by hand.
- The game could crash when changing songs with R2 / L2 on the open wheel, especially with the character's
  headphones on.

## v1.0.3

- Works together with the **Gyro aim** and **No clothing** patches from Patch Manager.
- VI-Patch compatibility table in the README.

## v1.0.2

- Starts on firmware that lacks `sceAppInstUtil` (for example 13.40).

## v1.0.1

- Startup and error notifications.
- Audio-only FFmpeg: the payload went from 35.6 MB to 10.7 MB.

## v1.0.0

- First public release.
