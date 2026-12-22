# Gene’s Jukebox

**Codex implementation specification 1.0 · December 22, 2026**

Gene’s Jukebox is a free, open-source desktop music player for macOS and Linux. Windows is a welcome extra. It opens on your collection. Pick a record, find a song, or build a playlist without losing your place. The entire local player works offline without an account, subscription, or external service.

## Start here

Place this file in the intended project directory and give Codex CLI the following goal.

```text
/goal Build, test, and package Gene’s Jukebox from Genes_Jukebox_Design.md. Complete all required local features and the Spotify work permitted by §6. Resolve unspecified details yourself. Follow §10, verify the packaged player, and record evidence and any genuine blockers. Continue through implementation, testing, and fixes.
```

**For the implementing agent.** This file is the full handoff. No earlier chat is required. Inspect the repository, respect existing instructions and unrelated work, then implement the application. Work through the milestones without waiting for sign-off between them. Use the available tools to run the result, observe failures, fix them, and retest. A plan, scaffold, demonstration screen, or test suite alone is insufficient.

| Decision | Direction |
| --- | --- |
| Required platforms | Native macOS and desktop Linux builds. Exercise the host’s actual architecture. Use Apple silicon and Ubuntu 24.04 LTS x86-64 as reference targets. Preserve Intel Mac compatibility where supported. |
| Optional platform | Keep the code portable to Windows. Attempt a Windows build if a suitable environment is available after the required work. Windows cannot block completion. |
| License | Apache License, Version 2.0 for the project’s original code. Third-party components retain their terms. See §10. |
| Default stack | C++20, CMake, Qt 6 Widgets, SQLite with FTS5, FFmpeg libraries for decoding and resampling, miniaudio for output, and libebur128 for loudness. |
| Playback priority | MP3 and Ogg first, including Vorbis and Opus. Broad modern audio support is required. The format matrix and verification rules are in §§4 and 9. |
| Required scope | Every local feature in §§1–5 and 7–8, the local safeguards in §6, and the verification and delivery work in §§9–10. Finish all local enhancements in the same goal. |
| Spotify | Make the most useful compliant integration possible. Review the entire design, implement the permitted portions, and test with synthetic data. Keep excluded or unresolved behavior unavailable. Follow the decision procedure in §6. |

**Decision authority.** Resolve unspecified details with your best engineering judgment. Prefer privacy, user control, accurate playback, a fast keyboard-friendly interface, and maintainability. Treat stated defaults as the starting implementation. Keep the Apache-2.0 license, required platforms, file safety, and privacy requirements fixed. Change a technical default when testing or licensing shows a concrete reason, preserve the behavior, and briefly record the choice. Never infer file permission, credentials, Spotify approval, or permission to publish.

**Working boundaries.** Install project dependencies in the development workspace where possible. Use permitted sources for build tools, dependencies, and documentation. Respect the environment’s access controls. Keep all testing in an isolated profile with generated or properly licensed test media. Do not scan or modify anyone’s music, use real music-service accounts, publish, push, purchase, sign up, or request secrets. If an external dependency is unavailable, finish independent work and provide an exact way to resume the blocked check.

## Feature list at a glance

| Area | What the listener can do | Scope |
| --- | --- | --- |
| Library | Scan chosen folders on request, review additions, browse actual paths, relink missing files | Required |
| Desktop | Use a classic column browser, sortable track table, keyboard controls, and instant filtering | Required |
| Playlists | Create, edit, reorder, undo, and delete several playlists at once. Build live lists with rules | Required |
| Formats | Play MP3, Ogg Vorbis, Ogg Opus, FLAC, AAC, ALAC, WAV, AIFF, WebM, Matroska audio, and additional supported files | Required |
| Sound | Play gaplessly, crossfade, shuffle, normalize loudness, and save graphic EQ presets | Required |
| Visuals and listening history | Run full-screen music-responsive scenes, rate tracks, and inspect private play history | Required |
| Ownership | Keep an independent SQLite library, restore from backup, and use the app without network access | Required |
| Albums and discovery | Collect whole releases, find playlists by song or artist, compare lists, and review duplicates | Required |
| Playback and customization | Choose six shuffle modes, resume named queues, use a mini-player, and customize the interface | Required |
| Spotify organization | Save albums, follow artists, add songs or albums to drafts, and remove several playlists from the library | Conditional on the review in §6 |
| Spotify playback | Control an official player, choose a device, and see the current queue | Conditional on the review in §6 |
| Spotify discovery and visuals | Find public playlists by their contents or run independent Ambient scenes during Spotify use | On hold. See §6 for the limits and available alternatives |

**Design priority.** The local player must remain complete if Spotify access changes or disappears. Keep the Spotify integration optional, disabled by default, and outside the standalone local build. The preferred integrated design is a dedicated Spotify view in the same window if the combined product meets Spotify’s rules.

## 1. The library belongs to the listener

**Only the listener can initiate a search for music on disk.** Each request names the directories it covers. Gene’s Jukebox never treats a previous scan as permission for another.

| Action | What happens |
| --- | --- |
| First launch | Show an empty library with **Scan Selected Folders…** and **Open for Playback…**. Do not inspect the system Music folder. |
| Scan Selected Folders… | Select local directories and show the precise paths. Let the listener include subfolders per path, initially off. Skip symbolic links, junctions, and nested mounts that could extend the scan. |
| Review results | Group new tracks, existing entries, possible duplicates, changed files, and errors. **Add Selected** commits only approved additions. Cancel leaves the library unchanged. |
| Open for Playback… | Play the chosen file once. It stays out of the library, ratings, permanent history, and saved playlists. Keep it out of app-managed recent files, caches, backups, sessions, and persistent queues. Apply this to files opened from the OS or dropped on the player. |
| Filter Library | Search the local SQLite database as the listener types. Folder browsing, sorting, and smart playlists use the same database. |
| Start again or attach a drive | Reopen the saved library. No folder enumeration, file watching, background discovery, or automatic rescan. |
| Encounter a missing track | Keep its row, rating, history, and playlist positions. Offer **Locate File…** to relink that entry to a file the listener chooses. Never hunt for a replacement. |

**Music folders are read-only by design.** Import stores a reference to the original path. Reading a known file for playback or loudness measurement grants no permission to inspect its neighbors. Store title corrections, ratings, analysis results, and cached artwork in the app’s private data directory. Never write tags, sidecar files, thumbnails, or databases beside the music. Never use a music track as an export or backup destination. A user-requested playlist export may write only its specified new file or an explicitly confirmed existing playlist.

Revalidate each selected root and each file before opening. Do not follow a substituted link outside the reviewed selection. Scan on a worker, show progress and errors, support cancellation, and commit approved entries in a transaction. Use the OS file picker only in response to an explicit request. A dropped folder opens the scan confirmation with that path selected. Merely dropping it grants no scan permission.

**Remove from Playlist** changes one list. **Remove from Library** explains the effect on saved lists and offers undo. Neither action changes the file on disk. Omit file deletion, moving, renaming, and tag writing. If a locked list uses a track, preserve its position as a recoverable unavailable entry or require an explicit unlock before removing the reference. Relinking preserves every occurrence.

### Metadata, albums, and duplicate review

