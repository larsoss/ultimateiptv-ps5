# Changelog

## 0.6.14 (test build)

- A demo for who has no playlist yet. The start page has the button "Look around with the demo": eleven free short films and a small series of
  Blender Studio (CC BY), four demo channels that go on all day, and their TV guide. Search, subtitles, continue watching and everything else
  work as they do with a playlist of your own. Every screen says that it is the demo, and the main menu keeps a button to add your own playlist.
  After the first movie the app shows once how to do that. The free trial still starts with your own playlist only.
- The website counts how many devices open the demo: only that it was opened, never what is watched.

## 0.6.13 (test build)

- Next episode: 30 seconds before the end a card comes up with the picture and the name of the next episode and the time that is left. Cross starts it,
  Circle takes the card away, and nothing of the episode is cut off. Who goes on earlier, while the credits run, gets the card at that moment with
  this series from then on. The app also sees for itself that the credits run, and brings the card at once. After four episodes without a button the app asks whether you are still watching. Can be switched off in Settings,
  Display. "Next episode" is also in the menu with sound and subtitles.
- Home Assistant, for who uses it: link the app in Settings, Home Assistant. The app finds the Ultimate IPTV add-on by itself and shows a code to
  confirm there. While the app is open you can start a channel, movie or episode from Home Assistant, pause, skip, set the volume and the sleep
  timer, show a message on the screen, and see what is on. Nothing on the console is open for the network: the app asks the add-on.
  Without the add-on everything works as before.
- Groups behind the PIN are not told to Home Assistant and cannot be started from there.

## Pictures — 31 December 2026

- README: new pictures, with open movies of the Blender Foundation (CC BY) and invented channels. The app itself did not change.

## 0.6.12 (test build)

- Series: choose a season. A row with all seasons above the episodes; L1 and R1 also go to the previous and next season. The app starts at the
  first episode of the season you have not seen.
- Episodes show their own name, without the name of the series before it.
- Subtitles in your language come on with every movie and episode again, when that is your setting. Switching them off counts for what you are
  watching now; it was remembered for the whole series. What you choose while watching also stays after a lost connection.
- While watching, up goes to "Sound and subtitles" (on a channel: right). It could only be reached with the pointer or the options button.
- From the first episode of a season, left goes to the menu bar.
- Movies and episodes with many languages: in "Sound and subtitles" yours come first and the rest is behind "More", so the subtitles are in view
  at once. A bar at the side shows when a list goes on.

## 0.6.11 (test build)

- A new version now gets a window of its own in the menu, once per version, with how to update. After that it is the short line it was.
- Settings, About: our Discord, with a QR code.
- Totals for the maker: once a day per step the app tells whether Trakt is linked (yes or no) and about how long is watched (1 minute, 10 minutes,
  1 hour, 3 hours). The website only adds this to the total of the day and does not keep it with your console. What you watch is never sent.

## 0.6.10 (test build)

- A console whose trial began before 0.6.7 now also tells, once, that a playlist has loaded (only yes or no). Until now that only happened after
  the app had been open for six hours.

## 0.6.9 (test build)

- Some providers refuse apps they do not know. When yours does, the app tries again by itself as IPTV Smarters and as VLC and remembers what
  worked. You can also choose the name in Settings. A provider that gave the playlist before is not asked again with other names.
- Spare server addresses: does your provider have more than one, enter them on your phone. When the first does not answer, the list and what
  you watch come from the next. Favourites and what you watched stay the same.
- HDR movies (HDR10 and HLG, often in 4K) have normal colours and brightness; they were grey and dull.
- The sound and subtitles you choose are remembered per series, movie and channel.
- Newest first: a row "Recently added" for movies and for series, and the newest first in every group, when the provider tells the date.

## 0.6.8 (test build)

- Portuguese (Brazil), Turkish and Arabic. The app starts in the language of the console when it has that language. In Arabic the whole screen
  is the other way round, from right to left, and so are left and right on the controller.
- About: the app for Android and Windows is on our website, with a QR code to it. The page is now the same in every version of the app.
- A console with a licence for life also tells whether there is a playlist, only yes or no.
- A message from us can be longer: ten lines on the screen, it was seven.
- Countries: groups like "EU | NL | SPORT" and "AM | USA | NEWS" are recognised by the country behind the part of the world.

## 0.6.7 (test build)

- The app follows the language of the console: English, Dutch, German, French or Spanish, and English for every other language. Up to 0.6.6 it
  always started in Dutch. A language chosen in the settings stays.
- A welcome page at the first start: three steps, a big QR code, and a plain note that we only supply the app: no channels, movies or series.
- The free trial starts when the first playlist has loaded, not at the first start. For this the app tells whether there is a playlist, only yes or no.
- The app tells you when there is a new version: once per start in the menu, and in Settings under About. Updating stays in your own hands.

## 0.6.6 (test build)

- A picture of its own behind the app on the home screen of the console, made with `tools/make-dds.py`.

## 0.6.5 (test build)

- We can leave a message for one console, for example an answer about a payment. It is shown in the menus, never over a film, and goes away
  when you close it. Only for support, no advertising. The app sends nothing extra, only that the message has been read.
