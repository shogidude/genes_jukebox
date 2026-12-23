# Verification record — 2026-12-22

## New visualizer extension

Plan: `visualizers-design.md`. Liquid Light Show, Midnight Neon Drive and Orbital
Bloom join the three existing scenes. No new dependency or runtime request.

| Behavior | Production verification |
| --- | --- |
| All six scenes ignore audio in Ambient | Core `ambientIndependent`, including deliberately different energy/band inputs |
| New compositions, band/accent response, palettes, journeys, intensity and reduced motion | Core `visualSceneRendering`; original rendered PNGs and `visual-rendering.json` |
| Bounded render size and frame cost | Production renderer benchmark at 1280×720; runtime quality reduction after consecutive slow frames |
| PCM response, independent silence mode, EOF shutdown | UI `visualizerControlsAndPlayback` renders the real local decoder/callback while scenes run |
| Saved favorites, legacy IDs, separate last configurations and read-only | Same UI test exercises save/load/reopen and read-only controls |
| Fullscreen, F/H/Escape with control focus, narrow/enlarged text | Native Cocoa and Linux/Xvfb UI workflow; screenshots and bounds/font assertions |
| Prior features and package integrity | All five suites, native desktop subset and relocated packaged smoke test |

Evidence is under Git-ignored `docs/evidence/visualizers/`; `PROGRESS.md` records
final results, fixes and limitations. Use the normal build/test/package commands
and `GENE_PACKAGE_EVIDENCE_DIR=docs/evidence/visualizers/<platform>-package .tools/bin/python scripts/packaged_smoke.py`.
The package includes this design/help and repeats the production visual tests.
Rendering uses bounded procedural QPainter geometry with Qt/Metal composition on
supported Macs and raster fallback on Linux. Physical secondary-monitor removal
remains unverified when no second monitor is available; screen-list changes use
live Qt screen objects. Existing physical Linux audio, CD and Spotify limitations
are unchanged. No source audio, artwork, metadata or clock enters Ambient.

## Now Playing and browsing extension

The approved replacement behavior is in `now-playing-design.md`. Now Playing is
an independently saved consuming queue; normal playlists play without filling it.
The earlier album-playback paragraph below describes historical behavior and is
superseded by this extension's explicit Play/Add All/Add Selected rules.

| Behavior | Production checks |
| --- | --- |
| Duplicate occurrences, interrupted head and resume positions, consume once, grouped edits and Undo | Core `consumingQueuePersistence`; UI `consumingQueueAndInterruption`; real decoder/callback `queuedResumeOffsets` |
| Independent normal playlists, quiet queue additions, source switching, paused startup priority | UI `independentSourcesAndPlaylistReveal`, `playFromDisplayedTrack` |
| Exact playing occurrence selected and visible on navigation, including repeated and sorted rows; hidden-current filter clearing; no selection stealing during advance; switching/closing immediately after a decoder boundary | UI `independentSourcesAndPlaylistReveal` |
| Unified album chooser, matching album/song filters, partial album/full album, remembered browsing, Return to source | UI `unifiedFiltersMemoryAndLayouts`, `sidebarNavigation`, `albumGrouping` |
| Unavailable first/last/all files, history-pause consumption, older sessions | UI `unavailableQueueAndLegacySession`, `historyResumePauseAndTimer`, `oneTimePrivacy` |
| 100,000-entry Add All includes offscreen rows despite a single selection; save/reopen/edit/undo/clear | UI `bulkQueuePersistence`; report `bulk-queue.json` |
| Large saved values, atomic rollback, bounded reads, backup/restore and obsolete chunk cleanup | Core `largeSessionValues`; UI `backgroundCoverRestoreCancellation` restores the saved queue paused and clears old Undo |
| Normal/narrow/enlarged desktop controls, drag and keyboard route, no clipped ancestors | Native `consumingQueueAndInterruption`, `unifiedFiltersMemoryAndLayouts`; inspected fictional screenshots |
| Prior sorting, local playback, covers, CD ripping and private-file safety | All five existing suites, including `alphabeticalSorting`, format matrix and scan integrity checks |

Verification commands are `./scripts/build.sh`, `./scripts/test.sh`,
`.tools/bin/python scripts/package.py`, and
`GENE_PACKAGE_EVIDENCE_DIR=docs/evidence/now-playing/<platform>-package .tools/bin/python scripts/packaged_smoke.py`.
The packaged script repeats all suites and includes the new workflows in its native
desktop pass. Raw logs, failed intermediate checks, fictional screenshots, bulk
queue timings, 100,000-track search measurements, package reports and final
integrity checks are retained under Git-ignored `docs/evidence/now-playing/`.
`PROGRESS.md` records the completed run and any remaining limits.

Large settings/sessions are stored atomically in bounded chunks when they exceed
8 MiB; the existing 16 MiB SQLite value limit remains unchanged. No additional
runtime dependency or automatic network request is introduced. The layout grows
to its required height at enlarged text sizes; action buttons wrap horizontally.
If a normal playlist is edited during playback, the playback snapshot continues;
its prior revision's occurrence identifiers are not silently matched to new rows.