- Keep a stable ID for each local track. Rescanning the same known path must not create another copy. Show proposed metadata changes for review and preserve the listener’s title corrections, tags, and notes separately from the file’s original values.
- Group releases by album and album artist, with edition and disc information where available. Keep original release year and reissue year distinct. Let the listener correct groupings for compilations, different editions, and untagged files in SQLite. Never merge releases solely because their names match.
- **Album Collections** are named, ordered lists of releases. One release can belong to several collections. Adding a release keeps its discs together. Opening the collection resolves the current approved library entries. Saving it as a regular playlist freezes the current track order.
- **Check Album** flags gaps when track numbering or declared totals provide evidence. Show unknown totals as unknown. Never search a drive or the internet for missing tracks.
- **Review Duplicates** compares indexed metadata first. Show title, artist, duration, edition, format, quality, and path side by side. On request, compare the selected known files byte for byte. Keep possible variants, remasters, and exact matches distinct. The listener can keep both, dismiss a suggestion, or review a library removal. Never delete files or silently consolidate ratings, history, or playlists.

## 2. One window built around the track list

Use the information density of early iTunes. Keep the track list visible while the listener browses, narrows a selection, or assembles a playlist.

| Area | Local library behavior |
| --- | --- |
| Top bar | Previous, play/pause, next, current track, elapsed time, seek, volume, shuffle, repeat, and a persistent search field. |
| Left sidebar | Music, Albums, Album Collections, Artists, Favorites, Folders, Up Next, History, Playlists, and Smart Playlists. A small **+** creates a playlist. Spotify appears here when enabled. |
| Column browser | Collapsible lists for Genre, Artist, and Album. Each selection narrows the next list. Year and actual folder path are available as filters. |
| Track table | Title, time, artist, album, track number, genre, year, rating, and plays. Optional columns include album artist, disc, date added, last played, format, and path. Remember column order, width, visibility, and sort per view. |
| Status bar | Track count and total playing time for the current selection or view. Make the queue and visualizer accessible with one action. |

Search defaults to the entire local collection. A scope control narrows it to the current playlist or folder. Clearing the query restores the previous selection and scroll position. The folder tree reflects indexed paths, including untagged files. Expanding it requires no access to music folders.

### Finding music and customizing the window

- Match words across title, artist, album artist, album, genre, year, folder, filename, personal tags, and notes. Support quoted phrases, exclusions, and field filters. Treat case and accents flexibly. For example, `artist:"Nina Simone" year:1960-1969 -live` narrows a decade of recordings. Save a search as a smart playlist.
- Make **Favorite** independent of the one-to-five-star rating. Browse favorites by genre, year, artist, or album. Allow personal labels such as *instrumental* or *skip this edition*. Labels are manual. Do not claim to detect AI-generated recordings.
- Show codec, bitrate, sample rate, bit depth, and duration when known. Use an empty value for missing information. Offer list and artwork views, collapsible cover art, adjustable text and row height, and light, dark, and system themes.
- Support keyboard navigation, screen-reader names for controls, visible focus, remappable shortcuts, and keyboard alternatives to dragging. A mini-player offers transport, seek, volume, and a return to the selected track. Support system media keys when available and relinquish control when inactive. Do not publish local listening data to external services. Remember window layouts and move windows back on screen when a monitor disappears.
- Start in the local library by default. Allow another local view or the last local session. Restore paused. Never start playback, sign into Spotify, or initiate a scan on launch.

## 3. Local playlists and the queue

**Make a playlist in one pass.** Filter the library, select tracks, choose **New Playlist from Selection**, type a name, and press Enter. The new list preserves the visible order. The original search and selection remain available.

- Drag a selection onto a playlist or use **Add to Playlist…** from the keyboard. Offer **Skip Existing** or **Add Again** for duplicates. An intentional repeat has its own position.
- Reorder by dragging or keyboard, rename, duplicate, undo edits, and remove entries without affecting other lists. Sorting the table temporarily leaves the saved order intact.
- **Play Next** and **Play Last** change only Up Next. Shuffle uses a temporary order. **Save Queue as Playlist** makes an independent copy.
- Import and export local M3U8 playlists on request. Export only local references, warning that paths can reveal personal information. Resolve imported paths against known library entries only. Ignore network URLs. Report unmatched entries and let the listener initiate a separate folder scan.
- Smart playlists support **all**, **any**, and nested rule groups, plus sorting, limits, and a live match count. Offer **Save as Regular Playlist** to freeze the result.

**Edit alongside the library.** Keep a draft in a side pane while browsing. Drag in two albums and put a song between them. Move an album as a group, expand it to omit a bonus track, then undo the omission or save the draft. Preserve disc and track order within each group. A regular playlist stores individual occurrences, so later imports cannot alter it.

### Find and organize playlists

**Show Containing Playlists** works from a song, artist, or album. Show matching regular and smart playlists, each matching position, and a shortcut to that row. Let the listener add or remove a selection in several unlocked regular playlists with one preview and undo. For a smart list, open its rules.

**Find Playlists** takes several songs or artists. Choose **All**, **Any**, or **At least N** distinct criteria and optional exclusions. Repeated plays of one song satisfy one criterion. Match a specific recording by its library ID. Match an artist by a credited artist field, with a choice to include guest credits. Display which criteria matched. Include filters for empty lists and tracks that appear in no regular playlist.

*Example.* Find lists with a particular Miles Davis recording and at least one Joni Mitchell song, excluding any list with a specified live version. Open the matching songs in context, select the lists, and play them together without editing the originals.

| Operation | Result after preview |
| --- | --- |
| Clone, reverse, or split at a selected row | Create one or more new lists. Preserve every occurrence in the requested order. |
| Merge | Append lists in the chosen order. Keep deliberate repeats unless the listener opts to remove them. |
| Compare | Show shared tracks, tracks unique to each list, and differing repeat counts. |
| Union, intersection, or difference | Return one occurrence per library ID. Union follows first appearance across lists. Intersection and A minus B follow A’s order. |
| Remove repeated entries | Keep the first occurrence of each track ID by default. Let the listener change the selection. Different recordings remain separate. |

These operations produce new regular lists by default. Keep the source lists intact. **Lock** protects a list’s name, order, contents, rules, and deletion until explicitly unlocked. A locked smart list still updates its matches. Keep local versions of committed edits. Preview and restore a version as a copy or, after confirmation, as a new revision.

**Delete old local playlists in one pass.** Open **Manage Playlists** to filter by name, regular or smart, empty lists, or last edit date. Exclude locked lists and identify dependent smart rules before deletion. Require those references to be resolved first. Select one or more rows with checkboxes, Ctrl/Cmd-click, or Shift-click. Press Delete or click **Delete Playlists**. Show the count and names in one confirmation. Allow one Undo for the entire group, including saved order and smart rules. Removing lists leaves the queue, music files, library entries, ratings, and history untouched.

### Smart playlists

Combine text, numeric, date, rating, favorite, genre, artist, album, folder, format, duration, play count, skip count, last play, date added, tags, and playlist membership rules. Offer contains, exact, excludes, greater or less than, range, within the past, older than, empty, and never played where meaningful. Reject circular playlist references and identify the loop.

Reevaluate affected rules after changes and at relevant date boundaries using SQLite alone. A playing queue keeps its current contents until the listener refreshes it. A limit may be a number of tracks or a duration. Show the result count and duration before saving.

**Example — Forgotten Favorites**

