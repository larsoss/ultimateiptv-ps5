# Ultimate IPTV for PlayStation 5

The PS5 version of [Ultimate IPTV](https://ultimateiptvapp.com): live TV, movies and series from **your own** playlist
(M3U or Xtream Codes). The app contains no channels, movies or playlists.

> **Status: in development — there is nothing to install yet.**
> The screens and the playlist code work and are tested on a PC. Playing video and the PS5 part still have to be made and
> can only be tested on a console that runs homebrew.

![Main menu](docs/menu.png)
![Live TV](docs/live.png)

## How it is made

Written from scratch in C++20. No code from other IPTV apps is used.

| Folder | What |
| --- | --- |
| `core/` | playlists (M3U, Xtream Codes), JSON, subtitles (.srt/.vtt), watch history and "continue watching" |
| `ui/` | drawing (own renderer, plain 32-bit picture) and the screens |
| `platform/host/` | draws every screen to a PNG on a PC |
| `platform/ps5/` | *to do:* picture on the TV, controller, sound, network, storage |
| `player/` | *to do:* own player: HLS and MPEG-TS, video, sound, audio tracks and subtitles |
| `tests/` | tests, with an invented playlist |

`core/` and `ui/` do not know they run on a PS5: the platform hands over button presses and gets a picture back.

## Try it on a PC (Linux or WSL)

```sh
make test
make snapshots LIST=my-list.m3u   # pictures in build/shots
```

## Third-party parts

- `stb_truetype`, `stb_image`, `stb_image_write` by Sean Barrett and others — public domain / MIT
- Inter typeface — SIL Open Font License 1.1 (`assets/fonts/OFL-Inter.txt`)

## Rights

Copyright © 2026 Ultimate IPTV. All rights reserved. The code can be read here; there is no permission to copy, change or
distribute it. The parts named above keep their own licences.

PlayStation and PS5 are trademarks of Sony Interactive Entertainment. This project is not connected with Sony.
