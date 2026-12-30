# Onyx Stream for PS5

A native PS5 homebrew player for your own M3U playlists and Xtream accounts, with HLS streaming and DualSense navigation. The interface is available in German, Turkish, English, Russian, Polish, Romanian, French, Spanish and Italian.

## Free and open source

**Onyx Stream is free for everyone.** No subscription, no fees, no ads and no paid version. The complete source code is in this repository. You may use it, read it, change it and share it under the [GPL](LICENSE). Have fun with it!

The app is only a player. It contains no channels, films, playlists or accounts, and a provider you use with it may have its own prices. Use it only with media and services you have permission to access.

## Features

- Xtream accounts through player_api.php, M3U playlists and direct HLS addresses, up to 196,000 entries
- Posters for films and series, seasons, logos for live channels, favourites and Continue
- H.264 and HEVC up to 3840 × 2160, shown at up to 1920 × 1080 with 60 pictures per second
- Time line with jumps by D-pad or left stick
- Subtitles inside a stream with size, colour, background and position, and a choice of audio tracks
- Login by phone: scan the QR code on the login screen
- Tiles in three sizes, a keyboard in four, sleep timer, automatic next episode, hiding of adult categories

## Install

1. Download the ZIP from [Releases](https://github.com/hexanyxlabs/Onyx-Stream-PS5/releases) and extract it.
2. If an older ONYX01777 folder exists, close Onyx, back up your own files from its media folder and delete the old folder. Do not copy the new version over it.
3. Copy the whole ONYX01777 folder to the place where your homebrew loader looks for native titles, for example /data/homebrew for ShadowMountPlus.

The ZIP is a title folder, not a PKG. A console that can run native homebrew is required. Tested on firmware 14.23 with nexHEN. Other firmware versions and loaders are untested.

## Controller

| Input | Library | Playback | Keyboard |
| --- | --- | --- | --- |
| D-pad | Move focus | Left and Right move along the time line | Move between keys |
| Left stick | Pointer | Left and Right move along the time line | Pointer |
| Cross | Open | Pause or resume | Enter the key |
| Circle | Back | Take a jump back, or close the video | Cancel |
| Triangle | Search | Subtitles | Space |
| Square | Favourite | Audio tracks | Delete one character |
| L1 / R1 | Pages | Previous or next episode or channel | Move the caret |
| L2 / R2 | Category or season | | Upper case / Accept |
| R3 | | | Letters or symbols |
| Options | Settings | Start from the beginning | Size |

To quit, press Circle at Continue and confirm with Cross.

## Privacy

- The login, settings, favourites and positions are saved in /data/onyx/onyx.dat on the console and survive updates. The file is **not encrypted**: anyone with file access to the console can read it. "Forget account" in the settings erases it.
- log.txt in the same folder lists screens and error codes. It contains no addresses, names or credentials.
- The phone page exists only while the login screen is open and needs the random code from the QR code. The form travels over plain HTTP inside your network, so use it only in a network you trust.
- Onyx connects only to the addresses in your playlist or account. There is no tracking and no lookup in film databases. Prefer HTTPS addresses. Onyx warns before it uses plain HTTP.

## Limits

There is no EPG, no download of subtitles, no PIN, no profiles and only one account at a time. DRM is not supported. Decoding is done in software, so high bitrates may be slower. Interlaced channels are shown with one field per picture, which means 25 pictures per second for 1080i50.

## Build

See [BUILDING.md](BUILDING.md). Changes are listed in [CHANGELOG.md](CHANGELOG.md).

## License

The source code is available under [GPL-3.0-or-later](LICENSE), without any warranty. Parts by others keep their own notices, see [stream/NOTICE.txt](stream/NOTICE.txt).

The names Onyx and Hexanyx, the logo and the interface artwork in assets/ and sce_sys/icon0.png are not covered by the GPL. You may build them into Onyx Stream and pass them on unchanged with it. A modified version that you publish needs its own name, logo and title ID.

Onyx Stream is not affiliated with Sony Interactive Entertainment. PlayStation, PS5 and DualSense are trademarks of their owner.