Match tracks rated at least four stars where the last play was more than 90 days ago or the track has never been played. Put never-played tracks first, then the least recently played. A newly played track drops out of the smart list without interrupting the active queue.

### Queue and listening sessions

- Play several selected lists together in the chosen order. **Play Next** inserts immediately after the current track, keeping each selection in order. **Play Last** appends. Let the listener move or remove future entries, clear upcoming tracks, or undo the last change. An explicit queue edit takes priority over shuffle. A saved queue excludes one-time files and warns about any omissions.
- **Save Session** captures the queue, order, current position, playback mode, and remaining shuffle entries. Restore paused. Offer named bookmarks within long tracks, A–B repeat, repeat one or all, stop after this track, and a sleep timer by duration or end of track, album, or list.
- When a queued file is missing, flag it and continue to the next available entry. Stop after one unsuccessful pass. Never loop endlessly, drop the library record, or search for another copy.

### Shuffle choices

Ordinary playback follows the displayed selection order. Repeat is off by default. Each queue occurrence, including an intentional duplicate, occupies its own place.

| Mode | Playback rule |
| --- | --- |
| Random | Choose independently at each step. Immediate repeats are possible. Continue until stopped or a timer expires. |
| Shuffle Once | Play each queued occurrence once in random order, then stop unless Repeat All is on. |
| Persistent Shuffle | Save the remaining shuffled order across restarts. Resuming continues the same pass. |
| Album Shuffle | Shuffle releases as units. Play selected tracks in disc and track order within each release. Keep unrelated ungrouped tracks separate. |
| Artist Shuffle | Prefer a different artist from the last one when possible. Exhaust each occurrence once per pass. |
| Rediscovery | Favor never-played, rarely played, and long-unheard tracks from the selection. Draw without replacement. Use uniform shuffle when no play history exists. |

## 4. Local playback and sound

### Format coverage

Detect the container and codec from the authorized file’s contents. Extensions are hints for the file picker. An Ogg file may carry Vorbis, Opus, or FLAC. An M4A file may carry AAC or ALAC. Test the actual decoder and packaged dependencies for each pairing.

| Priority | Audio and container | Coverage to verify |
| --- | --- | --- |
| First | MP3 in MPEG audio files | Constant and variable bitrate, mono and stereo, ID3 tags, accurate duration and seeking, encoder delay and end padding when supplied |
| First | Vorbis in Ogg | `.ogg` and `.oga`, Unicode comments, seeking, final sample trimming |
| First | Opus in Ogg | `.opus` and `.ogg`, pre-skip, output gain, end trimming, 48 kHz decoding |
| Required | FLAC | Native `.flac` and Ogg FLAC, 16-bit and 24-bit sources, embedded art and tags |
| Required | PCM | WAV including integer and float samples, AIFF and uncompressed AIFC, common 16-bit and 24-bit music |
| Required | AAC | Unprotected AAC-LC in M4A/MP4 and ADTS `.aac`. Exercise HE-AAC too where a suitable fixture is available. |
| Required | Apple Lossless | ALAC in M4A, including high-resolution material |
| Required | WebM and Matroska audio | Audio-only WebM with Opus and Vorbis, and MKA with FLAC or Opus |
| Extended | Additional formats | Enable supported, safe local demuxers and decoders for WavPack, Monkey’s Audio, WMA, Musepack, TTA, CAF, MPEG Layer II, Ogg Speex, and DSF/DFF where practical. Convert DSD to PCM for processing. Record tested variants separately. |

**First** and **Required** both gate completion. Implement the first three before the rest. Maximize coverage beyond this table with the same engine wherever safe and license-compatible. Keep uncommon profiles explicitly marked as tested, untested, or unsupported. One successful file never proves every profile. No streaming URLs, remote playlist resolution, DRM bypass, proprietary streaming caches, or runtime codec downloads.

Support common sample rates from 8 to 192 kHz as the source permits. Preserve channels where supported. Provide a safe stereo downmix for multichannel input and a consistent mono path. Resample to the selected device format. Show the source format and actual output format separately in track details. If a file is damaged, protected, or unsupported, give a specific error if known, retain the file, and let playback advance.

### Audio behavior

- **Output device.** Choose a local device or follow the system default. Pause if the selected device disappears. Ask before changing outputs to prevent unexpected playback through speakers.
- **Loudness normalization.** Enable track mode by default. Read existing gain information when available. Otherwise measure the selected local recordings after an approved import or at playback and store the result in SQLite for library entries only. Apply gain in memory. If measurement is incomplete, allow playback without blocking and avoid sudden mid-song gain changes. Offer album mode to preserve intentional differences between songs, plus an off switch. Protect against clipping after gain, EQ, and crossfade.
- **Track transitions.** Default to gapless playback with crossfade off. Preload the next known track and honor encoder delay and padding when available. Let the listener set a crossfade duration and preserve gapless transitions between consecutive tracks of an album.
- **Equalizer.** Provide a graphic EQ with preamp, flat reset, instant bypass, and named custom presets. Changing presets must leave playback and the source files intact.

### Audio engine and defaults

Use one continuously open output stream. Keep the current and next decoder on workers with bounded buffers. Decode to floating-point PCM, honor codec timing, convert rates and channels, apply per-track or shared album gain, mix the transition, then apply EQ, output gain, and peak protection. Account for decoder and resampler delay exactly once. On seek or source change, discard obsolete buffered samples. Use the audio output clock for position and listening time.

Keep file I/O, database work, allocation, blocking locks, logging, and graphics off the real-time callback. Pass a bounded copy of local samples to the visualizer worker. Drop visual updates under load before risking audio dropouts. Never capture the microphone or system output.

| Setting | Initial behavior |
| --- | --- |
| Loudness | Track normalization on. Start at −18 LUFS integrated with a −1 dBTP ceiling. Prefer valid ReplayGain or R128 tags with correct reference conversion. Account for decoder-applied gain. Measure missing values from approved tracks in a cancellable low-priority queue. Skip silence and invalid values safely. |
| Album mode | Use one gain for the release, preserving track-to-track differences. If album information is incomplete, identify the fallback. Keep a constant gain for the current track while analysis finishes. |
| Gapless and fade | Gapless on. Crossfade off. When enabled, start at 5 seconds, adjustable from 0 to 12 seconds. Use an equal-power curve, cap the overlap for short tracks, and keep consecutive album tracks gapless by default. |
| EQ | Ten graphic bands spanning approximately 31 Hz to 16 kHz, ±12 dB, a preamp, bypass, flat reset, and named presets. Smooth live adjustments. |
| Other defaults | Start paused, repeat and shuffle off. Use Shuffle Once when shuffle is first selected. Keep local history on with a visible pause control. Scheduled backups off. Keep the last ten scheduled backups when enabled, never automatically delete manual copies. |

### Local history and statistics

Rate, favorite, or annotate any library entry. Show a searchable timeline by date, song, artist, or album, with play counts, skip counts, listening time, recently added, never played, and unfinished tracks. Relinking a file preserves its entry and history.

**Counting rules.** Count one play per visit after listening to half the track or four minutes, whichever comes first. Count a manual Next before that point as one skip. Pausing, seeking, or restarting the app adds no listening time by itself. Count elapsed playback only. Resuming the same visit must not count it twice.

