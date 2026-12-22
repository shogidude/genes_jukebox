# Gene’s Jukebox

Your local collection works offline. The app never searches for music at startup.

Choose **Scan Selected Folders…** and add the exact directories. **Include subfolders** is checked by default, so the scan includes nested album and disc folders. Uncheck it for any folder you want to scan without recursion. Review the results and choose **Add Selected**. Canceling leaves the library unchanged. Music files remain read-only; links and nested mounts are skipped.

In **Review Scan Results**, use **Show → Not selected** to find unchecked files, including existing entries and errors. **Selected** shows only checked files; **All** restores the full list. Counts update as you check or uncheck entries. Filtering preserves your choices, and **Add Selected** imports all checked files, including those hidden by the filter.

**Open for Playback…** plays a file once without adding it to the library, history, saved queues, or backups. Dropped files behave the same way. A dropped folder opens scan confirmation.

Use the column browser and **Filter Library** to narrow your collection. Search supports words, quoted phrases, exclusions, and fields such as `artist:"Nina Simone" year:1960-1969 -live`. Search defaults to the whole library; change the scope for a playlist or folder. Favorite and star rating are independent. Track Details stores corrections, labels, and notes only in the private database.

The sidebar changes what you browse. **Music** returns to all library tracks and clears the previous filters. **Artists** shows an artist list beside the songs; selecting an artist shows their albums and songs. **Albums** groups by album title by default, so compilation tracks from different artists stay together. Editions remain separate. Songs follow disc/track order unless you choose another sort. Turn on **Split by artist** beside the Albums heading for artist-specific release rows; this preference is remembered. **Album Collections** offers your named collections; **Folders** offers indexed directories and includes their indexed subfolders. These views read the library database without scanning your music folders. Favorites, Never Played, Unfinished, and Not in Playlists narrow the track list. Up Next opens the queue, History opens listening history, and the Playlists headings open playlist management.

Switching sidebar views or choosing another browsing group clears the previous search, year, folder, and column filters. You can then narrow the new view. **Entire library** search ignores those restrictions; **Current view** searches within them. Clearing the search returns to the current view. Browsing does not change the playing queue. The **Last local session** startup preference also restores the selected artist, release, collection, or folder.

Select tracks and choose **New Playlist from Selection**. Playlists preserve intentional repeats. **Manage Playlists** offers lock, versions, bulk deletion with undo, comparison, reverse, split, merge, union, intersection, and difference. Smart playlists use nested All / Any groups, sorting, track limits, and duration limits. Membership rules refer to the IDs in Manage Playlists. The rule preview reads the database, never the music directories.

The **Playlist Draft** pane keeps albums and songs visible while you browse. Add album groups, expand them, remove individual tracks, move groups, undo, and save a regular playlist. Changes never affect the source recordings.

Double-click a song or select it and press Return to start there and continue through the following songs in the displayed order. This respects the current filters and sort. Selecting several songs plays only those selected songs. With no selection, **Play Selected** starts the whole displayed list. Shuffle and repeat follow their chosen settings; **Stop After This Track** stops after the current song.

**Up Next** is independent of saved lists. Starting from a single song snapshots the displayed list, so later browsing does not change playback. Play Next inserts after the current occurrence; Play Last appends. Move or remove future entries with the buttons or keyboard. Save a named session to restore paused. One-time files are omitted. Bookmarks, A–B repeat, six shuffle modes, repeat controls, and the sleep timer are in Playback.

The Equalizer dialog has ten bands, preamp, bypass, flat reset, presets, normalization, and crossfade. Select **Measure Selected Loudness…** to analyze known files. Album mode uses one release gain when the known release has sufficient measured data; otherwise the status identifies track-gain fallback. A visit keeps its gain while analysis finishes. Peak protection follows EQ and crossfade. Output changes pause playback; choose a device explicitly before resuming if one disconnects. System default selects the current endpoint; changing the system default pauses instead of moving sound to speakers.

Music Responsive scenes use local samples. Ambient uses its own clock and seed. Choose Aurora, Kaleidoscope, or Fireflies. Escape returns focus to the tracks. Spotify is unavailable pending the permission review; the local build has no Spotify dependency.

History counts actual rendered listening time, not seek distance. Pause History also stops automatic position and shuffle saving. Explicitly saved sessions and bookmarks still store their chosen positions. Clear a date range or all events in Listening History; ratings and favorites remain.

Backups contain the database, references, lists, versions, history, sessions, settings, and presets. They do not contain music recordings. The restore preview validates the backup and saves a rollback copy. Scheduled backups are off by default; enabling them keeps the chosen number in private app storage. Manual copies are never automatically removed.

The default profile is `~/Library/Application Support/GenesJukebox/Gene’s Jukebox` on macOS and `~/.local/share/GenesJukebox/Gene’s Jukebox` on Linux (or the configured XDG data directory). File also offers Open Profile, Open Profile Read-only, and Create Portable Profile. To use a portable profile, launch with `--profile /absolute/application/folder --create-profile` once, then omit `--create-profile`. Keep this folder separate from music. A missing explicit profile is never silently recreated. `--read-only` allows an existing read-only profile.

MP3, Ogg Vorbis/Opus/FLAC, native FLAC, integer/float WAV, AIFF/AIFC, AAC-LC/HE-AAC and ALAC in M4A, ADTS AAC, WebM Opus/Vorbis, and Matroska FLAC/Opus use bundled FFmpeg libraries. Tested additions include WavPack, WMA, TTA, CAF PCM, and MPEG Layer II. Uncommon profiles may be unsupported. No separate player or codec pack is needed. A damaged or unsupported track reports an error and leaves the file intact. Missing library entries retain their positions; use **Locate File…** to select a replacement.

Default shortcuts: Space plays/pauses, Return plays selected tracks, Ctrl/Cmd+F focuses search, Ctrl/Cmd+O opens once, Ctrl/Cmd+N creates a playlist, Ctrl/Cmd+I opens details, Ctrl/Cmd+Z undoes an edit, Alt+Up/Down reorders a playlist occurrence. Preferences lets you remap shortcuts, change text size and row height, select a theme, and choose output devices.

About, help, icons, and scenes work offline. There are no telemetry, update checks, online artwork requests, or external metadata lookups.