Observed fixes include restoration of selection after search, avoiding redundant
facet queries during global search, accepting queue drops, scoping conflicting
playlist shortcuts, Cocoa button margins, and propagating enlarged layout minima.
A boundary regression verifies source switching and closing before the UI timer catches up, preventing duplicate or stale resume entries. Stable library-row keys are cached so repeated large searches avoid rebuilding identifiers. A backup test used macOS's symlinked temporary path initially; the corrected test
uses its canonical directory, retaining the safe-file restrictions. Existing
Spotify, physical optical-drive/Linux-output and public distribution limits apply.

This record separates production-code tests, actual native output, emulated Linux execution, and hardware checks that remain unavailable. All fixtures are original generated signals with fictional metadata. The owner separately authorized a read-only compatibility sample from their music folder; it is not part of the fixture set or package.

## Alphabetical ordering

The core and UI `alphabeticalSorting` regressions exercise the leading-article
rule across text columns in both directions, smart-playlist rules, browser groups,
facets, playlist/collection names, cover lookup lists and tied artist credits.
They cover standalone A/The, case, Unicode whitespace, punctuation, repeated
occurrences, numeric ordering, unchanged names/search matching and distinct album
identities. The packaged smoke test also runs the UI regression on native Cocoa
and Linux/Xvfb. Evidence is under `docs/evidence/alphabetical-sorting/`.

## Audio-CD ripping

The owner requested an optional CD ripper despite having no optical drive.
The File menu opens a modeless window with drive/track selection, local editable
metadata, MP3/Vorbis quality, destination, progress, cancel and eject. Native drive
access and encoding use a bundled child process. New partial files are private and
identified; completed tracks are published without replacing files, and unfinished
files are cleaned after cancellation or worker failure. Existing recordings and
the library are unchanged unless the user separately imports completed outputs.

`gene-cd-tests` tests production MP3/Vorbis encoding and decoding, timing/stereo,
Unicode tags, filename/TOC bounds, collisions/substitutions, retries/errors,
changed discs, the no-drive/menu/folder-picker workflows, concurrent playback,
cancel/retry, crash, timeout and app close. Native desktop subsets and the full
suite are included in relocated package verification. Licensing checks require
the shared encoder builds and notices. Full procedures, support boundaries and
the explicit **unverified physical read/eject/unplug checks** are documented in
`cd-ripping.md`. Evidence is retained under `docs/evidence/cd-ripping/`.

## Mac disk image and application icon

`./scripts/build-package.sh` rebuilds, tests, packages and verifies using existing
workspace dependencies. `package.py` produces a compressed read-only Mac DMG in
addition to the existing app archive, plus a source archive and SHA256 checksums.
The DMG contains the finalized app, an Applications shortcut, installation/update
instructions and its custom volume icon. Original icon assets and the generation
prompt are recorded in `resources/README.md`; icon generation is not a build step.
The CMake project version drives app, bundle and archive versions.

On macOS, `packaged_smoke.py` verifies the image checksum, shortcut, bundle version,
app and volume icons, custom-icon flag, strict code signature and byte/permission
equality with the tar archive. It copies the app to an isolated Applications folder
and ejects the volume before launching. The existing full packaged decoder,
core/audio/UI/artwork, native desktop, CoreAudio, source-manifest and denied-network
checks then run against that installed copy. The owner's installed app and library
are never opened by verification. Set `GENE_PACKAGE_EVIDENCE_DIR` to retain each
run separately; the DMG result and hash are included in `report.json`. These are
local ad-hoc signatures; Apple notarization and public distribution remain outside
this personal delivery.

## Clickable artwork and background cover downloads

The lower-left artwork is an accessible button whose menu targets the pictured library album. Explicit automatic lookup uses a separate persistent queue, deduplicates repeated requests, fills missing artwork only, auto-applies conservative clear matches, and keeps uncertain candidates for review. Cover review/replacement windows are nonmodal. Closing background review leaves its requests running; pausing or closing the main player cancels pending transport, and startup only restores saved status. Existing bulk/replacement queues remain independent. The status includes the provider error when a service failure pauses lookup. MusicBrainz availability and the existing retry policy are unchanged.

`clickableBackgroundCover` clicks the actual menu, renders production PCM while browsing and downloading, operates pause/play behind modeless review, closes review during a pending request, checks automatic apply to the original album after selection changes, preserves embedded artwork, reviews ambiguous results, undoes changes, opens replacement without blocking, checks a narrow layout and verifies saved status reopens without requests. It also checks read-only and one-time download exclusions, unchanged fixture audio, and absence of file paths in requests. `automaticQueuePersistence` covers deduplication, late callbacks after destruction, interrupted-job recovery, 503 pause/details, explicit retry and undo. `backgroundCoverRestoreCancellation` restores a real backup through the file picker and confirmation while a request is pending, then delivers the old callback and verifies the restored queue is unchanged. The confirmation automation matches its text because macOS and Linux expose different window titles. Native and extracted-package evidence is retained under Git-ignored `docs/evidence/click-cover/`; tests use generated music and injected responses, with no owner media or live provider requests. Existing hardware and provider limitations remain.