Allow pausing history and clearing it for a date range or entirely. Recompute affected counts and smart playlists after clearing. Keep ratings and favorites. While history is paused, do not record events, update counts, or automatically save new playback positions or shuffle progress. Explain that a manually saved bookmark or session still stores its chosen position.

## 5. Local visualizers

The listener can choose the same visual scene in either mode. The scene gets its motion from a different source.

| Mode | Where it works | What drives it |
| --- | --- | --- |
| **Music Responsive** | Local playback | Samples from the local decoder. Bass, transients, and frequency bands can control movement, brightness, and detail. |
| **Ambient** | Local playback or silence | A monotonic clock, an independent random seed, and manual controls for scene, speed, palette, and intensity. |

Implement all three scenes with the same controls in both modes.

| Scene | Music Responsive | Ambient |
| --- | --- | --- |
| **Aurora** | Bass swells lift ribbons of emerald and warm gold. Treble brings out fine sparks. | Slow waves bend the ribbons as sparks drift through them. |
| **Kaleidoscope** | A stained-glass pattern unfolds on strong beats. Softer notes reveal smaller facets. | Two layers turn at slightly different speeds, forming changing patterns. |
| **Fireflies** | Notes scatter glowing particles across a twilight landscape. Sustained sounds leave long trails. | Clusters wander through the trees and brighten on independent cycles. |

**Ambient must be independent of playback.** Only the listener or the scene’s own timer changes the animation. Never pass Spotify audio, elapsed time, play state, track changes, artwork, colors, metadata, microphone input, or system audio capture to the renderer. Pausing, skipping, seeking, or changing volume leaves the animation unchanged.

Support windowed and full-screen display, monitor selection, favorite presets, reduced motion, and Escape to return. Stop a reactive scene if its local source ends. A local Ambient scene can continue in silence.

**Visualizer use with Spotify is on hold.** Close the active scene before entering the Spotify view or starting Spotify playback. Block both visualizer controls in that context. Independently timed Ambient is a future proposal only, subject to the whole-app review below. Any permitted future layout would have to keep the required artwork, metadata, attribution, and links visible and unobstructed.

## 6. Optional Spotify integration

### How to decide without waiting for the owner

1. **Separate the deliverables.** Build the complete offline player first. The standalone local target must compile, launch, and pass its checks without Spotify credentials, a Spotify client, a network, or a Spotify-specific runtime. Put any allowed integration behind a separate opt-in build option, off by default. Hiding a view does not resolve a policy conflict.
2. **Review each workflow and the combined application.** Before using Spotify materials, apply the coding-tool restrictions below. Check the current official terms, policy, access tier, design guidelines, and relevant API references when allowed. Record the review date, decisive links, affected features, and reasoning in `docs/spotify-review.md`. Distinguish published restrictions from deliberate project precautions. If sources are unavailable, record what remains unverified. Do not fill gaps in permission by guessing.
3. **Implement what is clearly permitted.** Where the overall integration and individual workflow are allowed, implement the real optional adapter and user interface, with tests against a local fake transport that uses only invented fixtures. No account is needed for this test path. Do not stop at a mock for an allowed, implementable workflow. Keep test controls and synthetic catalogs out of production.
4. **Handle uncertainty narrowly.** For a missing endpoint, deny the unsupported action and offer a permitted handoff to the official client where appropriate. Omit prohibited workflows. Defer anything requiring unconfirmed permission. If the whole combination is unresolved, keep the shipped product standalone, complete independent local behavior and provider-neutral boundary tests, and document the outstanding question. Do not build a restricted workflow behind a disabled switch.
5. **Finish unattended.** Never log in to Spotify, request credentials, apply for approval, contact Spotify staff, or feed live user or catalog data to Codex. Write a separate, explicitly invoked owner smoke test for permitted live functions. Report each as verified with invented data, pending live verification, excluded, or awaiting permission. Missing credentials and external approval do not block the offline deliverable.

### Before building or enabling Spotify features

**Spotify’s rules are a release requirement and a design constraint.** Review the combined product before developing any live integration, including the effect of the local player, audio processing, and visuals. Controlling a background Spotify player counts as streaming under Spotify’s terms. A separate tab, personal use, and an open-source license do not exempt the application. If compliance of the combined product is unclear, leave the integration out of the working build and document the clarification needed for a future review.

The intended contribution is a keyboard-accessible way to assemble and review playlists while keeping the destination visible. Spotify requires independent value and prior written permission to reproduce or replace its core experience. If the proposed design would do that, limit the Spotify scope to permitted actions and links until written permission exists. No permission or endorsement is assumed here.

| Review | Requirement for Gene’s Jukebox |
| --- | --- |
| Access | Start with personal, noncommercial use. The Personal tier requires a Premium owner and allows up to five additional named users. Require Premium for music playback. Do not distribute personal credentials. Public Spotify access requires the applicable Business verification and integration approval. Keep the standalone local edition independently distributable. |
| Terms and privacy | Before installation or signup, provide the required privacy notice. Require acceptance of end-user terms meeting Spotify’s requirements. Explain the actual data flows, permissions, retention, and disconnect steps. Exclude children from Spotify access as required. Review license compatibility before distribution. |
| Presentation | Follow Spotify’s current naming, logo, artwork, typography, controls, and content classification rules. Preserve supplied content and link back to the relevant Spotify item. Keep cover art, metadata, attribution, and links visible during streaming, including in compact views. Never crop, obscure, or animate Spotify artwork. |
| Browsing limits | Show at most 20 items per Spotify browsing content set, followed by a link to Spotify. Do not concatenate pages to evade this limit. Use **Open Spotify** if the requested edit or review cannot fit a permitted interface. API batch sizes do not determine display permissions. |
| Audio and playback | No recording, ripping, offline copies, visual synchronization, loudness processing, EQ, transitions, overlap, mixed queues, or sequencing across services. Do not integrate outside streams, lyrics, or other services’ content. Never use loopback or a microphone to capture playback. |
| Data and automation | No scraping, crawling, persistent Spotify catalog, derived metrics, profile building, content analysis, or automatic background collection. No artificial plays or follows. Keep Spotify data out of machine learning, assistants, and recommendation models. No voice, biometric, or gesture controller. |
| Funding | No advertising, sponsorship, payment, subscription prompts, or sales through the Spotify-enabled app. Keep the personal project mentions in §8 informational. |
| Development | Use invented test fixtures. Keep real Spotify playlists, metadata, artwork, account information, tokens, and responses out of AI tools and logs. Use Spotify documentation, sample materials, and APIs with AI coding tools only for development and only when the provider meets the retention, training, and disclosure conditions in §IV.4 of the Developer Terms. |

Record the date, terms, allowed uses, and any required permissions for each integration review. Repeat before release and when Spotify changes its terms, access tiers, or endpoints. A documented API call alone does not establish permission for the surrounding feature.

### Proposed controls after review

If enabled, the Spotify sidebar item opens a dedicated view in the same window. The focus is a keyboard-accessible library and playlist editor. Keep the destination playlist visible while the listener browses, with playback controls and a device selector always within reach. Keep the local library functional even if Spotify changes its API or disappears.