- A console with a licence for life tells its version again when it asks for its licence. The list of devices showed an old one.

## 0.6.4 (test build)

- A payment is seen at once: within a few seconds while the activation code is on the screen, and within a minute in the menus. Before, it
  took until the next start of the app, or up to six hours.

## 0.6.3 (test build)

- Setting up with a phone: the page no longer shows the playlist that is already set, only that there is one. A link often has the password
  in it. After use the page is removed from the website at once, and the app shows a new QR code.

## 0.6.2 (test build)

- The licence stays with the console when the app is removed and installed again. In 0.6.0 and 0.6.1 a new installation got a new code.

## 0.6.1 (test build)

- The playlist is kept on the console for a day. The app starts much faster, and does not ask your provider for everything at every start;
  some providers refuse that after a few times. "Load the playlist again" in the settings still fetches everything anew.
- When the provider refuses or does not answer, the kept playlist is used. Without one, the app says that the provider refuses, and it no
  longer tries again and again.

## 0.6.0 (test build)

- A real app for the PS5: a folder with a tile of its own under Media, for `/data/homebrew` and the homebrew stores. No payload needed.
- Setting up with a phone over ultimateiptvapp.com, by scanning the QR code. The phone does not have to be on the same network.
- TV guide: choose the category, with the button at the top, triangle, or up from the first channel.
- Fixed: the clock was wrong by the time zone.

## 0.5.1 (test build)

- Names of channels and groups are readable: raised letters such as ᴴᴰ and ᴿᴬᵂ, signs such as ● ✦ ★, and Turkish, Polish, Greek and
  Arabic letters. They were boxes before.
- First release to download on GitHub.

## 0.5.0 (test build)

- Search in movies, series and channels at once, with a keyboard on the screen or from your phone.
- Favourites with the square button or on the page of a title. Movies and series are the same as on Trakt, both ways. Favourite channels
  are a group of their own.
- TV guide with a timeline, and what is on now on every channel and while watching.
- Watching back, for channels where the provider keeps the programmes. Jumping goes per minute.
- Choose an actor to see what else of them is in your playlist.
- Reviews of Trakt, with a warning when something is given away.
- Sleep timer, in the menu for sound and subtitles. The sound fades in the last minute; any button keeps it on.
- PIN for groups. Groups for adults are protected at once; they are nowhere in the app until the PIN is given.
- Take something out of "Continue watching".
- The app is free for 3 days on a PS5 and paid after that. The licence screen has the QR code to pay.
- The bar on the left can be reached with the arrows, and has search and the TV guide.

## 0.4.0 (test build)

- The picture of a movie or series behind the title, with the length, genre and rating. Its page has the description, the IMDb rating
  and the main cast with photos.
- A pointer: move it with the left stick, press the cross button or the touchpad to choose. The right stick works as the arrows. The
  bar while watching can be clicked too.
- Settings look and work as in the app for LG TVs: display (start screen, clock, time difference), subtitles, Trakt, about.
- Choose which countries and groups you see, separately for live TV and for movies and series.
- Playlist setup with a QR code, also on the main menu when there is no playlist yet.
- Licence: the app shows its activation code and QR code. It is a free test version for now.
- About: for which other devices there is an app.
- Fixed: a rare crash while watching or closing.

## 0.3.0 (test build)

- Settings: from the main menu, or with the OPTIONS button. Playlist, language, subtitles, sound, Trakt.
- Trakt: link with a code or QR picture. What you watch is kept on Trakt; what you saw elsewhere gets a check mark, and movies and
  series continue where you were.
- Subtitles: turn on by themselves or not, language, size, dark box. With an own OpenSubtitles.com key the app also finds them online,
  and they can be moved in time.
- Series stay under "Continue watching" after a restart of the app.
- Licence: GPL 3.0 or later.

## 0.2.0 (test build)

- Plays channels, movies and episodes, with sound. Interlaced channels are made smooth.
- Live TV: up and down (or L1 and R1) for another channel. A lost connection comes back by itself.
- Movies and series: pause, 10 seconds back and on (faster while held), 5 minutes with L1 and R1, a bar with the time, continue where
  you were, and the next episode by itself.
- Triangle: choose the sound and the subtitles that are in the stream. The app remembers the language.
- https links work.

## 0.1.5 (test build)

- Tries a part of the playlist again when the server refuses it for a moment (movies and series stayed empty).
- The log says how each part of the playlist loaded, without the account.

## 0.1.4 (test build)

- A playlist link of an Xtream server (`get.php?username=…`) is now read over the API of that server, which answers in seconds. If
  that does not work, the app still reads the playlist itself.
- Channels appear first; movies and series follow while you can already look around.
- Servers may take up to 90 seconds to answer. Before, the app gave up after 10.

## 0.1.3 (test build)

- First version that opens on a real PS5 (firmware 14.42): full screen at 1920x1080, with the controller.
- Fixed: "starten lukt niet". The starter read the console's code before it was readable, and looked for the system library under
  the wrong number.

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
