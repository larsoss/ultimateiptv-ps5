# Ultimate IPTV for PlayStation 5

The PS5 version of [Ultimate IPTV](https://ultimateiptvapp.com): live TV, movies and series from **your own** playlist
(M3U or Xtream Codes). The app contains no channels, movies or playlists.

> **Status: 0.4.0, test build.** Live TV, movies and series play, with sound and subtitles. Not yet tried
> on many streams.

![Main menu](docs/menu.png)
![Live TV](docs/live.png)

## How it is made

Written from scratch in C++20. No code from other IPTV apps is used.

| Folder | What |
| --- | --- |
| `core/` | playlists (M3U, Xtream Codes), JSON, subtitles (.srt/.vtt), watch history and "continue watching" |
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
make snapshots LIST=my-list.m3u   # pictures in build/shots
```

## Build for the PS5

Build the [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk) from source (firmware 14.42 needs 17 December 2026 or
newer; with an older one the program stops at once) and build its
[SDL2](https://github.com/ps5-payload-dev/SDL) as a static library, then:

```sh
PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk SDL=/path/to/sdl VERSION=0.4.0 platform/ps5/build.sh
```

The player needs FFmpeg and mbedTLS: `platform/deps.sh ps5 <sources> <folder>`, then give that folder as `AV` to `build.sh`.

Send `build/ultimateiptv.elf` to an ELF loader on the console (port 9021). It makes a tile "Ultimate IPTV" on the home screen
and opens the app. After a restart of the console, send it again; the tile stays. Settings are in `/data/ultimateiptv`; the logs are
at `http://<address of the PS5>:8687/log`. Without a playlist the main menu shows the address to open on a phone.

## Third-party parts

- SDL2 — zlib licence
- FFmpeg 7.1 — LGPL 3 or later, built without GPL parts (`platform/deps.sh` has the exact options)
- mbedTLS 3.6 — Apache 2.0
- QR Code generator by Project Nayuki — MIT
- PS5 payload SDK: start-up code and system libraries — GPL 3.0 or later (part of the built program, not of this repository)
- `stb_truetype`, `stb_image`, `stb_image_write` by Sean Barrett and others — public domain / MIT
- Inter typeface — SIL Open Font License 1.1 (`assets/fonts/OFL-Inter.txt`)

## Licence

Copyright © 2026 Ultimate IPTV. Free software under the GNU General Public License, version 3 or later (`LICENSE`). This is only
about this PS5 version. `starter/` contains code from [ps5-payload-websrv](https://github.com/ps5-payload-dev/websrv) by John Törnblom,
under the same licence. The parts named above keep their own licences. The name and logo of Ultimate IPTV are not part of the licence:
give a changed version another name and icon.

PlayStation and PS5 are trademarks of Sony Interactive Entertainment. This project is not connected with Sony.
