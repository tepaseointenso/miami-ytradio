# Changelog

## Unreleased

- 🎚️ **Audio quality setting** on the settings page: Auto, High (Opus ~130-160 kbps), Normal (~70 kbps) or Low
  (~50 kbps). Auto uses High and steps down when songs download slowly. It is kept across restarts, and the page shows
  the bitrate of the song playing.

## v1.0.4

- 📻 **Works on the radios in the game world.** The radios you find around the map now play the station with the
  song, the artist and the controls, just like the radio wheel.
- 🔀 **Shuffle.** Plays the playlist in random order, with no repeats. Turn it on from the settings page or with
  **□ Square** on the wheel, which shows whether it is on.
- 🎵 **Looks like the game's own stations.** The playlist name on top, the song and artist below in the smaller font,
  and the L2 / R2 controls underneath. The text changes at once when you press R2 or L2.
- 🛠️ **Fixed crashes when changing songs.** The game could close when skipping songs, or on its own after a while.
- The **Copy** button for the YouTube sign-in code works again.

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