## Large-library startup backup fix

A schema-1 library larger than SQLite's single-allocation ceiling reproduced “Cannot serialize backup” during the cover-art migration. Backup creation now uses SQLite's online backup API with a small disk page cache and a private temporary database on the destination filesystem. The finished standalone snapshot is synced and published without replacing existing files. Backup inspection and restoration stream into a private temporary file instead of deserializing the whole database; the old 512 MB restore ceiling is removed. Per-record limits, read-only source access, source-change detection, standalone-header checks, schema validation and rollback copies remain enforced. Failed constructor initialization closes its database connection.

`diskBackupsAndMigration` covers schema-1 upgrade, pre-migration and manual snapshots, restoring an older schema, artwork byte counts, repeated playlist entries, ratings/settings, private permissions, existing-file and symlink rejection, malformed/WAL-format rejection and temporary-file cleanup. It uses 24 MiB of generated data normally; `GENE_BACKUP_TEST_MIB=2056` exercises the same path above 2 GiB. The original implementation reproduced the reported error with that fixture; the repaired implementation passed with bounded memory. Source, extracted-package and owner-profile-copy results are retained under Git-ignored `docs/evidence/large-backup/`. Owner data stays local and is excluded from packages and screenshots. Earlier provider and hardware limitations remain unchanged.

## Artists in the combined album list

The combined Albums view now displays Album, Artists and Tracks columns. Artists are unique normalized track credits, ranked by track count with alphabetical ties. Missing Artist tags fall back to Album Artist, then Unknown artist. Removed tracks do not contribute. Artist lists respect the same album/edition grouping as the displayed rows, including inconsistent release identifiers. Full lists are available as tooltips, and the pane can be widened. Split-by-artist and other group browsers keep their two-column layouts.

The existing production `albumGrouping` check verifies ranking, ties, normalization, fallback/unknown credits, removal and refresh, edition boundaries, saved selection and playback through compilation EOF. Targeted native and extracted-package checks also cover sidebar navigation, displayed-list playback, keyboard workflows and session/privacy behavior. Normal and 850×650 layouts are inspected. Evidence and repeatable package/integrity checks are retained under Git-ignored `docs/evidence/album-artists/`. This is a presentation change; no owner music or remote services are accessed. The previous cover-art verification and provider-availability limitations remain the baseline.

## Requested cover artwork lookup

The owner authorized optional MusicBrainz and Cover Art Archive searches, bulk missing-cover lookup, and remote/local replacement. This supersedes the original ban on artwork network requests only for explicit cover actions. Startup, playback, library browsing, imports, saved artwork and Spotify behavior retain their offline boundaries. No owner music was read for this change.

`gene-cover-tests` exercises schema-1 migration and older-backup restoration, embedded/override separation, persistent cached artwork, backup inclusion, deduplication, undo, album/folder/edition/compilation boundaries, incomplete metadata, conservative preselection, partially covered albums, alternate editions, malformed responses, missing front covers, image and URL bounds, rate spacing, Retry-After, outage-triggered queue pause, cancellation with late callbacks, retry, saved checkmarks and offline resume. Native Cocoa and X11/Xvfb workflow checks prepare scopes, preview candidates, apply, pick a local image through the Qt file dialog, undo, restore embedded art, and reopen the separate queues. Normal, 850×650 and enlarged-text screenshots are inspected. Widget file dialogs are selected during automation; the OS-native chooser remains supplied by Qt in normal use.

Final source checks: 10 artwork, 11 core, 16 UI and 40 audio passes on both macOS and emulated Ubuntu. The full UI suites cover album grouping, navigation, playback continuation, scanning, keyboard actions and 100,000-row filtering. The explicit `gene-cover-check --public-example` utility fetches the CAA documentation's public release metadata, performs the production search and candidate download, and reports the decoded image and TLS backend. It never opens a user library. Real public requests are separate from the deterministic suite and offline audit.

Both packages include Qt Network and the native verified-TLS plugin (Secure Transport on macOS, system OpenSSL 3 on Ubuntu). The dependency audit retains the added Public Suffix List MPL-2.0 and libpsl BSD notices and corresponding source. FFmpeg remains network-disabled. Qt TUIO discovery is disabled. No remote artwork or credentials are packaged. The Linux runtime additionally requires `libssl3t64` and `ca-certificates`.

Evidence is retained under Git-ignored `docs/evidence/cover-art/`. `packaged-darwin-arm64/` and `packaged-linux-x86_64/` there contain the extracted-bundle offline checks; `public-packaged-*/` contains the explicit online result and plugin-loading log. These checks include the full bundled suites, native cover dialog, fresh launch/reopen, source-manifest comparison and denied-internet audit. `verify-public-package.py` and `verify-integrity.py` in that directory repeat the public probe and archive/stage/source reconciliation. `integrity.json` and `dist/SHA256SUMS` identify the delivered files. Tests and packages are local; no hosted CI or publication was performed.

