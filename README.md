# Ultimate IPTV for PlayStation 5

The PS5 version of [Ultimate IPTV](https://ultimateiptvapp.com): live TV, movies and series from **your own** playlist
(M3U or Xtream Codes). The app contains no channels, movies or playlists: you get those from an IPTV provider of your own choice.

<a href="https://recompstore.com/game/PPSA98686"><img src="https://recompstore.com/assets/press/badge-dark.svg" alt="Get it on RecompStore" height="56"></a>

Also in the [ProsperoStore](https://prosperostore.net/app/PPSA98686/). Only for a jailbroken PS5.

**Questions, ideas or a problem?** Join the [Discord server](https://ultimateiptvapp.com/discord). Never share your playlist or password there.

> **Status: 0.6.12, test build.** Live TV, movies and series play, with sound and subtitles. Not yet tried
> on many streams.

![Main menu](docs/menu.png)
![Movies](docs/movies.png)
![Live TV](docs/live.png)
![TV guide](docs/guide.png)

The screens show an example list; the channels do not exist. Images: Blender Foundation / Blender Studio, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0) and [CC BY 4.0](https://creativecommons.org/licenses/by/4.0), resized
([Sprite Fright](https://studio.blender.org/projects/sprite-fright/), [Sintel](https://durian.blender.org/), [Charge](https://studio.blender.org/projects/charge/), [Big Buck Bunny](https://peach.blender.org/), Cosmos Laundromat, Spring, Tears of Steel, The Daily Dweebs).

## Why Ultimate IPTV

**You always know where you were, on every device.** Many players remember your place on one device, or only between devices of one
brand. Ultimate IPTV works with [Trakt](https://trakt.tv). Stop a movie on the PS5 and go on with it on the TV in the bedroom.
What you have seen, the next episode and your favourites go along, between LG, Samsung, Windows, Android and PlayStation 5. What you
watched in another app that works with Trakt counts too. You need a free Trakt account; without one everything is kept on the device.

- **One app everywhere.** The same screens on the TV, the computer, the phone and the console.
- **Movies and series look like a streaming service.** Large pictures, IMDb rating, the main cast, reviews. Choose an actor and see what
  else of them is in your own playlist.
- **No long lists.** Choose the countries and groups you want to see. The rest is gone, also when searching.
- **TV guide with watching back,** when your provider keeps the programmes.
- **Easy to set up.** Scan the QR code and fill in the playlist on your phone. No typing with a controller.
- **Your playlist stays yours.** The app talks straight to your provider, not through us. Only while you set up with a phone, what you
  fill in is on our website for a moment, until the app has fetched it. No ads.
- **PIN** for groups that are not for everyone, and a **sleep timer**.
- **Home Assistant** (from 0.6.13, with the Ultimate IPTV add-on, not needed): start a channel or movie from an automation or by voice, and see what is on.

## Install

You need a jailbroken PS5. The easy way: search for "Ultimate IPTV" in [RecompStore](https://recompstore.com/game/PPSA98686) or the
[ProsperoStore](https://prosperostore.net/app/PPSA98686/) on the console. Updates come the same way.

By hand, with a loader for apps such as ShadowMountPlus: download `PPSA98686.zip` from the
[latest release](https://github.com/larsoss/ultimateiptv-ps5/releases/latest), unpack it and put the folder `PPSA98686` in
`/data/homebrew` on the console. The app is then under Media. Close the app before you replace it with a newer version.

## Price

Free for 3 days with everything, from the moment your first playlist has loaded. After that 6 months for €3.99, 1 year for €5.99 or €19.99 for life, for one PS5. Nothing renews by itself.
The price is for the ready-made app and the licence service; the code stays free software (see Licence).

## Buttons

| Button | What |
| --- | --- |
| Left stick | pointer; cross or the touchpad chooses |
| Arrows, right stick | move; left from the first item goes to the bar on the left |
| Square | favourite on or off |
| Triangle | groups; while watching: sound, subtitles, sleep timer; while searching: one letter back |
| L1, R1 | a page; a day in the guide; another channel or 5 minutes while watching |
| Options | settings |

## How it is made

Written from scratch in C++20. No code from other IPTV apps is used.

| Folder | What |
| --- | --- |
| `core/` | playlists (M3U, Xtream Codes), TV guide, favourites, Trakt, JSON, subtitles (.srt/.vtt), watch history and "continue watching" |
| `ui/` | drawing (own renderer, plain 32-bit picture) and the screens |
| `platform/sdl/` | the program: picture, controller, TV remote, setup page for the phone, loading playlists and pictures |
| `platform/ps5/` | build script for the PS5 |
| `starter/` | separate program: puts the app on the console, makes the tile and opens the app full screen (GPL, see below) |
| `platform/host/` | draws every screen to a PNG on a PC |
| `media/` | the player: FFmpeg for reading and decoding, sound, subtitles, keeping picture and sound together |
| `tests/` | tests, with an invented playlist |

`core/` and `ui/` do not know they run on a PS5: the platform hands over button presses and gets a picture back.

## Try it on a PC (Linux or WSL)

```sh
make test
python3 tests/play-test.py <program> <media>   # plays real streams
python3 tests/more-test.py <program> <media>   # search, guide, favourites, PIN
python3 tests/provider-test.py <program> <media>   # names, spare addresses, remembered sound, HDR (needs pq.mkv, hlg.mkv and sdr.mkv: the same picture)
make snapshots LIST=my-list.m3u   # pictures in build/shots
```

## Build for the PS5

Build the [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk) from source (firmware 14.42 needs 17 December 2026 or
newer; with an older one the program stops at once) and build its
[SDL2](https://github.com/ps5-payload-dev/SDL) as a static library, then:

```sh
PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk SDL=/path/to/sdl VERSION=0.6.13 platform/ps5/build.sh
```

The player needs FFmpeg and mbedTLS: `platform/deps.sh ps5 <sources> <folder>`, then give that folder as `AV` to `build.sh`.

That makes one ELF file for a loader (port 9021), handy while developing. The app for the home screen is made by `build-app.sh`, with the
start-up code, converter and `libc.prx` of [ps5-native-app-boilerplate](https://github.com/blackbearrevived/ps5-native-app-boilerplate)
(run `make` there once):

```sh
BOILER=/path/to/boilerplate SDL=/path/to/sdl AV=/path/to/av VERSION=0.6.13 platform/ps5/build-app.sh   # build/PPSA98686.zip
```

As a title the app may not listen on the network, so setting up with a phone goes over ultimateiptvapp.com, and it gets its memory from the
console itself (`platform/ps5/app`). Its settings are in its own `/download0`. The ELF version keeps them in `/data/ultimateiptv`, and has
its logs at `http://<address of the PS5>:8687/log`.

## Third-party parts

- SDL2 — zlib licence
- FFmpeg 7.1 — LGPL 3 or later, built without GPL parts (`platform/deps.sh` has the exact options)
- mbedTLS 3.6 — Apache 2.0
- dlmalloc by Doug Lea — public domain
- ps5-native-app-boilerplate by BlackBearReloaded: start-up code, `libc.prx` — GPL 3.0 or later (part of the built app, not of this repository)
- QR Code generator by Project Nayuki — MIT
- PS5 payload SDK: start-up code and system libraries — GPL 3.0 or later (part of the built program, not of this repository)
- `stb_truetype`, `stb_image`, `stb_image_write` by Sean Barrett and others — public domain / MIT
- Inter typeface — SIL Open Font License 1.1 (`assets/fonts/OFL-Inter.txt`)
- Noto Sans Arabic and Noto Sans Symbols 2, only the needed characters — SIL Open Font License 1.1 (`assets/fonts/OFL-Noto.txt`)

## Licence

Copyright © 2026 Ultimate IPTV. Free software under the GNU General Public License, version 3 or later (`LICENSE`). This is only
about this PS5 version. `starter/` contains code from [ps5-payload-websrv](https://github.com/ps5-payload-dev/websrv) by John Törnblom,
under the same licence. The parts named above keep their own licences. The name and logo of Ultimate IPTV are not part of the licence:
give a changed version another name and icon.

PlayStation and PS5 are trademarks of Sony Interactive Entertainment. This project is not connected with Sony.
