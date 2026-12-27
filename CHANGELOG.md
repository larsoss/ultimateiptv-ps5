# Changelog

## 0.1.2 (test build)

- Fixed: "starten lukt niet" on firmware 14.42. The starter read the console's code before it was readable.

## 0.1.1 (test build)

- Works with firmware 14.42: built with the newest SDK. Before, the program stopped at once.
- Opens as a normal full-screen app instead of in the background, with its own tile on the home screen.
- Logs can be read on a PC (port 8687).

## 0.1.0 (test build)

- First program for the PS5: picture, controller, TV remote. Set up the playlist on a phone or PC (port 8686).
- Playlists and pictures over http; https is still to come. Playing video is the next step.
- Playlists: M3U (channels, movies, series by season and episode) and Xtream Codes.
- Screens: main menu, Live TV with a categories list, movies, series, details with episodes. In English, Dutch, German,
  French and Spanish.
- Watch history: a series leaves "Continue watching" when everything is watched and comes back with a new season.
- Subtitle files: .srt and .vtt.
- Tests and pictures of every screen on a PC.