Resolved development failures are preserved: temporary fixture paths initially crossed macOS's `/var` symlink, the first dialog exceeded the narrow height, and early image-picker automation selected a file before Qt finished loading its folder. Canonical fixture paths, a responsive preview/layout and waiting for the picker model fixed these; the final assertions remain. The production undo callback was also corrected to use the library's existing transaction. Final review tightened interrupted-download handling: a 200 status header cannot turn an incomplete transfer into a successful cover. Physical Linux audio and the existing hardware limitations below remain unverified.

```sh
QT_QPA_PLATFORM=cocoa GENE_EVIDENCE_DIR="$PWD/docs/evidence/cover-art" build/gene-cover-tests
GENE_PACKAGE_EVIDENCE_DIR="$PWD/docs/evidence/cover-art/packaged-darwin-arm64" .tools/bin/python scripts/packaged_smoke.py
# An explicit internet request, using only the documented public fixture:
build/gene-cover-check --public-example
```

## Recursive-scan default update

The owner subsequently requested recursive scanning. **Include subfolders** now starts checked for every explicitly selected folder, superseding §1’s original default. Folder confirmation and result approval still apply; the listener can uncheck recursion per folder. Links and nested mounts remain excluded. The existing `scanReviewAndIntegrity` UI check now imports a generated track two folders deep, verifies the nonrecursive option excludes it, and checks source bytes and directory entries remain unchanged. Update-specific packaged results are in `docs/evidence/recursive-scan/`; the earlier full-release evidence is retained as the baseline.

## Scan review selection filter update

The review dialog now offers **All**, **Selected**, and **Not selected** views with visible/selected counts. These views filter the existing results without changing checkbox choices or rereading files. Checkbox changes update only the affected row. **Add Selected** includes checked entries hidden by the current view. The production UI check exercises both filter directions, selection preservation, unselected existing/error rows, and importing checked rows while hidden. Update-specific packaged results and the review screenshot are retained locally under `docs/evidence/scan-filter/`, which is ignored by Git along with other raw evidence.

## Playback from a displayed song

Starting a single selected song now queues the displayed list and begins at that row, continuing through its following rows in order when shuffle is off. Multiple selected rows still form a selection-only queue, and no selection plays the whole view. The `playFromDisplayedTrack` UI regression first reproduced the one-track queue failure. It exercises Albums with an active album filter and title sort, a repeated playlist occurrence, multiple selections, no selection, and an explicitly chosen first track with shuffle enabled. Each case renders production PCM through song boundaries to final EOF and checks current-song labels, queue occurrences, and listening history. Update-specific build and relocated-package evidence is retained locally under the Git-ignored `docs/evidence/album-playback/`.

## Sidebar navigation update

Music, Artists, and Albums previously shared the same presentation; sidebar switches also retained stale filters. Music now resets to all tracks. Dedicated group browsers select artists, distinct releases, collections, and indexed folders, while a heading identifies the active view. Group selections narrow the column browser too. Sidebar changes reset searches and filters, refresh preserves the active selection, and Last local session restores the chosen group or folder. Queue/history/management commands preserve the underlying library view.

The `sidebarNavigation` production UI check uses fictional indexed paths and metadata. Mouse and keyboard actions verify every sidebar destination, same-title album separation, disc/track ordering, unknown artists and an artist literally named All, folder descendants, collection ordering, repeated playlists, smart playlists, view-specific subsets, search scope, stale-filter clearing, modal destinations, and paused startup restoration. Normal and 850×650 screenshots are inspected. The existing playback, keyboard, scan, soak, and 100,000-row filtering checks cover regressions. Evidence and relocated-package verification for this update are retained locally under Git-ignored `docs/evidence/sidebar-navigation/`.

## Album grouping default update

The owner requested that Albums not split by artist by default. Albums now groups by normalized title and edition, while an initially unchecked **Split by artist** option restores artist-specific release rows. The choice is stored per profile. Browsing preserves release identities and metadata, and saved artist-specific selections map into the combined album when the option is off. Default compilation playback follows disc/track order across artists. Missing album titles retain their existing release grouping.

The `albumGrouping` production UI check exercises the default and optional grouping, editions, counts, legacy selection restoration, refresh, preference persistence, and unchanged metadata/release IDs. A generated compilation spanning two artists and two discs plays through production PCM to final EOF in displayed order. The existing sidebar test explicitly enables the optional split when testing individual releases. Update-specific packaged checks and screenshots are retained locally under Git-ignored `docs/evidence/album-grouping/`.

## Environments and commands

