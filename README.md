# Ultimate IPTV for PlayStation 5

The PS5 version of [Ultimate IPTV](https://ultimateiptvapp.com): live TV, movies and series from **your own** playlist
(M3U or Xtream Codes). The app contains no channels, movies or playlists.

> **Status: 0.1.0, first test build.** Screens, controller, and setting up your playlist from a phone. Playing video is the
> next step. Not tested on a console yet.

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
| `platform/host/` | draws every screen to a PNG on a PC |
| `player/` | *to do:* own player: HLS and MPEG-TS, video, sound, audio tracks and subtitles |
| `tests/` | tests, with an invented playlist |

`core/` and `ui/` do not know they run on a PS5: the platform hands over button presses and gets a picture back.

## Try it on a PC (Linux or WSL)

```sh
make test
make snapshots LIST=my-list.m3u   # pictures in build/shots
```

## Build for the PS5

Install the [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk) and build its
[SDL2](https://github.com/ps5-payload-dev/SDL) as a static library, then:

```sh
PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk SDL=/path/to/sdl VERSION=0.1.0 platform/ps5/build.sh
```

Send `build/ultimateiptv.elf` to an ELF loader on the console (port 9021). Settings and `log.txt` are in
`/data/ultimateiptv`. Without a playlist the main menu shows the address to open on a phone.

## Third-party parts

- SDL2 — zlib licence
- PS5 payload SDK: start-up code and system libraries — GPL 3.0 or later (part of the built program, not of this repository)
- `stb_truetype`, `stb_image`, `stb_image_write` by Sean Barrett and others — public domain / MIT
- Inter typeface — SIL Open Font License 1.1 (`assets/fonts/OFL-Inter.txt`)

## Rights

Copyright © 2026 Ultimate IPTV. All rights reserved. The code can be read here; there is no permission to copy, change or
distribute it. The parts named above keep their own licences.

PlayStation and PS5 are trademarks of Sony Interactive Entertainment. This project is not connected with Sony.
