# Changelog

## v2.1

- **An optional iFruit phone app.** Install the radio as before. If FruitBasket is on your console, the radio adds
  the Miami YTRadio app to it by itself and keeps it up to date; without FruitBasket nothing changes. It is built for
  FruitBasket 0.3.8 and needs 0.2.9 or newer.
- **A new look for the phone app, like a real music player:** a big cover, a red progress bar with the times, a
  round play button, shuffle and endless radio buttons that light up, colored tiles to explore music, song lists with
  the song playing marked, and on/off switches in Settings.
- **The phone app in English and Spanish**, following the radio's language.
- **More on the phone:** your playlists, song and podcast search, GTA stations, recently played, YouTube links,
  moving and removing queue songs, likes, endless radio, song notices and connecting your YouTube account.
- **Lighter and steadier phone app.** It shows the radio's own cover and asks only for what is on screen, so it no
  longer downloads anything itself. The home screen widget shows the song's cover,
  and its progress bar and play button show the right state.
- **Covers in every list** of the phone app: the queue, your playlists, search, podcasts and suggestions.
- **Lists you scroll** instead of pages: go down the queue or any list and the next songs appear.
- **Suggestions in Explore:** it opens on playlists YouTube Music recommends, and the buttons on top switch to your
  playlists, search, podcasts, recent songs, GTA stations or a link.
- **Explore shows covers in a row,** like YouTube Music: suggestions, playlists, podcasts and GTA stations appear as
  big square covers you move through left and right. Search and recent songs stay as a list.
- **More songs on screen in the queue:** eight at a time, using the whole screen.
- **The GTA stations button lights up** when Explore opens on the stations.
- **A clearer phone player:** a volume bar that matches the rest of the app, and no more 15-second skip buttons.
- **The phone, the web page and the radio wheel control the same playback.**

### 🔧 Sound and other mods

- 🔊 **No more loud buzz when music can't keep up.** With a slow connection or a busy game, the music now fades out for
  a moment and fades back in, instead of turning into a harsh buzz or whistle. It also keeps more music ready.
- 📻 **No more blown-out volume when the station plays in many places at once.** The music stays at the volume you chose.
- 🏷️ **Song names next to other mods.** The name, artist and cover on the wheel can now be shown when another mod, such
  as FGNG's settings menu, uses the same part of the game. Before, the radio gave up on them and the wheel showed the
  game's own songs.
- 🧩 **The radio finds room more easily** when a frame generation mod takes most of the free space it needs to start.
- 🔁 **The radio tries again when another mod gets in its way at the start,** and tells you on screen if it can't start.
  Before, it stayed silent for the whole game without saying why.
- 💥 **Fixed a cause of random game crashes.** About one cover in eight could damage a bit of the game's memory when it
  was put on the radio wheel, and the game could close a moment or some minutes later. More covers meant more risk.
- 🛡️ **Safer reads of the game's memory.** The radio no longer reads the game's graphics memory in a way that could crash
  the whole console while the game loads. Thanks to FruitBasket 0.3.8 for finding it.
- ⏭️ **Choosing a song no longer gets stuck.** When YouTube was slow to answer, a new choice waited for the previous
  songs to finish loading. Now the song you choose starts loading right away.

## v2.0

### 🎧 Podcasts

- **Podcasts play like a station.** A new *Podcasts* tab on the page searches YouTube Music podcasts; tap one and it
  plays on the radio. A YouTube Music podcast link (or a playlist of its episodes) pasted in *Paste a link* works too.
- 🖼️ **The podcast's cover on the wheel**, with the podcast's name and the episode playing under it.
- ⏭️ **R2 / L2 change episode**, on the wheel and with *Next* / *Previous* on the page. With shuffle off the episodes
  play in order; with it on, R2 picks a random one.
- 📋 **The queue lists the episodes** ("20 episodes" instead of "20 songs"), and the radio remembers the episode you
  were on after restarting the game.

### 🌐 Language

- **The radio speaks the game's language.** The wheel texts (Shuffle, Previous / Next, Volume), the page and the
  notifications follow the language set in the game instead of the console's: a console in English with the game in
  Spanish shows *Aleatorio* and *Siguiente*. Until you first open the radio wheel in a session the console's language
  is used.

### 🛠️ Fixes

- 🖼️ **The station's picture comes back after the game restarts** (or reloads, for example after changing the game's
  language): the wheel showed the default icon until you changed station.
- 🔔 **Song notifications on GTA stations**: with *Song notifications* on, a GTA station now announces every song,
  including the one it starts on and every song picked with shuffle (before, only some songs showed up).

## v1.0.6

### 📻 On the radio wheel