| Concern | Proposed behavior |
| --- | --- |
| Connection | Off by default. Connect only on request. Explain permissions before sign-in. Use the system browser and authorization code flow with PKCE, a registered numeric loopback redirect, and state validation. Request only necessary scopes. No embedded client secret. Keep tokens only in the operating system’s credential store or in memory for the session. |
| Playback | Use the Web API to control an official Spotify Connect device. The desktop client can run in the background. A separately installed Spotify Soloist is an optional headless device where supported. Its builds expire after 90 days. Never bundle Soloist or its keys. |
| Browsing | Keep Spotify search, playlists, and queue in their own view. Respect available actions. Provide **Open Spotify** when an item cannot be displayed or edited through the API. |
| Switching sources | Preserve the local queue and position. When switching playback sources, pause the active source and confirm it has stopped. If state is uncertain, cancel the handoff and show how to leave the Spotify session. Require a separate Play action. No combined queue, automatic handoff, overlap, or transition sound. |
| Audio and data | Spotify handles its own audio and normalization. Keep its content out of local EQ, crossfade, loudness analysis, visualizer inputs, smart playlists, listening statistics, and the SQLite music catalog. |
| Disconnect | Provide a visible **Disconnect** command. Immediately stop requests and purge tokens, temporary content, drafts, and personal data, including on withdrawal of permission. Spotify requires deletion of personal data within five days. Leave all local data unchanged. |

Keep only essential temporary metadata and artwork for the active interaction. Clear temporary data when it is no longer required. Honor denied scopes and account restrictions. On quota or rate limits, honor Spotify’s retry instructions, show a clear status, and let the listener cancel. Never replay uncertain writes blindly. A failed connection must leave every independent local feature usable.

### Find and save favorites

Within the Spotify view, prioritize music. Give **Saved Albums**, **Followed Artists**, **Liked Songs**, and **Playlists** permanent places in the Spotify sidebar. Make the following actions visible in the relevant rows and in Now Playing. The listener should never need to play a track to organize it.

| Goal | Action and result |
| --- | --- |
| Favorite an album | **Save Album** adds that release to Spotify’s Saved Albums. Show **Saved** after confirmation. Saving an album leaves individual song likes and artist follows alone. |
| Keep a song | Use Spotify’s **+** control to add a track to Liked Songs. Show the current state and confirm changes. Keep **Add to Playlist…** separate. |
| Browse an artist | **Follow Artist** includes the artist in Followed Artists. Click an artist to see releases, choose an album, then select songs. Keep a visible path back to the artist and previous results. |
| Keep a playlist | **Save Playlist** adds it to the Spotify library. Distinguish playlists the listener owns, can edit collaboratively, or only follows. |
| Find something again | Keep a visible path back to the last artist, release, playlist, or search. Clearly label limited results and offer **Open Spotify** for more. **Search Spotify** explicitly searches the wider catalog. |

Confirm changes against Spotify. Use temporary data needed for the current interaction and discard it when finished. Keep Spotify favorites out of the local SQLite library. Preserve Spotify’s supplied titles, artwork, attribution, and links. Follow Spotify’s display limits for browsing sets and provide **Open Spotify** for further browsing and unsupported actions. Spotify’s API does not expose playlist folders or the track lists of Spotify-owned playlists.

### Search, discovery, and the live queue

| Request | Proposed behavior or limit |
| --- | --- |
| Search the catalog | Offer music categories and explicit artist, album, song, genre, and year or range fields where supported. Keep podcasts and audiobooks out of music searches. Never upload the local search box. |
| See recent releases from followed artists | Let the listener open a chosen followed artist and request releases by album, single, compilation, or appearance where available. A consolidated feed requiring background collection or derived ranking stays on hold. |
| Find public playlists | Offer Spotify’s playlist keyword search. Label results **Playlist search**. A keyword hit does not establish that a particular recording or artist appears in it. |
| Find playlists that contain a song or artist | **On hold for Spotify.** There is no documented global reverse lookup. The artist and track search fields cannot test playlist membership. Some user-owned lists can be read with appropriate access. Spotify-owned item lists are unavailable. No crawler, bulk scan, third-party index, or persistent Spotify membership database. |
| Explore a few chosen playlists | Even checking selected lists against track or artist IDs needs review under Spotify’s analysis rules. If expressly permitted, run only on request and distinguish verified matches, checked lists without a match, and inaccessible or partially checked lists. Never imply complete coverage. |
| Organize and share Liked Songs | Where permitted, let a listener explicitly copy selected songs into an ordinary private Spotify playlist, review, and then open Spotify to share it. Never create an automatic mirror. Keep inferred genres, AI detection, personal tags, smart rules, and derived statistics out of this view. |
| Manage playback | Show the available device, controls, and queue. Offer **Add to Queue** if allowed. The Web API provides no general queue editor for arbitrary repositioning, removal, clearing, or guaranteed insertion immediately after the current track. Use Spotify for those controls. |

### Build a playlist without losing your place

1. Choose **New Playlist** or **Edit Playlist**. Open the destination in a side pane. New Spotify playlists default to **Private** in Gene’s Jukebox. Offer an explicit choice to make one public.
2. Drag in individual tracks, multiple selections, or entire albums from the browser. The keyboard equivalent is **Add to Playlist…**. **New Playlist from Selection** skips the empty-list step. Keep the draft visible as the listener changes artists, albums, and search results.
3. Show each dropped album as a collapsible group. Drag the group to move the whole album or expand it to exclude a song. Preserve disc and track order. Allow a single song before, between, or after albums. Show the proposed order and any unavailable items. Preserve intentional repeats. Keep automated duplicate detection and comparisons in the local player only.
4. **Save to Spotify** commits the reviewed changes. Before saving, **Undo** and **Discard** affect only the draft. Spotify stores an ordered list of tracks. Album groups are an editing convenience and do not automatically update when a release changes. On reopening, offer to select a continuous run from the same release as a group.
5. Allow owners to rename playlists and change their descriptions or visibility when permitted. Collaborative lists must remain private. Manage invitations in Spotify. Enable track insertion, removal, and reordering only with edit rights. Clearly distinguish **Remove Songs from Playlist** from removing the playlist itself. In read-only views, explain unavailable actions.

**Example.** To make *Sunday Drive*, drag in two albums, place one song between them, and expand the second album to remove the bonus tracks. Save once. The playlist appears in the listener’s Spotify account in that order. Neither album needs to be saved first.

**Implementation.** Request all pages for each selected release. Insert track URIs in the reviewed order, at most 100 per request. If the complete draft cannot be reviewed within Spotify’s display rules, hand the task off to Spotify before writing any changes. Create new lists with an explicit privacy flag. For existing lists use targeted edits and current playlist versions. Refresh and reconcile concurrent changes before relying on positions. If exact removal of a repeated track is uncertain, explain the ambiguity before writing. Never clear a playlist to simulate an edit. If a save is interrupted, show what succeeded and refresh before retrying to prevent duplicates.

### Remove old Spotify playlists quickly

Use **Manage Playlists** with the same multi-select gestures as the local view. Show name, owner, visibility, and item count. Filter by name, **Mine**, **Following**, or **Empty**. Spotify’s playlist listing lacks reliable creation and last-played dates. Keep decisions about age with the listener.

- Select several lists without opening each one. Keep a running count in the permitted view. A filter change must never silently include hidden rows in the removal. Review names and owners, especially when names repeat.
- Press Delete or choose **Remove from My Library**. Confirm once for the selection. Explain that other followers can retain access. Never clear the playlists’ contents, remove individual song likes, or change local music.
- Send only reviewed playlist URIs. The API permits up to 40 per request. Respect the smaller display and review limits. Refresh and report successful and failed removals. Offer a brief **Undo** that attempts to save the removed playlists again while accessible. Recheck the result and identify any that could not be restored. Do not promise permanent deletion or a full rollback.

