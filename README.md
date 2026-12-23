# Gene’s Jukebox

An offline desktop music player for macOS and Linux. Original code is licensed under Apache-2.0. The full implementation and acceptance contract is `Genes_Jukebox_Design.md`; current verification status is in `PROGRESS.md` and `docs/verification.md`.

The player starts with an empty local library. Choose **Scan Selected Folders…**, select exact directories, review the results, and **Add Selected**. Scans include subfolders by default; uncheck **Include subfolders** for a folder-only scan. It never discovers music on launch. **Open for Playback…** plays a file once without keeping it in the library or history. Music files are never edited, renamed, moved, or deleted.

Double-click a song or select it and press Return to play from that row through the rest of the displayed list, using the current filters and sort. Selecting several songs plays only that selection. Shuffle, repeat, and Stop After This Track still follow their chosen settings.

**File → Rip Audio CD…** copies selected CD tracks to new MP3 or Ogg Vorbis files while music keeps playing. Choose a drive, edit track names, select quality and an output folder, then rip. Cancel keeps completed files and removes unfinished output; existing files are never overwritten. No drive is needed to run the app. Physical CD reading/eject/unplug checks remain unverified because no optical drive is available. See [CD ripping](docs/cd-ripping.md) for use, supported discs and verification.

**Music** returns to the complete track list. **Artists** and **Albums** open browsing lists beside the tracks; choose an artist or album to narrow the list. Albums group by title by default, keeping compilation tracks together and editions separate. The combined list’s **Artists** column lists artists by track count, most common first, with alphabetical ties. Hover for the full comma-separated list. Turn on **Split by artist** in Albums for artist-specific release rows; your choice is remembered. **Album Collections** and **Folders** browse saved collections and indexed paths. Switching sidebar views clears the previous search and filters. Favorites, Never Played, Unfinished, and Not in Playlists show their respective subsets.

Personal packages are in `dist/`. On this Apple Silicon Mac, open `GenesJukebox-0.1.0-darwin-arm64-personal.dmg`, drag **Gene’s Jukebox** onto **Applications**, eject the disk image, and launch the app from Applications. To update, quit the running app and replace it with the new copy. Your library, playlists, covers and settings live outside the app and remain in place. The app and mounted disk image use the original colorful jukebox icon in `resources/`.

You can also launch the staged Mac app with `open 'dist/personal-darwin-arm64/Gene’s Jukebox.app'`. Unpack the Linux archive on Ubuntu 24.04 x86-64 and run `./personal-linux-x86_64/genes-jukebox`. Checksums for archives and disk images are in `dist/SHA256SUMS`. These remain locally signed personal builds, without Apple notarization or public redistribution clearance. Linux was exercised under x86-64 emulation; physical Linux audio remains unverified.

Build commands, from the checkout:

```sh
./scripts/setup.sh                                  # pinned workspace dependencies
./scripts/build.sh                                  # native Release build
./scripts/test.sh                                   # fixtures and automated tests
.tools/bin/python scripts/package.py                # Mac DMG + archive, or Linux archive
.tools/bin/python scripts/packaged_smoke.py          # verify installed package offline
./scripts/build-package.sh                          # rebuild, test, package, verify
./scripts/verify.sh                                 # complete local sequence
```

For later versions, run `./scripts/build-package.sh`; dependencies only need setup once. The version in `CMakeLists.txt` controls the app version, bundle metadata and package filenames. Change that version when making a numbered release, then rebuild. The Mac verification mounts the DMG read-only, checks its Applications shortcut, icon, signature and contents against the archive, copies the app into a temporary Applications folder, ejects the image, and runs the packaged player and tests with an isolated profile. It does not install over your current app. `verify.sh` also performs dependency setup before this sequence. No package is uploaded or published.

On Ubuntu, first run `sudo ./scripts/linux-prerequisites.sh`. The tested compilers are Apple Clang 21 on macOS 26.6.2 arm64 and GCC 13.3 on Ubuntu 24.04.5 x86-64. The macOS deployment target is 13.0, but older systems and Intel Macs have not been exercised.

On macOS, the build executable is:

```sh
./build/genes-jukebox.app/Contents/MacOS/genes-jukebox
```

Use a separate writable application directory for a portable profile:

```sh
./build/genes-jukebox.app/Contents/MacOS/genes-jukebox --profile /absolute/app-profile --create-profile
```

Omit `--create-profile` on later launches. A missing explicit profile is not recreated. `--read-only` allows browsing an existing read-only profile. Store profiles outside the music tree. Backups include private paths and listening history; music recordings require their own backup.

Keyboard defaults: Ctrl/Cmd+O opens once, Ctrl/Cmd+F searches, Ctrl/Cmd+N creates a playlist from the selection, Ctrl/Cmd+I opens details, Ctrl/Cmd+Z undoes, Space plays/pauses, Return plays the selection, and Alt+Up/Down reorders a playlist occurrence. Preferences provides shortcut remapping, output selection, text and row size, themes, and optional scheduled backups. Full instructions are bundled under Help and in [offline help](docs/help.md).

**Library → Find Missing Covers…** prepares a throttled search for selected albums, the current view, or the entire library. Start it explicitly, review the checked candidates, then **Apply Selected**. Existing covers are preserved. **Change Album Cover…** on a selected song offers other remote releases, a local image picker, undo, and restoration of embedded art. Searches use MusicBrainz and Cover Art Archive without an API key; see [cover lookup](docs/cover-art.md).

Left-click the album image in the lower-left corner and choose **Download Cover Automatically** to search for a missing cover while browsing and playing music. Clear matches are saved automatically; **Cover results…** opens uncertain matches for review. **Choose / Replace Cover…** offers remote and local alternatives. Cover windows leave the player usable, and automatic downloads continue when their review window closes.

Startup and playback remain offline. Cover searches send album and artist metadata only when you request them; cached covers work offline. No listening history, file paths, or audio are transmitted. The standalone build contains no Spotify adapter; unresolved permission prerequisites and excluded features are documented in [the Spotify review](docs/spotify-review.md). No Spotify account is needed. No service signup, publication, public signing, or notarization is performed.

Dependencies are built from retained source archives and pinned checksums. The test fixture encoder is separate from the shipped decoder. See [third-party notices](THIRD_PARTY_NOTICES.md) and [replacement instructions](docs/relinking.md). Artifacts are personal builds pending a complete distribution review; no legal clearance is claimed.

If a track is missing, choose **Locate File…**. If playback reports a changed/disconnected output, choose a device explicitly and then press Play. If an explicit profile is missing, mount or locate it; do not create a replacement over the intended profile. A corrupt backup is rejected before restoration, and a rollback copy is kept for a valid restore.