- **It behaves like a real radio station.** The music keeps playing when you are not listening: get out of the car
  for ten minutes and, when you tune in again, the song has moved on instead of waiting where you left it. Pausing the
  game pauses it too.
- 🖼️ **The station shows its own picture.** The wheel icon follows what is playing: the cover of your playlist, or the
  picture of the GTA station. It changes as soon as you pick another one, and shows the next time you open the wheel.
- 🎙️ **Stations from other games.** A new *GTA Radios* tab on the page plays full radio stations of GTA Vice City,
  San Andreas, IV and V, with their DJs and ads, from recordings published on YouTube. Long recordings (hours) play,
  and the wheel and the page show the song really playing inside the station at each moment. A tap of R2 / L2 changes
  the song inside the station and holding R2 / L2 changes the station; each station starts "live", like tuning in a
  real radio.
- 🔁 **Holding R2 / L2 on your playlists too.** With one of your YouTube playlists playing, holding R2 / L2 moves to
  the next / previous playlist of your account, just like it changes station on a GTA station. One station or
  playlist per hold; while you choose, the wheel shows its name at once and "Loading…" until it plays. Playlists
  YouTube won't open (its personal mixes) are skipped.
- ⏭️ **Next / previous on the page work like the wheel on a GTA station:** they move between the songs inside the
  station instead of jumping to another station, and "Up next" shows the station's next song. The queue lists the
  station's songs (tap one to jump to it), with the stations coming after it below.
- 🏷️ **The station name stays up to date**, also after loading a playlist from the page.
- ♥ **Like.** Hold □ Square on the wheel, or tap the heart on the page, to add the song to your Liked Music.

### 🌐 On the web page

- 📋 **The queue always in view.** On a computer it is a panel beside everything else; on a phone it comes right after
  "Now playing". The song playing and the next one are marked, it follows the song by itself, and it can be searched
  (handy in long playlists). "Now playing" also shows what comes next, and loading a playlist shows it is on its way.
- 🎙️ **GTA stations up front.** A row of well-known GTA stations now opens the "What do you want to hear?" card:
  chips filter it by game, tap a station to tune in, or *See all* for the full list. Every GTA from III to V now
  has all its stations: 105 in all across 8 games (GTA III, Liberty City Stories, Vice City Stories and Chinatown
  Wars join Vice City, San Andreas, IV and V), including the talk stations, the Episodes from Liberty City ones and
  the GTA Online ones. On a talk station the page shows the show
  playing.
- 🔀 **Shuffle inside a GTA station.** With shuffle on, a station plays its songs in random order: *Next*, R2 and
  the end of each song jump to a random song of the same station, and "Up next" and the queue show which one.
- ⏱️ **Song timeline.** See where the song is and drag to skip ahead or go back.
- 🔀 **Queue and history.** Move songs up or down, remove them, put a search result next, and see the last 50 songs.
- ♾️ **Endless radio.** When the queue ends, the radio carries on with similar songs (or other stations) instead of
  starting over. It can be turned off on the page.
- 🔔 **Song notifications** (optional): a console notification with each new song.

### ⚙️ Playback

- ⏯️ **Picks up where it was.** After a restart the song goes on from the same point, not from the beginning.
- ⚡ **Songs start faster** and recover better when YouTube refuses a link; age-restricted songs play through your
  account when you are signed in.
- ⏭️ **Songs that can't be played are skipped.** Age-restricted, removed or blocked songs no longer stop the radio:
  it moves on to the next one. Before, if the radio stopped on one of those, it stayed silent even after restarting
  the console, until the settings were deleted (#13).
- 💾 **Settings survive a console crash.** They are written to disk before being replaced, so a crash at the wrong
  moment no longer leaves the radio starting empty.
- ℹ️ **Clear message on unsupported game versions** (#12) instead of the radio silently not appearing.

## v1.0.5

- 🎮 **Switching weapons no longer changes the song** (#10). L2 / R2 and Square only work on the radio wheel while you
  hold D-pad left, so the weapon wheel, the trunk and pressing R2 to accelerate as the wheel closes leave the music alone.
- 🧩 **Works together with frame generation (ps5-mvfg) and Patch Manager patches.** The station no longer goes missing
  when other mods use the same part of the game's memory: the radio now finds a free spot on its own.
- 🛠️ **Fixed the console shutting down when closing the game** with the radio playing.
- 🔊 **Fixed the music suddenly getting very loud and distorted** for a moment.
- 🎚️ **Volume from the wheel.** In a vehicle or with headphones, press **△ Triangle** on the radio wheel to switch
  between low, medium and high volume, shown under Previous | Next. The radios in the game world keep the game's own
  volume control.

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