For prior Spotify playlist versions, direct owners and collaborators to Spotify’s own recovery features. An API snapshot identifies a playlist version for coordinating edits. It does not provide a general version browser or a guarantee of restoration.

## 7. Privacy and ownership

The local player makes no outbound requests. Bundle fonts, icons, help, and visualizer assets. No telemetry, analytics, advertising, tracking, crash uploads, silent update checks, automatic artwork retrieval, or online metadata searches. Never transmit local paths, tags, playlists, history, or local search text to Spotify.

### Backup, restore, and portability

- Keep a versioned SQLite database in the user’s application data directory. Back up the database safely before schema upgrades. Offer manual backup and optional scheduled local backups with a user-chosen retention limit. Place automatic copies in protected app storage and never traverse a music directory.
- Include library references, corrections, tags, album collections, playlists, rules, versions, ratings, history, sessions, presets, and settings. Exclude Spotify data, credentials, and recordings. Warn that a backup includes private paths and listening information, and that music files require a separate backup.
- Verify the backup and show a summary before restoring. Take a rollback copy before replacing any current data. A failed restore leaves the existing profile intact. Keep unresolved paths and allow explicit file relinking.
- Offer a portable local profile in an explicitly selected, writable application folder, separate from the music tree. Never put credentials in that folder. If it is missing, offer to locate it. If it cannot be written, offer read-only access. Never silently replace it with a blank library.

## 8. About Gene’s Jukebox

Display this personal note in **About Gene’s Jukebox**.

> I built Gene’s Jukebox for my own music collection, and I’m happy to share it with you. It’s free and open source. I can’t guarantee technical support or future updates.
>
> I’m also working on JapaneseChess.net and Vacantide.com.

Show both project names as plain text. Keep the About dialog available offline, with no promotional prompts or network requests.

## 9. Acceptance checks

Run the required checks on macOS and desktop Linux. Windows is optional. Each named row is an acceptance check. Automate repeatable tests and provide short reproducible procedures for device, listening, and appearance checks. Report evidence separately for each platform. Never use the owner’s music as a fixture.

Generate original tones, timing markers, silence, and transitions, plus a small fictional multi-disc collection with different editions, missing tags, deliberate duplicates, and embedded artwork. Include a simulated detached drive and read-only folders. Use test-only encoders or licensed fixtures so decoder tests run offline once dependencies are prepared. Do not rely on the production decoder to generate its own expected results.

Measure search latency from input event to visible rows on a seeded 100,000-track database. Record the release build, hardware, dataset, query mix, number of trials, and median and 95th percentile. Exercise queue controls during the benchmark. For audio, test the real decoding and mixing path through a PCM capture sink, then verify playback separately on native output hardware where available.

### Local player

| Check | Pass condition |
| --- | --- |
| No surprise imports | Put a new MP3 next to an indexed song. Restart, reconnect the drive, search, open a smart playlist, and play the original. The new song stays invisible until an explicit scan and approval. |
| Directory boundaries | Select one directory containing a link to an unselected sibling. Nothing in the sibling appears in scan results. Canceling creates no library entries. |
| File integrity | Use a read-only music tree. Import, rate, normalize, visualize, reorder, and remove tracks. File contents, names, tags, and directory entries remain identical. |
| Library independence | Start offline without Spotify installed. Local search, playback, playlists, EQ, and both visual modes work. A network trace shows no app-initiated outbound connections. |
| About | Open About offline. Check the open-source notice, support disclaimer, and both project names in plain text. Verify that no network request occurs and playback continues unchanged. |
| Fast filtering | On the recorded test machine with 100,000 indexed tracks, achieve a visible update within 100 ms for at least 95% of ordinary searches. Verify no music-directory reads while typing. |
| Missing drive | Disconnect a drive. Entries survive. Relinking one file preserves its rating and every playlist occurrence without searching the drive. |
| One-time playback | Open an unindexed song. After closing and reopening, it is absent from the library, playlists, saved queue, and listening history. |
| Album collections | Put a compilation in two collections. Remove it from one. The other retains disc and track order. A missing numbered track is flagged without a search. |
| Duplicate review | Compare identical copies with a remaster and a live version. Mark only verified matches as byte-identical. Dismissing all suggestions changes no library membership or source file. |
| Keyboard and layout | Build and play a playlist without a mouse. Relaunch after removing a monitor. The main window and mini-player are reachable with the saved density and columns. |
| Playlist safety | Build a list from filtered results, add a deliberate repeat, reorder, undo, and shuffle. The library and unrelated playlists retain their order and contents. |
| Local playlist cleanup | Delete a regular list and a smart list together. One Undo restores both with order and rules intact. Music and the active queue remain unchanged. |
| Playlist finder | Use lists containing one, both, and neither of two selected artists, plus a list containing an excluded song. Verify All, Any, At least N, and exclusions. Jump to each occurrence of a repeated track. |
| Set operations | Given A = [1, 2, 2, 3] and B = [2, 4], union is [1, 2, 3, 4], intersection is [2], A minus B is [1, 3], and merge retains all six entries. Originals stay intact. |
| Smart playlists | Test Forgotten Favorites at the 90-day boundary and after playback. Reject a circular dependency. A locked rule still refreshes while the playing queue stays unchanged. |
| Edit protection | Lock a playlist, try bulk deletion, and verify the locked list survives. Unlock, edit, then restore the earlier version. |
| Playlist import | Import an M3U8 with an unknown local path and a remote URL. Report both unresolved without accessing the directory or URL. |
| Shuffle and resume | Interrupt a persistent shuffle pass, restart, and finish without losing or repeating an occurrence. Verify album order, artist separation where possible, and the option for immediate repeats in Random. |
| Queue and timer | Save a paused session midway through a track. Reload at the same position and test Play Next, Play Last, A–B repeat, and a stop at the end of the album. |
| Sound | Play a continuous recording split into adjacent files. Gapless mode introduces no extra silence. Compare quiet and loud recordings with track normalization, then verify preserved relative levels in album mode. |
| Output and effects | Adjust EQ, bypass it, and restore a preset while crossfading. Check for clipping. Disconnect the chosen device and verify pause without unexpected speaker playback. |
| Local scenes | Verify that local transients change the responsive scene. An Ambient scene at a fixed elapsed time and seed is identical with or without local sound. Escape returns focus to the library. |
| Private history | Seek past the play threshold without listening. Verify no play. Pause history, play a song, and restart. No new event, count, position, or shuffle progress was saved. |
| Recovery | Restore a backup into a fresh profile. Lists, order, ratings, history, and rules return without scanning music directories or signing in. |
| Restore failure | Reject a corrupt backup without overwriting the current profile. Removing a portable drive never triggers profile recreation or music discovery. |
| Priority audio | For each MP3, Ogg Vorbis, and Ogg Opus fixture, import, play, seek near the start, middle and end, pause, resume, and reach EOF. Verify known time markers and decoded samples. Include misleading extensions, VBR, mono, stereo, non-ASCII tags, and missing art. |
| Format matrix | For every required codec/container combination in §4, exercise the packaged player with a known input, verify a non-silent expected signal, duration, seeking, tags where applicable, and clean termination. Record individual results per platform. |
| Gapless evidence | Split a known waveform into two lossless files. With processing bypassed and matching rates, the joined PCM must retain the expected sample count and sequence. Check valid delay and padding metadata on MP3, Vorbis, Opus, and AAC separately. Do not trim intentional silence. |
| Output accuracy | Exercise 44.1 to 48 kHz transitions, a 24-bit 96 kHz source, mono, and surround downmix. Record output with a test sink. Check duration, channels, no unexpected silence or stale audio after a seek, and finite samples. |
| Gain and EQ | Test two calibrated signals at different levels with adequate headroom. Track mode brings measured levels within 1 LU. Album mode preserves their level difference within 1 LU. Check an EQ band at its center frequency, bypass, output ceiling, exact fade duration, and silence handling. |
| Hostile or corrupt media | Test malformed tags, oversized artwork, truncation, a playlist disguised as audio, embedded external references, and a file swapped for a link. No network request, access to unapproved files, crash, or unbounded allocation occurs. |
| Long session | Run a repeatable mixed-format soak test with rapid skips, seeking, filtering, playlist edits, and full-screen scenes. Report underruns and memory growth. Reproduce and fix recurring stalls. |
| Library recovery | Interrupt an import and a schema upgrade in a disposable profile. Reopen without partial rows or silent loss. A second instance cannot corrupt the same profile. |
| Packaged launch | Install or unpack into a clean location with a fresh profile and no checkout on the runtime search path. Launch, import fixtures on request, play all priority formats, edit a playlist, quit, and reopen offline. |
| Third-party components | Inspect shipped libraries, plug-ins, notices, versions, source materials, and runtime paths against §10. Fail the distribution check on an unreviewed dependency or missing license obligation. |

