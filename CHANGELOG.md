# Changelog

Versions before 0.5.0 were not published.

## 0.5.0

- Playback uses several processor cores. One thread reads the network, FFmpeg decodes on up to six, four prepare the pictures for the screen, and one plays the sound, which is the clock for the pictures. Before, a single thread did all of this. Interlaced channels use one field per picture.
- Large memory blocks come from direct memory. The 400 MB that mmap can reach were too little for 4K video, and memory of earlier films was not used again for others.
- A time line shows the position, with jumps of 5 to 60 seconds.
- Subtitles inside a stream, as text or pictures, with size, colour, background and position. Audio tracks can be changed.
- The first tab is always Continue. The radio and All tabs are gone, and radio stations are left out while a playlist is read.
- A button lists all seasons of a series, another all categories.
- Three sizes for the tiles and four for the keyboard.
- More settings: next episode, sleep timer, subtitles, tiles, hiding of adult categories, reloading the playlist.
- Drawn symbols of the buttons instead of their names.
- Pictures are loaded by four threads.
- onyx.dat has a new format. Files of 0.4 are taken over with the login, favourites and positions, and the previous file is kept as onyx.bak.

## 0.4.2

- Xtream accounts with large catalogues could not be opened. 0.4.1 asked for the whole playlist with every episode through get.php, waited only a few seconds for it and refused more than 48 MiB. Onyx now uses the Xtream API.
- Answers are read as a stream. Only titles, addresses and categories are kept, so their size no longer matters. Up to 196,000 entries are shown, and longer lists are cut instead of refused.
- Servers have 60 seconds to start an answer. A list that is missing no longer hides the others.
- If a server offers a film or channel in another format than it says, Onyx tries mkv, mp4 and HLS.
- Only the selected picture and sound of a stream are downloaded, not every quality.
- Errors on the login screen are shown in a box, and a server that does not answer has its own message.
- Marks of episodes are kept until their series is opened again. "Continue" also lists the series.

## 0.4.1

- 0.4.0 closed with CE-108255-1 as soon as the login screen opened. It took the random code for the phone page from libSceRandom, which the console does not load for this title. Random data now comes from the kernel, for HTTPS as well, and the build rejects libraries that are not loaded.
- The console refuses fcntl(F_SETFL) on sockets (EACCES), so the phone page could not open and a stalled server would have blocked the app. Sockets now use the SO_NBIO option, in FFmpeg as well.
- The address in the QR code can also come from the system network settings.
- Onyx no longer calls _exit. The console reports that call as a crash (SIGSYS). It asks the system to end the title and waits. This is probably also the cause of the earlier error on closing.
- The log can be read by file managers and notes why the phone page or a connection failed. The saved login stays private.

## 0.4.0

- The login, settings, favourites and positions are kept between sessions.
- The login can be typed on a phone after scanning a QR code.
- Films and series appear as posters. Episodes named like S01 E02 are grouped into series with seasons and sorted. Live channels show their logos. Categories come from group-title.
- Posters are loaded one at a time while no button is pressed. JPEG, PNG and WebP are supported.
- Playlists may have up to 100,000 entries and 48 MiB.
- Quit is available inside the app. A log helps to find crashes.

## 0.3.2

Artwork, offsets and hit boxes now live together in ui2.bin, which starts with a header and scene table. Earlier builds compiled the offsets into eboot.bin. Running eboot.bin 0.3 with ui.bin 0.3.1 therefore drew a shifted header and keyboard. The app checks the file size and table at startup and explains what to do when they do not match.

Streams keep up to 1080p instead of being reduced to 720p. HD video uses the BT.709 colour matrix. 10-bit 4:2:0 and anamorphic SD video are supported. Damaged packets no longer end playback at once, and overdue pictures are skipped. Dynamic text is available in all nine languages.

## 0.3.1

The keyboard caches the dimmed background for each edit and redraws in CPU memory. The app copies finished frames to scanout in order. D-pad navigation repeats when held in the keyboard. Square still acts once per press. The control hints have their own row above the keyboard and below the library. L1 and R1 use the actual shoulder-button masks. L2 and R2 use the trigger masks.

The playback path reuses its scaling tables while frame dimensions stay fixed. The host checks full rendered frames against the previous scaler at four aspect ratios and runs the Xtream and HLS paths with generated 720p media. Throughput on a PS5 still needs measurement.