| Environment | Build / execution | Result and limit |
| --- | --- | --- |
| Apple M2 Pro, 12 CPU cores, 16 GiB; macOS 26.6.2 arm64 | Release; Apple Clang 21.0.0; macOS SDK 27.0; CMake 3.31.6; Ninja 1.11.1 | Native Cocoa UI, Metal composition, CoreAudio output, production PCM tests. Deployment target 13.0 is a build setting; older macOS and Intel Macs were not tested. |
| Ubuntu 24.04.5 LTS x86-64; GCC 13.3.0; LinuxKit 6.10.14 | Release; Docker amd64 execution on the ARM Mac, X11 through Xvfb | Linux binaries and desktop software can be verified here. CPU execution is emulated. Physical x86-64 Linux hardware, sound devices, compositor, and monitor hotplug are unavailable. |
| Windows | No suitable environment | Optional platform unrun; not a completion gate. |

The minimum **actually tested** OS/compiler pairs are the two rows above. Qt 6.12.1, FFmpeg 9.1, miniaudio 0.11.26, libebur128 1.2.6, and SQLite 3.55.0 are pinned in `third_party/dependencies.lock.json`. No host Qt or FFmpeg libraries are repackaged. See `THIRD_PARTY_NOTICES.md` and `docs/relinking.md`.

Run from the repository root:

```sh
./scripts/setup.sh
./scripts/build.sh
./scripts/test.sh
.tools/bin/python scripts/package.py
.tools/bin/python scripts/packaged_smoke.py
./scripts/verify.sh
```

On Ubuntu install the declared build and desktop libraries first with `sudo ./scripts/linux-prerequisites.sh`. `verify.sh` is the complete setup/build/test/package/relocation sequence. The native CI jobs are defined in `.github/workflows/native.yml`, manually triggered only, and were not run on hosted services. No artifact was published.

## Evidence index

- `docs/evidence/ctest.txt`: final host CTest summary. Core, audio, and desktop suites use production classes.
- `docs/evidence/native-ui.txt`: native Cocoa tests of empty/populated/large text windows, scan approval, playlist keyboard editing, and About during playback.
- `docs/evidence/native-audio.json`: actual CoreAudio callback, 17 required codec/container fixtures, pause/resume/seek/EOF, underruns.
- `docs/evidence/audio-measurements.json`: per-fixture frames, rates, channels, signal levels, plus exact gapless, crossfade, gain, EQ, and reconstructed peak measurements.
- `docs/evidence/filter-benchmark.json`: all 30 input-to-repaint trials on 100,000 indexed rows.
- `docs/evidence/long-soak.txt` and `long-soak.json`: 120-second mixed-format stress run; `soak.json` is the shorter routine test and may differ.
- `docs/evidence/packaged-darwin-arm64/` and `packaged-linux-x86_64/`: reports, per-format decoded timing markers and seeks, bundled helper results, desktop screenshots, runtime audit, and denied-network API trace from relocated packages.
- `docs/evidence/linux/`: Linux build, CTest, desktop and environment records. Linux results refer to emulation unless explicitly stated otherwise.
- `docs/evidence/owner-authorized-compatibility.json`: 12 real MP3 samples decoded read-only; source bytes and directory entries unchanged. No filenames, artists, titles, artwork, PCM, hashes, or recordings retained. This used the earlier packaged decoder; no later decoder change invalidates that check.
- `docs/evidence/spotify-build-gate.txt`: configuration refuses the unresolved Spotify component.

The final package reports are the authoritative record of the installed binaries. Each records the executable and archive SHA-256 after unpacking the delivered archive. Bundled `source-build.json` records source hashes, and `dependency-audit.json`, `runtime-inventory.json`, Qt SBOM/attributions, full notices, and corresponding source archives record dependencies. `dist/SHA256SUMS` covers delivered archives.

## Required format matrix

Each row uses independent test-only encoding of a known three-second signal, containing 440/550/660 Hz markers at known positions. Packaged tests check finite non-silent PCM, original timing markers, duration, seeks at 0.05/1.5/2.8 seconds, and EOF. The audio suite separately checks metadata and channel/rate conversion. Native macOS output covers the 17 baseline required files; the remaining variants use the production PCM sink. Linux hardware output remains blocked.

| Format / container | Fixture variants | macOS / Linux software evidence |
| --- | --- | --- |
| MPEG audio / MP3 | CBR, VBR, mono 44.1 kHz, stereo, ID3 Unicode | `mp3-cbr.mp3`, `mp3-vbr.mp3`, `mono-mp3.mp3` |
| Ogg / Vorbis | Stereo, mono; content detection independent of suffix | `vorbis.ogg`, `mono-vorbis.ogg` |
| Ogg / Opus | Stereo, mono, pre-skip/end trim | `opus.opus`, `mono-opus.opus` |
| Native FLAC / Ogg FLAC | 16-bit and 24-bit 96 kHz, art / absent art | `native.flac`, `ogg-flac.oga`, `hires.flac`, `art.flac` |
| WAV | Integer, floating point, mono, 24-bit/96 kHz, surround downmix | `integer.wav`, `float.wav`, `mono.wav`, `source-96k.wav`, `surround.wav` |
| AIFF / uncompressed AIFC | PCM | `pcm.aiff`, `pcm.aifc` |
| AAC / M4A and ADTS | AAC-LC and generated HE-AAC | `aac.m4a`, `adts.aac`, `he-aac.m4a` |
| ALAC / M4A | Standard and high resolution | `alac.m4a`, `hires-alac.m4a` |
| WebM audio | Opus and Vorbis | `webm-opus.webm`, `webm-vorbis.webm` |
| Matroska audio | FLAC and Opus | `matroska-flac.mka`, `matroska-opus.mka` |
| Misleading extension | Opus presented with `.mp3` suffix | `misleading.mp3` |
| Extended tested | WavPack, WMA, TTA, PCM CAF, MPEG Layer II | `wavpack.wv`, `wma.wma`, `tta.tta`, `pcm.caf`, `layer2.mp2` |