### Spotify safeguards and conditional workflows

Always test local independence and the decision to disable unavailable integrations. For the remaining checks, use invented fixtures only for permitted workflows. If an action is excluded or unresolved, verify that the production UI and adapter cannot invoke it, record the reason, and leave the live test unrun. Do not create a prohibited feature to satisfy a test.

| Check | Pass condition |
| --- | --- |
| Disabled integration | A standard local install with no Spotify credentials starts offline. No Spotify call or login prompt occurs. The local player works even if the optional component is absent. |
| Review and presentation | An unresolved review blocks activation. In a permitted layout, browsing sets respect the 20-item limit and link to Spotify. Playback never hides required artwork, metadata, attribution, or links. |
| Authorization | With a synthetic transport, reject an invalid callback state, handle canceled authorization, expired tokens, and an unavailable credential store. Verify that startup needs no user login. |
| Spotify favorites | Save an album and follow its artist. Refresh from Spotify. Both appear in their respective lists. Song likes and the local database remain unchanged. |
| Spotify playlist editing | Mix two albums and a single track in a private draft. Reorder a group, omit a bonus track, and check the saved order. Simulate an interrupted save and verify retry does not duplicate earlier additions. |
| Spotify playlist cleanup | Select several same-named lists by owner. Cancel once and verify zero writes. Confirm once, simulate an uncertain response, and reconcile before offering Undo only for verified removals. Never clear list contents. |
| Request limits | In a transport-only test, split 41 synthetic removal URIs into 40 and 1. Simulate failure on batch two. Report the remaining item accurately. This test grants no permission to display 41 selections in the UI. |
| Search accuracy | A playlist with the artist’s name in its title never receives a verified membership label from a keyword result. Unreadable lists never count as checked. No background requests follow a search. |
| Access and errors | On a denied scope, read-only list, stale version, disconnection, or rate limit, show a specific recovery action. Do not overwrite a concurrent edit, loop requests, or lose a local queue. |
| Spotify visuals | Switching into Spotify closes both visual modes. Verify that the renderer receives no Spotify data, microphone audio, or loopback input. |
| Source separation | Try switching during a local crossfade and while Spotify is unreachable. The app never starts a second source automatically. A failed connection leaves the local library usable. |
| Privacy and disconnect | Inspect the database, backups, logs, and portable profile for Spotify data. Disconnect and verify immediate credential and temporary data removal, cessation of requests, and intact local data. |

## 10. Implementation and delivery

### Engineering choices

| Component | Implement this way |
| --- | --- |
| Desktop UI | C++20, CMake, and Qt 6 Widgets. Use model/view tables, trees, delegates, splitters, standard shortcuts, and HiDPI icons. Load visible rows and artwork on demand. Keep the window responsive at 100,000 tracks. |
| Artwork and visuals | Read embedded art from approved files. Use an original bundled placeholder when absent. Do not search for adjacent images. Give each visual scene its own composition and motion. Use hardware acceleration where supported and a reduced-cost fallback. |
| Library | SQLite with FTS5, indexed metadata filters, schema migrations, transactions, stable IDs, and distinct playlist occurrence IDs. Use parameterized queries and a bounded rule parser. Keep database writes serialized and use SQLite’s backup facilities for consistent copies. |
| Local input | Open authorized files read-only. Pass controlled input to the decoder. Prohibit nested file opens, URL protocols, manifests, and remote references. Bound probe time, tag sizes, artwork dimensions, decoded buffers, and cancellation latency. |
| Decode and render | Use the shared FFmpeg libraries libavformat, libavcodec, libavutil, and libswresample. Use miniaudio for playback device output only, libebur128 for measurement, and a deterministic PCM sink for tests. Do not require the user to run a separate media player or install a codec pack. |
| Testing | Use CTest, Qt Test, and suitable test utilities. Exercise production code paths, database migrations, playback, and the packaged application. Generate fixtures separately from the application under test. |
| Isolation | Separate the desktop interface, library, audio engine, playlist rules, and optional external integration. The local player must have no dependency on Spotify accounts, availability, playback libraries, or services. |

Use pinned, supported dependency versions and record where they came from. Prefer maintained libraries over writing new decoders. Add a reproducible dependency setup path and checksums for downloaded archives. Keep development downloads distinct from runtime behavior. No application startup downloads or checking for installed music services.

### Milestones for a single goal

1. **Make a playable build.** Inspect the environment, set up the project, and build a native window. Exercise a real path from explicit selection to playback, seeking, volume, and queue advance for MP3, Ogg Vorbis, and Ogg Opus. Produce a first package early so missing libraries surface promptly.
2. **Finish library and organization.** Implement safe import, search, browsing, metadata, collections, all playlist operations, smart rules, history, and recovery. Exercise the large-library and missing-drive cases.
3. **Finish audio and presentation.** Complete §4, every queue mode, shortcuts, mini-player, visualizers, and preferences. Inspect the populated and empty UI at normal and large text sizes. Fix clipping, obscured controls, and unusable narrow layouts. Capture screenshots using fictional metadata.
4. **Complete the Spotify review and permitted work.** Apply §6. Verify no integration dependency has leaked into the local build. Document any reduced scope precisely.
5. **Rebuild, package, and verify.** Run fresh release builds, automated suites, and native packaged smoke tests. Exercise offline behavior, recovery, and license checks. Resolve failures, rerun affected checks, and inspect the final change set for omissions.

Keep a small `PROGRESS.md` with completed milestones, actual commands, remaining work, and the next failing or unverified check. Update it at milestones and before a necessary stop. On resumption, validate the repository state and continue. Do not treat elapsed time, successful compilation, or completion of just the first milestone as success.