`report.json` in each packaged evidence directory records individual results, not a broad claim about every profile. Monkey’s Audio, Musepack, Ogg Speex, and DSF/DFF are enabled safe demuxer families where FFmpeg supports them, but have no licensed/generated coverage here and remain **untested**. DRM, streaming URLs, manifests, remote references, and proprietary streaming caches are **unsupported**.

MP3 CBR/VBR, Vorbis, Opus, AAC M4A, and HE-AAC retain the original 144,000 frames at 48 kHz where delay/padding metadata permits. ADTS lacks precise end-trimming metadata and yields 145,408 frames; the player does not guess away intentional trailing audio. The continuous four-second split lossless recording retains all 192,000 frames and matches the original samples through the production audio engine. Intentional silence is retained and invalid/silent loudness measurement is rejected safely.

## Recorded measurements

Final host Release filtering: **13.56 ms median, 49.00 ms p95**, 30 trials on 100,000 tracks. Packaged Mac verification independently recorded 13.52 ms median / 49.15 ms p95. The JSON files retain the full query mix and each visible-row count. These routine measurements use Qt's offscreen platform and include key input, model update and repaint while queue controls run. The packaged desktop check repeats the same benchmark with Cocoa/Metal and X11/Xvfb; see each `desktop-filter-benchmark.json`. They exclude initial database seeding. The Linux Release run under emulation measured **15.67 ms median / 70.70 ms p95**, also below the unchanged 100 ms criterion.

The 120-second stress run rendered **30,775,296 frames in 15,027 iterations with zero underruns**. Maximum resident memory rose from 57,163,776 to 70,041,600 bytes (12.9 MB growth, including allocations and caches). This is a bounded stress observation, not proof of unlimited-duration memory stability. The final relocated Mac native-output check also recorded zero underruns across all 17 baseline cases. `desktop-ui.txt` records the actual Apple M2 Pro Metal device and CAMetalLayer, rather than assuming acceleration from an environment flag.

## Requirement and §9 check map

“Pass” below means the named automated procedure passed in the final software suites on macOS and Linux emulation. Physical hardware exceptions are stated separately. `core`, `audio`, and `ui` refer to `tests/test_core.cpp`, `test_audio.cpp`, and `test_ui.cpp`, respectively. Packaged helper logs exercise those same production paths from the relocated installation.

| §9 local check | Procedure and evidence | Status / limits |
| --- | --- | --- |
| No surprise imports | core `safeImportAndNoDiscovery`: new neighboring file, playback of known path, query, smart list, reopened profile | Pass; no watcher/discovery code exists. |
| Directory boundaries | Same test: unselected sibling symlink skipped; uncommitted scan leaves DB empty; substituted file link rejected | Pass; scanner also checks mount/device and depth boundaries. |
| File integrity | ui `scanReviewAndIntegrity`: read-only tree, actual confirmation/Add Selected, rating/favorite/playlist/undo/visualizer/removal/backup; contents and entries compared | Pass; owner sample independently unchanged. |
| Library independence | All suites without Spotify; packaged internet API deny/interposition | Pass for socket/connect/name-resolution instrumentation; not described as a kernel packet capture. |
| About | ui `aboutAndPlaylistKeyboard`: required plain-text project names, support/open-source text, advancing playback | Pass; packaged deny trace covers dialog. |
| Fast filtering | ui `filterBenchmark`: 100,000 rows, 30 trials, six ordinary queries, input event through viewport repaint, queue controls active | Pass on recorded host; exact platform measurements in JSON. Indexed fictional paths do not exist; typing needs no source reads. |
| Missing drive | core `safeImportAndNoDiscovery`: rename simulated disconnected file, explicit relink retains rating and repeated locked-list positions | Pass; physical removable-drive test unrun. |
| One-time playback | ui `oneTimePrivacy`, core `shuffleSessionsAndPrivacy`: reopen and inspect DB/session/history | Pass; transient files omitted from persisted queues. |
| Album collections | core `backupsCollectionsAndImports`: release in two collections, remove from one, disc order and numbered gaps | Pass. |
| Duplicate review | core `duplicateVariantsAndDateBoundary`: identical bytes vs changed remaster, dismiss suggestions retains all rows | Pass; suggestions never auto-merge files or metadata. |
| Keyboard and layout | ui `windowAndKeyboard`, `aboutAndPlaylistKeyboard`; native/packaged screenshots at 13/20 pt and 850×650; saved geometry clamped to available screens | Pass software; physical monitor removal and screen-reader audit remain unrun. |
| Playlist safety | core transactions, versions, set operations, shuffle; ui keyboard move/undo and filtered selection creation | Pass; temporary sorting never rewrites saved order. |
| Local playlist cleanup | core `smartRulesVersionsAndFinder`: regular+smart bulk deletion/undo, dependency rejection | Pass; queue is independent. |
| Playlist finder | Same test: distinct artist criteria, recording IDs, exclusion, repeated positions | Pass; At least N implements All/Any thresholds. |
| Set operations | core `setOperations` exact specification vectors | Pass. |
| Smart playlists | core `smartRulesVersionsAndFinder`, `duplicateVariantsAndDateBoundary`: strict 90-day boundary, never-played, history change, locked refresh, circular rejection | Pass; UI refresh after history and minute/date tick; queue snapshot retained. |
| Edit protection | core lock/delete rejection and version copy; production dialogs preview/confirm restore | Pass core; restore-as-revision uses same validated history transaction. |
| Playlist import | core `backupsCollectionsAndImports`: known reference accepted; unknown local path and URL reported without resolving either | Pass. |
| Shuffle and resume | core `shuffleSessionsAndPrivacy`: seeded six modes, occurrence IDs, serialize/restore remaining pass, album/artist constraints and Random repeats | Pass. |
| Queue and timer | ui `historyResumePauseAndTimer`, core shuffle/session; audio A–B loop and production transition tests | Pass; saved session resumes paused; end-of-track timer beats repeat. End-of-album/list uses same indexed stop boundary. |
| Sound | audio `exactPcmAndGapless`, `normalizationAndEq`, production transitions | Pass; exact PCM and gain measurements retained. |
| Output and effects | audio EQ/bypass/ceiling, production crossfade and simulated output loss; native CoreAudio checks | Pass software and host output; physical unplug/replug **blocked**. Endpoint is pinned; no automatic speaker fallback. |
| Local scenes | core `ambientIndependent`: all three scenes, fixed seed/time, responsive difference; UI full-screen soak | Pass software; native Metal composition tested with raster fallback. No capture input. |
| Private history | core `libraryTransactions`, ui `historyResumePauseAndTimer`: seek not listening, same visit once, paused history leaves counts/position/session unchanged | Pass. |
| Recovery | core `backupsCollectionsAndImports`: backup into fresh profile restores lists/order/rating/history/settings | Pass; restore is validated SQLite snapshot, no media scan. |
| Restore failure | Corrupt backup rejected with rows intact; missing portable profile remains missing | Pass; rollback copy retained for valid restore. |
| Priority audio | audio matrix plus `gene-native-check` and packaged format tests | Pass software both environments and native Mac output. |
| Format matrix | Packaged `report.json`: every required baseline and additional listed variant | See individual records; physical Linux output blocked. |
| Gapless evidence | audio exact engine capture and codec frame counts | Pass; ADTS limitation stated above. |
| Output accuracy | audio rate/channel conversion, seek discard, high-res and multichannel fixtures | Pass for stereo float PCM; native device may apply its own conversion. |
| Gain and EQ | Calibrated levels, shared album gain, 1 kHz band response, true-peak reconstruction, exact 0.5 s transition, silence | Pass, measured values in audio JSON. |
| Hostile or corrupt media | audio `rateChannelsAndCorruption`, core substituted-link test | Pass: malformed tags, oversized art, truncation, disguised manifest, external-reference MOV, link rejected; package API deny trace. |
| Long session | ui `mixedSessionSoak` for 120 seconds: skips, seeks, filters, list revisions, full-screen Ambient | Pass measured run; no claim of multi-day soak or physical Linux playback. |
| Library recovery | core `interruptedTransactionsAndExports`: child process exits inside import and schema transaction; reopen; second instance lock | Pass; no partial rows/schema committed. |
| Packaged launch | `packaged_smoke.py`: extract archive outside checkout, fresh HOME/TMP/profile, clear loader paths, startup/reopen, helpers, all format decodes, desktop test | Pass only when platform report exists and matches delivered executable. |
| Third-party components | `license_audit.py`: explicit binaries/license allowlists; Qt SBOM and notice superset, FFmpeg flags; package runtime resolution | Personal dependency check passed; public distribution withheld pending codec/patent/distribution review. |

Feature groups beyond the acceptance rows remain reachable through the actual menus/dialogs: §1 safe scan/review, corrections, editions, collections, duplicate review and Locate File; §2 database-backed browser/table/search, details, theme/density/columns, shortcuts and mini-player; §3 draft album groups, manage/finder/set/version/lock/bulk operations, smart editor, queue, six shuffle modes, bookmarks and timers; §4 device/effects/normalization/history; §5 three scenes, presets, monitor/full-screen and reduced motion; §7 portable/read-only profiles, backups/restore; §8 offline Help/About. The UI test exercises representative end-to-end workflows; it is not a claim that every possible menu interaction has an independent automated test.

## Spotify §9 checks