### Licensing and packaging

- Use the full unmodified Apache License 2.0 text in `LICENSE`. Mark original sources `SPDX-License-Identifier: Apache-2.0` where appropriate. Do not invent an organization, copyright owner, or contributor agreement.
- Inventory direct, transitive, and bundled components, including Qt platform plug-ins, fonts, graphics, fixtures, and codecs. Supply appropriate license texts, required notices, and `THIRD_PARTY_NOTICES.md`. The application’s Apache license does not relicense dependencies.
- Default to dynamically linked LGPL-eligible Qt modules and an audited shared FFmpeg build without GPL or nonfree components. Verify actual build flags and linked libraries. Do not silently repackage the host’s FFmpeg or Qt installation. Retain corresponding sources, patches, build options, notices, and replacement or relinking instructions as required. Check that installed library loading and signing choices permit the required replacement rights.
- Separate personal builds from public binary redistribution. Flag any unresolved codec, patent, or third-party distribution issues and omit affected binaries from redistribution until resolved. Preserve working local development and test paths. Do not publish anything or claim legal clearance.
- Produce a native macOS `.app` archive and a Linux installable package or relocatable application bundle under `dist/`. Bundle or declare runtime dependencies precisely. Verify a clean launch with the network off. Use local development signing only if required to run on the test host. Store submission, public signing, notarization, and deployment are outside this goal.
- Provide one documented command per operation for dependency setup, build, test, package, and packaged smoke test, plus one command to run the complete local verification sequence. State the minimum OS and compiler versions actually tested. Add native macOS and Linux CI jobs to the repository. Running hosted jobs, publishing artifacts externally, or using paid services requires separate authorization.

### Definition of done

The deliverable is a working, installable local player with all required features reachable through the desktop UI, a reproducible source build, the permitted Spotify work, and evidence of what passed. Include the following in the repository.

| Deliverable | Required evidence |
| --- | --- |
| `README.md` and offline help | Setup, launch, shortcuts, first import, privacy controls, supported formats, profile location, backup, restoration, and troubleshooting |
| `docs/verification.md` | Map each requirement and §9 check to its test or manual procedure, platform, result, and evidence. Include the format matrix, filtering benchmark, audio measurements, screenshots, packaging commands, and output paths. |
| `docs/spotify-review.md` | Actual scope, sources and dates, permission analysis, synthetic test results, unresolved items, and live checks reserved for the owner |
| Source and artifacts | Application, tests, local build scripts, CI definitions, license materials, and successfully built packages with checksums |
| Final summary | Exact launch command and artifact location for each tested system, key decisions, remaining limitations, and the next command for any blocked check |

**Report honestly.** Use separate results for passed, failed, blocked, unrun, and excluded by scope. A test using a simulated transport or audio device verifies only that path. Tests that skip unavailable codecs, hide errors, or assert that a button exists cannot establish playback. Do not weaken the specification, remove failing tests, substitute placeholder controls, or display fake success.

**When a platform is missing.** Finish every runnable check on the available host. Prepare the other native build, CI job, package recipe, and precise verification command. Record the missing OS or hardware as unverified. Claim full cross-platform verification only after both required platforms pass. An unavailable runner is a reason to report partial verification after all other work is complete.

## Engineering references

- [Codex goals](https://developers.openai.com/cookbook/examples/codex/using_goals_in_codex), [Qt platforms](https://doc.qt.io/qt-6/supported-platforms.html), [Qt table views](https://doc.qt.io/qt-6/qtableview.html), and [SQLite FTS5](https://sqlite.org/fts5.html)
- [Ogg container](https://xiph.org/ogg/), [FFmpeg supported formats](https://www.ffmpeg.org/general.html), [miniaudio device API](https://miniaud.io/docs/manual/index.html), and [libebur128](https://github.com/jiixyj/libebur128)
- [Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0), [Qt open-source obligations](https://www.qt.io/development/open-source-lgpl-obligations), and [FFmpeg license and distribution guidance](https://www.ffmpeg.org/legal.html)

## Spotify references

Reference review dated December 22, 2026. The [December developer announcement](https://developer.spotify.com/blog/2026-12-08-updates-to-spotify-for-developers) gives January 7, 2027 as the effective date of the updates for existing developers. Design to the published updates now. Official terms and policy govern. Community discussions provide context only.

- [Developer Terms, especially sections II, IV, and V](https://developer.spotify.com/personal/documentation/terms) and [Developer Policy, sections I through IV](https://developer.spotify.com/personal/documentation/policy)
- [Design and branding guidelines](https://developer.spotify.com/personal/documentation/design) and [developer discussion of separate views](https://community.spotify.com/forum/en/discussion/5238042/question-about-developer-policy)
- [Spotify developer discussion of visualizers and live audio analysis](https://community.spotify.com/forum/en/discussion/7565437/policy-clarification-self-generated-visuals-for-a-personal-now-playing-display-web-api-and-soloist)
- [Personal access](https://developer.spotify.com/personal/documentation/web-api/concepts/access-tiers), [desktop authorization](https://developer.spotify.com/personal/documentation/web-api/concepts/authorization-code-pkce-flow), [redirect URIs](https://developer.spotify.com/personal/documentation/web-api/concepts/redirect_uri), [playlist access](https://developer.spotify.com/personal/documentation/web-api/concepts/playlists), and [playback control](https://developer.spotify.com/personal/documentation/web-api/tutorials/control-playback)
- [Saving albums, songs, artists, and playlists](https://developer.spotify.com/personal/documentation/web-api/reference/save-library-items), [Your Library](https://support.spotify.com/uk/article/your-library/), and [removing library items](https://developer.spotify.com/personal/documentation/web-api/reference/remove-library-items)
- [Artist releases](https://developer.spotify.com/personal/documentation/web-api/reference/get-an-artists-albums), [album tracks](https://developer.spotify.com/personal/documentation/web-api/reference/get-an-albums-tracks), [playlist creation](https://developer.spotify.com/personal/documentation/web-api/reference/create-playlist), [adding tracks](https://developer.spotify.com/personal/documentation/web-api/reference/add-items-to-playlist), and [reordering tracks](https://developer.spotify.com/personal/documentation/web-api/reference/reorder-or-replace-playlists-items)
- [Playlist listing fields](https://developer.spotify.com/personal/documentation/web-api/reference/get-a-list-of-current-users-playlists) and [December 2026 access changes](https://developer.spotify.com/personal/documentation/web-api/references/changes/december-2026)
- [Spotify Soloist setup, supported platforms, and build lifetime](https://developer.spotify.com/personal/documentation/soloist)
- [Catalog search and field filters](https://developer.spotify.com/personal/documentation/web-api/reference/search), [reading playlist items](https://developer.spotify.com/personal/documentation/web-api/reference/get-playlists-items), and [Spotify’s playlist recovery tools](https://support.spotify.com/us/article/save-recover-playlists/)
- [Read the queue](https://developer.spotify.com/personal/documentation/web-api/reference/get-queue), [add to the queue](https://developer.spotify.com/personal/documentation/web-api/reference/add-to-queue), and [Personal quotas and rate limits](https://developer.spotify.com/personal/documentation/web-api/concepts/rate-limits-personal)
- [Development guidance for coding assistants](https://developer.spotify.com/personal/documentation/web-api/tutorials/building-with-ai)