| Check | Result |
| --- | --- |
| Disabled integration | **Pass.** Standard build has no Spotify adapter, service login, Spotify network client, or credentials. Optional cover lookup uses an independent, explicitly requested HTTPS client. Local packaged suites run independently. |
| Review and presentation | **Pass activation gate; provider layout excluded.** CMake rejects enablement; `SourceBoundary` denies unresolved activation. |
| Authorization | **Unrun / permission prerequisite.** No OAuth or transport implementation is created. |
| Spotify favorites | **Unrun / permission prerequisite.** |
| Spotify playlist editing | **Unrun / permission prerequisite.** |
| Spotify playlist cleanup | **Unrun / permission prerequisite.** |
| Request limits | **Unrun / permission prerequisite.** No provider transport-only batching developed. |
| Search accuracy | **Excluded / unresolved.** No keyword result can imply membership because no Spotify search exists. Reverse-membership discovery remains excluded. |
| Access and errors | **Unrun / permission prerequisite.** No provider requests; local behavior remains independently tested. |
| Spotify visuals | **Excluded in product; neutral guard passed.** External enum denies both visual modes, without provider data or capture. |
| Source separation | **Pass neutral guard.** Uncertain stop or permission denies handoff. No live adapter or mixed queue exists. |
| Privacy and disconnect | **Excluded provider storage.** No credentials, responses, catalogs or provider drafts are created, so no live disconnect path is claimed. |

See `spotify-review.md` for the exact permission analysis and owner-supplied sources that were not fetched. No real Spotify data entered tools, logs, tests, or the profile.

## Delivery and remaining hardware checks

Personal artifacts:

```sh
open 'dist/personal-darwin-arm64/Gene’s Jukebox.app'
# Linux, after unpacking its archive on Ubuntu 24.04 x86-64:
./personal-linux-x86_64/genes-jukebox
```

Archives are `dist/GenesJukebox-0.1.0-darwin-arm64-personal.tar.gz`, `dist/GenesJukebox-0.1.0-linux-x86_64-personal.tar.gz`, and `dist/GenesJukebox-0.1.0-source.tar.gz`. Exact dependencies and replacement materials accompany them under `dist/corresponding-sources/`. macOS signatures are local ad-hoc only. Nothing is notarized or published.

To finish native physical Linux verification on the stated machine, copy the source and retained archives, then run:

```sh
sudo ./scripts/linux-prerequisites.sh
./scripts/verify.sh
QT_QPA_PLATFORM=xcb build/gene-ui-tests windowAndKeyboard scanReviewAndIntegrity aboutAndPlaylistKeyboard
GENE_FIXTURE_DIR="$PWD/tests/fixtures" build/gene-native-check > docs/evidence/native-linux-audio.json
GENE_SOAK_SECONDS=120 QT_QPA_PLATFORM=xcb build/gene-ui-tests mixedSessionSoak
```

For the unplug check on either platform: launch the package with an isolated profile; explicitly import generated fixtures; choose headphones/USB output in Preferences; play; unplug it. Verify that position stops and speakers remain silent, then reconnect, choose that device, and press Play. Repeat after changing the OS default output. No automation changes the user's system output or volume. For monitor removal, place the main/mini/visualizer windows on a secondary display, quit, disconnect that display, relaunch paused, and verify all windows remain reachable. These physical checks are **blocked/unrun**, not simulated successes.

Before public redistribution, independently complete the codec/patent and distribution review. Before any Spotify work, establish §6's coding-tool and product permission prerequisites. Neither is bypassed by these personal packages.

## Engineering changes and resolved failures

The source build uses the SDK's C++ headers with Command Line Tools and disables Qt's full-Xcode version check. Qt's macOS widget compositor requests Metal; Linux uses the reduced-cost raster path with X11. Local samples feed a bounded 4,096-sample visualization ring and a worker; Ambient ignores it. Output peak protection uses a conservative oversampled FIR envelope and 12-frame lookahead, after the EQ/transition; it may reduce gain more than a less conservative limiter. Incomplete release analysis is visibly reported as track-gain fallback. Analysis completing mid-visit does not change that visit's gain.

Observed failures were fixed and affected checks repeated: near-start compressed seeking, EQ bypass, search facet work, a later per-release-analysis latency regression, visit persistence, manual queue priority, backup validation races, a visualizer shutdown use-after-free, seek/EOF underrun accounting, end-of-track termination, sidebar Return handling, and automatic output routing. Historical failure logs are retained separately from the final reports. Linux initially reused stale C++ objects after a timestamp-preserving source copy; cleaning all Ninja outputs fixed the ABI mismatch. Final Linux verification uses a clean build. A later relocated desktop check caught a missing XCB platform plugin: Qt had silently disabled X11 support when extension headers were absent. The prerequisite list now includes those headers, Qt configuration requires XCB, and packaging fails on any missing required plugin. The repaired bundle must pass X11/Xvfb checks with the container network detached. An archive filter also initially omitted the updated fixture generator; final sync includes it. No failing assertion or required codec was removed to obtain a pass.
