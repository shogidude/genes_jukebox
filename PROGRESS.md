# Gene’s Jukebox — delivered

Implementation, runnable testing, fixes, and personal packaging are complete. Both delivered archives were extracted outside the checkout and verified. The original Apache LICENSE and supplied design were preserved. The owner subsequently authorized committing and pushing the current source to the configured repository. Binary release publication and hosted CI execution are outside this delivery.

## Completed owner goal: three new visualizers

The plan is `docs/visualizers-design.md`. Implemented **Liquid Light Show** (flowing
color pools and droplets), **Midnight Neon Drive** (perspective road, terrain,
horizon and stars), and **Orbital Bloom** (depth-sorted particles, glasslike ribbons,
filaments and halos). Aurora, Kaleidoscope, Fireflies and existing favorite IDs
remain available. Each scene supports palettes, Calm/Balanced/Dramatic or custom
intensity, speed, color journeys and reduced motion. Reactive input is smoothed;
speed changes preserve animation phase. Ambient uses only its own clock/seed.

Controls wrap in a readable footer and follow enlarged text. F/double-click toggles
fullscreen, H or the corner button toggles controls, and Escape returns to the
window before closing it. Display selection follows live Qt screen objects.
Favorites preserve every control, old favorites load, last settings are separate
for the two modes, and read-only profiles do not save changes. Reactive windows
close when local playback stops; Ambient continues in silence. All rendering is
original procedural geometry using the existing Qt composition/raster paths.
No new dependency, texture download, network request or capture source is added.

All source checks pass after fixes: 16 core, 25 UI, 41 audio, 11 covers and 17
CD-ripping cases. Mac's initially failing keyboard fixture was corrected and its
full UI suite repeated successfully; Linux's full source run passes all five
suites. Both final relocated packages repeat and pass all five suites with zero
failures or skips. Native Cocoa and Linux/Xvfb desktop passes include 11 cases.
Tests exercise actual decoder/PCM concurrently with each scene, natural EOF,
Ambient during pause/seek, palette/energy/band/accent/time variation, reduced
motion, presets/reopen/read-only, keyboard focus and narrow/enlarged controls.

Final 1280×720 render p95, in Liquid/Drive/Bloom order: Mac 22.424 / 6.070 / 19.500 ms;
emulated Linux 38.057 / 7.700 / 31.327 ms. The window lowers render resolution after
sustained slow frames. Packaged Linux native reactive samples used width 960 with
23.880 / 8.503 / 23.253 ms render costs. Frame size, particle/path counts and input
buffers are bounded. The existing 100k-track desktop search benchmark remains
below 100 ms p95: Mac 62.555 ms and Linux 66.571 ms.

Final original frames, alternate palettes and native normal/narrow/enlarged layouts
were inspected. The immediate fullscreen snapshots captured a pending footer
layout; repeating the packaged UI workflow with `-keydelay 150` verified settled
full-canvas output on Mac and within Xvfb's client window. These additional passed
checks and screenshots are under `mac-desktop-settled/` and `linux-desktop-settled/`.
Xvfb has no desktop window manager, so physical Linux fullscreen placement/display
switching is not claimed. Physical secondary-monitor removal remains unverified.

The actual Mac DMG was verified, copied to an isolated Applications folder, ejected,
launched and reopened. Native CoreAudio passed 17 baseline variants with zero
underruns; both bundles passed 30 decoder variants/seeks, offline checks with zero
internet attempts and dependency/license audits. Final archives match stages and
successful reports; source manifests/archive match the checkout. `dist/SHA256SUMS`
is refreshed. Both packages include the new guide and updated offline help.

Fixed a compile-time screen-name shadow, tight combo/checkbox sizing and Cocoa
stylesheet font propagation. Native/offscreen shortcut fixtures now reactivate
and verify focus after saving a favorite. A copied integrity checker initially
referenced the previous goal's reports; corrected paths passed without changing
artifacts. Earlier failure logs and final passing evidence are retained under
Git-ignored `docs/evidence/visualizers/`, with `delivery-summary.json`, rendering/UI
measurements, `visual-review.json` and repeatable `verify-integrity.py`.

Commands: `./scripts/build.sh`, `./scripts/test.sh`, `.tools/bin/python scripts/package.py`,
and `GENE_PACKAGE_EVIDENCE_DIR=docs/evidence/visualizers/<platform>-package .tools/bin/python scripts/packaged_smoke.py`.
Mac's affected source UI rerun used `.tools/bin/ctest --test-dir build -R '^ui$' --output-on-failure`.
Use View → Music Responsive Visualizer during playback, or View → Ambient Visualizer.
Launch Mac: `open 'dist/personal-darwin-arm64/Gene’s Jukebox.app'`, or install
`dist/GenesJukebox-0.1.0-darwin-arm64-personal.dmg`. Linux launch:
`./dist/personal-linux-x86_64/genes-jukebox` (Ubuntu 24.04 x86-64, X11/XWayland).

No new implementation blocker remains. Existing physical Linux audio/CD checks,
Spotify prerequisites, ad-hoc signing and public-distribution limits remain.
No owner music/profile or live provider was accessed. Prior uncommitted work is
preserved. This update is local: no commit, push or publication.

## Completed owner goal: Now Playing and browsing

The approved plan and behavior are in `docs/now-playing-design.md`. Implemented
independent consuming Now Playing and normal-playlist sources, duplicate occurrence
identities, interrupted-track resume positions, Add All/Selected, grouped drag and
keyboard edits, remove/clear/Undo, and saved-queue startup priority. Completed
entries are consumed without becoming undoable. Source labels, return-to-source,
per-view browsing memory, unified album filters and exact-current-occurrence
selection/scroll are integrated. Entering the playing playlist reveals its song;
ordinary playback advancement does not steal selection or scroll. Large sessions
use atomic bounded chunks without weakening SQLite's per-value limit.

All five source and final packaged suites pass on Mac and emulated Linux: 15 core,
24 UI, 41 audio, 11 covers and 17 CD-ripping checks, with no failures or skips in
the final runs. After the last test-fixture correction, the affected full UI suite
was repeated on both source builds. Native packaged Cocoa and Linux/Xvfb workflows
pass all 10 cases, including queue edits, exact repeated-occurrence reveal and
normal/narrow/enlarged layouts. The final fictional screenshots were inspected;
controls wrap, tables remain usable, and long row/sidebar text elides or scrolls.
A 100,000-entry queue was added, saved, reopened paused, edited, undone and cleared.
Packaged desktop search p95: Mac 63.879 ms; Linux 70.679 ms (target below 100 ms).

The actual rebuilt Mac DMG was verified, installed into an isolated Applications
folder, ejected, launched and reopened. CoreAudio passed 17 codec/container variants
with zero underruns. Both relocated packages passed 30 decoder variants and seeking,
all existing cover/CD checks, dependency/license audits and denied-internet checks
with zero attempts. Archives match staged files and successful verification reports;
source manifests and the source archive match the checkout. `dist/SHA256SUMS` is
refreshed. The new behavior guide is included in both bundles.

Verification fixed global-search work, selection restoration, queue drop acceptance,
shortcut conflicts, Cocoa margins and ancestor clipping at large text sizes. A
regression reproduced and fixed source switching/closing between a decoder boundary
and the UI timer update, avoiding duplicate or stale resume entries. Cached row
identifiers restored the unchanged search performance criterion. Timestamp-preserving
Linux copies caused stale objects; clean rebuilds and explicit timestamp refresh
resolved them. Backup fixtures use canonical temporary paths. The X11 keyboard test
now activates its window and confirms focus before sending shortcuts. Failed logs,
initial package attempts and final passing evidence are retained separately.

Commands: `./scripts/build.sh`, `./scripts/test.sh`, `.tools/bin/python scripts/package.py`,
and `GENE_PACKAGE_EVIDENCE_DIR=docs/evidence/now-playing/<platform>-package .tools/bin/python scripts/packaged_smoke.py`.
Final source logs: `mac-source/tests-final-fixes.log` and
`linux-source/tests-final-fixes.log`, followed by `ui-focus-final.log` in each folder.
Final package reports, screenshots, benchmark/bulk-queue measurements, visual review,
integrity checks and delivery summaries are under Git-ignored
`docs/evidence/now-playing/`. Repeat artifact checks with
`.tools/bin/python docs/evidence/now-playing/verify-integrity.py`.

Launch on this Mac: `open 'dist/personal-darwin-arm64/Gene’s Jukebox.app'`.
Install using `dist/GenesJukebox-0.1.0-darwin-arm64-personal.dmg`.
Linux launch: `./dist/personal-linux-x86_64/genes-jukebox` on Ubuntu 24.04 x86-64
with an X11/XWayland desktop; its relocatable archive is also under `dist/`.
No new implementation blocker remains. Physical Linux audio and optical-drive
reads/eject/unplug remain unverified; Linux ran under emulation/Xvfb. Existing
Spotify prerequisites and personal ad-hoc signing/public-distribution limits remain.
No owner music/profile or live provider was accessed. Prior alphabetical sorting
is preserved. This update is local: no commit, push or publication.

## Completed owner request: alphabetical sorting

Added a shared sorting key that ignores one leading A/The when another word
follows, case-insensitively. Standalone articles retain their place. Track columns,
smart playlists, album/artist browsers and facets, named playlists/collections,
sessions/presets and cover lookup lists use it. Search normalization and identity
grouping retain the original text; track numbers and intentional playlist order
are preserved. No rescan or schema migration is needed.

Both source and final packaged runs pass all five suites: 13 core, 19 UI, 40 audio,
11 cover and 17 CD-ripping checks, with no failures or skipped cases. The new core
and UI regressions cover both directions, Unicode whitespace, standalone articles,
other prefixes, repeated playlist occurrences, numeric order, original names and
search matching, and distinct Apple/The Apple album groups. Native Cocoa and
Linux/Xvfb packaged UI runs include the new sorting workflow; their screenshots
were inspected. One test setup initially expected last-session restoration while
startup was still Music; it now explicitly selects Last local session.

The rebuilt Mac DMG was installed into an isolated Applications folder, ejected,
launched and reopened. Both relocated packages passed offline/dependency audits
and existing playback checks. Archives, stages, source manifests, source archive,
DMG verification report and refreshed checksums agree. Commands were
`./scripts/build.sh`, `./scripts/test.sh`, `.tools/bin/python scripts/package.py`
and `GENE_PACKAGE_EVIDENCE_DIR=... .tools/bin/python scripts/packaged_smoke.py` on
both platforms. Evidence, failure/success logs, screenshots, repeatable integrity
checks and delivery summaries are under Git-ignored
`docs/evidence/alphabetical-sorting/`. No owner music/profile or live service was
accessed. No new blockers; existing physical hardware/Spotify/distribution limits
remain. This update is local and uncommitted.

## Completed owner goal: audio-CD ripping

Implemented File → Rip Audio CD with a modeless window, native Mac/Linux optical
drive discovery and read-only CD audio access, per-track selection/editable tags,
MP3/Ogg Vorbis quality presets, explicit destination, progress, cancel and eject.
A bundled worker isolates device I/O and encoding. New private temporary files
are checked by identity, completed streams use exclusive publication, and the
parent cleans its remaining partials after worker exit. Closing or quitting
cancels asynchronously; playback controls remain usable. No automatic import or
online metadata lookup is added. Standard stereo single-session audio CDs are
supported; the explicit disc-format limits are in `docs/cd-ripping.md`.

Pinned shared LAME 3.100, libogg 1.3.6 and libvorbis 1.3.7 are built from retained
archives. Their notices, setup options and Mac export-list/compiler overrides are
included in packaging; FFmpeg's decoder-only/network-disabled configuration is
unchanged. Initial encoder builds exposed obsolete upstream Mac compiler/export
flags; the reproducible setup recipe now handles them without patching source
archives. The audit accepts both the existing and expanded build-options records.

All five source and final packaged suites pass on both platforms: 17 CD-ripping,
12 core, 40 audio, 18 UI and 11 cover checks, with zero failures or skipped cases.
Native CD window checks pass on Cocoa and Linux/Xvfb (8 source / 6 packaged checks
each). Normal, narrow and enlarged layouts were inspected with fictional metadata.
Production encoding is decoded independently by the player to verify stereo PCM,
duration, seeking and Unicode tags; process tests cover concurrent playback,
cancel/retry, timeout, crash, quit and partial cleanup. Actual packaged native
drive enumeration succeeds on both platforms and returns no drives.

The Mac DMG was mounted, checked, copied into an isolated Applications folder,
ejected, then launched and reopened. Both relocated packages pass 30 decoder
variants, dependency/license audits and denied-internet checks with zero attempts.
Mac CoreAudio passes 17 baseline variants with zero underruns. Linux runs under
emulation/Xvfb; no physical Linux output is claimed. A Linux source-manifest
mismatch during final script edits was caught, repackaged and verified again.
Archives match installed stages (237 Mac / 269 Linux files); source manifests,
source archive, DMG report and `dist/SHA256SUMS` agree.

Commands run: `./scripts/build.sh`, `./scripts/test.sh`,
`.tools/bin/python scripts/package.py`, and
`GENE_PACKAGE_EVIDENCE_DIR=docs/evidence/cd-ripping/<platform>-package .tools/bin/python scripts/packaged_smoke.py`.
`./scripts/build-package.sh` repeats build/test/package/verification. Evidence,
screenshots, failure logs, delivery summaries and repeatable integrity checks are
under Git-ignored `docs/evidence/cd-ripping/`.

Physical reads, disc errors, eject and USB unplug remain unverified because no
optical drive is available. After connecting one, follow `docs/cd-ripping.md` with
an isolated profile and a known audio CD. No implementation blocker remains for
this optional feature. No owner music or profile was accessed, and no live metadata
provider was contacted. Existing Spotify prerequisites and personal-distribution
limits are unchanged. This update is local, uncommitted and unpublished.

## Subsequent owner request: Mac installer and colorful app icon

Created a compressed Mac DMG with Gene’s Jukebox.app, an Applications shortcut,
installation/update instructions and a custom volume icon. The original colorful
jukebox artwork is saved as `resources/app-icon.png` and a full-resolution ICNS;
`resources/README.md` records the built-in image-generation prompt and provenance.
The app uses it in Finder/Dock and as its Qt window icon. `build-icons.py` rebuilds
the ICNS locally. Normal builds reuse the checked-in assets without generation
tools or network requests.

`./scripts/build-package.sh` now rebuilds, tests, packages and verifies with existing
dependencies; `verify.sh` adds dependency setup. The CMake version controls the app,
bundle and archive versions, and packaging rejects a stale build configuration.
An isolated 9.8.7 version fixture exercised filenames and stale-build rejection.
`package.py` creates the Mac DMG plus the existing archives and includes all in
SHA256SUMS. The app can be replaced in Applications without replacing its separate
library/profile. No owner installation, profile or music was opened or changed.

Both full source and packaged suites passed: 12 core, 40 audio, 18 UI and 11 cover
checks per platform. Mac verification mounted the actual DMG read-only, checked
its shortcut, version, icon and strict signature, compared its app against the
archive, copied it into an isolated Applications folder, ejected the image, then
launched and reopened that installed copy. Packaged decoding/seeking covered 30
variants; actual Mac CoreAudio playback covered 17 with zero underruns. Native
Cocoa and Linux/Xvfb desktop checks passed. Both packaged runs denied internet APIs
and observed zero attempts. Final archives/stages/source manifests, source archive,
DMG verification report and checksums agree.

Resolved installer checks included using the native macOS xattr utility and setting
the custom-icon flag on the writable volume before compression. The Linux manifest
guard detected a package made while that helper was changing; final sources were
synced, repackaged and verified again. Evidence and the repeatable integrity check
are under Git-ignored `docs/evidence/macos-installer/`; the delivery summary is also
updated. No new blockers. Local ad-hoc signing remains in use; Apple notarization,
public redistribution clearance, Spotify prerequisites and the earlier physical
Linux/older-Mac hardware limitations remain outside this completed installer work.
This update has not been committed, pushed or published.

## Subsequent owner request: clickable cover and background download

Implemented left-click actions on the lower-left album image: Download Cover Automatically, Choose / Replace Cover, background review and pause. The menu targets the pictured library album. Automatic lookup has its own persistent queue, deduplicates repeated clicks, preserves existing artwork, auto-applies conservative clear matches and leaves uncertain downloaded candidates for review. All cover windows are nonmodal, so browsing and playback controls remain available. Closing background review leaves work running; pause or app exit cancels transport and keeps pending work. Reopening remains offline. Restore cancels and destroys cover controllers before replacing database IDs, preventing late requests from changing restored records. Existing bulk/replacement queues and the service throttle remain intact.

Both source builds passed 12 core, 11 artwork and 18 native UI checks. Both refreshed archives were extracted and passed 12 core, 11 artwork and 13 targeted native UI checks, fresh launch/reopen, source manifests and zero-internet audits. Tests render production PCM while clicking the cover menu, queueing multiple albums, browsing, using pause/play behind modeless review, applying and undoing covers, and changing the selected album before a response arrives. Other checks cover queued-work persistence, 503 pause/details, late callbacks, actual backup restoration with a pending request, read-only/one-time exclusions and unchanged generated audio. Normal/narrow Mac and Linux layouts were inspected. Archive/stage/source checksums match. Linux uses emulation/Xvfb; no new physical audio-output test is claimed.

The regression caught cover Undo resetting the selected album; it now refreshes artwork without resetting the table. Restore-confirmation automation was adjusted to match its exact text because macOS exposes a different window title; earlier failure logs are retained. No owner library/music or live provider was accessed. Evidence and repeatable package/integrity scripts are under Git-ignored `docs/evidence/click-cover/`. MusicBrainz/CAA availability and existing retry limits remain external/previous limitations: a 503 can still pause the saved queue. No blocker remains for the requested clickable/background workflow. Changes are local and uncommitted; reopen the updated packaged app to use them.

## Subsequent owner report: cover lookup paused

Read-only inspection of the saved queue identified a MusicBrainz search network failure; the original low-level transport cause was not retained. A subsequent public-fixture check using the packaged Mac app successfully searched and downloaded a cover with verified TLS. The bundled cancellation/backoff, outage pause and offline-resume tests passed (5 including setup/cleanup). The existing queue was preserved and not resumed automatically; Retry Unmatched can continue it. Entries lacking album titles require a title before searching. No production code change was made for this transient failure. Private diagnostics and probe/test results are under Git-ignored `docs/evidence/cover-service-error/`; the probe sent only public fixture metadata.

## Subsequent owner fix: large-library startup backup

Fixed “Cannot serialize backup” during the cover-art schema upgrade. A generated schema-1 library above 2 GiB reproduced the failure; serialization required a database-sized allocation beyond SQLite's limit. Backup creation now uses a private disk-backed SQLite snapshot and publishes the completed file without overwriting existing files. Restore/inspection streams into private temporary storage, removing the 512 MB restore ceiling while retaining record limits, source checks, schema validation and rollback copies. Failed initialization closes its database connection.

The 2056 MiB generated-data regression now passes migration, backup, inspection and restore; the Mac source check used about 40 MB resident memory versus the failing run's 2.8 GB. Both platforms passed 12 core, 10 cover and 4 targeted native UI checks. Both refreshed archives were extracted and passed those checks, the large-library regression, fresh launch/reopen, source-manifest validation and a denied-internet audit. Linux uses emulation/Xvfb. Archive/stage/source checksums match.

The extracted Mac app also upgraded and reopened a private copy of the owner's approximately 2.75 GB schema-1 library. Tracks, artwork, playlists, ratings, history and collections matched the original records; the pre-migration backup was checked independently. The original library was not changed, private copies were removed, and no owner screenshots or internet requests were made. Use the same existing profile when opening the updated app; no rescan is needed. Evidence, reproduction, package and integrity scripts are under Git-ignored `docs/evidence/large-backup/`. Existing hardware/Spotify limitations remain; no blocker remains for the reported startup failure. Changes are local and uncommitted.

## Subsequent owner request: artists in the combined album list

The combined Albums view now has an Artists column with comma-separated credits ranked by track count, most common first, with alphabetical ties. Names are normalized and listed once; missing track Artist falls back to Album Artist, then Unknown artist. Removed tracks are excluded. Album/edition boundaries, optional artist splitting, saved selection and compilation playback are preserved. Full credits are available as tooltips and the pane can be widened.

Targeted native UI checks passed on macOS and emulated Linux/Xvfb (11 each), including ranking, ties, duplicate normalization, missing credits, removal/refresh, navigation, keyboard operation and playback through EOF. Both updated archives were extracted and passed the corresponding UI checks, queue/session/privacy, fresh launch/reopen, source manifests and denied-internet audit. Normal and 850×650 layouts were inspected. Archive/stage/source checksums match. No owner music or remote service was accessed; no new blocker remains. Evidence and repeatable checks are under Git-ignored `docs/evidence/album-artists/`. Previous cover-art work and its existing limitations are preserved. These changes remain local and uncommitted.

## Subsequent owner request: album cover lookup and replacement

Implemented Library/context-menu Find Missing Covers and Change Album Cover. Selected albums, the current view or the entire library can be prepared locally, then searched explicitly with MusicBrainz/CAA. The persistent throttled queue supports pause/cancel/resume, bounded downloads, retries, conservative preselection and review/apply. Exhausted service errors pause remaining jobs. Remote editions and local JPEG/PNG/BMP images have current/candidate previews, dimensions and provenance. Bulk changes preserve existing art; replacements retain embedded originals, support undo and can restore embedded covers. Private SQLite caching, older-profile migration/rollback and backups are covered. Audio files/tags remain untouched.

Both final extracted bundles pass 10 artwork / 11 core / 16 UI / 40 audio checks, native desktop cover/file-picker workflows, 30 codec variants, startup/reopen, source-manifest and dependency/license audits. Mac actual CoreAudio checks also pass; Linux remains emulated/Xvfb. Offline checks observed zero internet API attempts. Normal, narrow and enlarged-text cover dialogs were inspected. Archive contents match installed stages (224 Mac / 249 Linux files), manifests and the source archive match the checkout, and current hashes are in `dist/SHA256SUMS`.

Live public MusicBrainz-to-CAA searches succeeded on both platforms during development and on the final extracted Linux bundle with its OpenSSL TLS plugin. **The latest extracted Mac live probe was blocked by MusicBrainz HTTP 503 after retries**; earlier Mac public probes passed with bundled Secure Transport. The intermittent provider responses are preserved, not treated as successful lookups. No internal software blocker remains; use Retry Unmatched later if the provider is unavailable. Physical Linux audio/device/monitor checks, older Mac targets, Spotify permission prerequisites and public distribution review remain as documented below.

Evidence, failed and successful live probes, screenshots, development notes, integrity results and repeatable verification scripts are under Git-ignored `docs/evidence/cover-art/`. The root delivery summary references these current artifacts and the previous delivery. No owner music was accessed. The Linux container is network-detached again. The feature is implemented and packaged locally; it has not been committed or pushed.

## Subsequent owner request: album titles together by default

Albums now groups by normalized album title and edition by default, keeping compilation tracks together across artists. An initially unchecked Split by artist option beside the heading restores artist-specific release rows and remembers the preference per profile. Combined albums follow disc/track order. Existing selected releases map into the combined album; the previous artist choice survives switching modes. This changes presentation without changing release identities or metadata. Unknown album titles retain their existing release grouping.

The production `albumGrouping` test covers default grouping, the optional split, editions, counts, old-profile selection, refresh, persistence, and inconsistent shared release identifiers. A two-artist, two-disc generated compilation plays through the production callback to final EOF in order. Full suites passed on macOS (11 core / 16 UI) and emulated Linux/Xvfb (11 core / 16 UI). One Mac UI run timed out waiting for its test window to become active; the unchanged full-suite rerun and packaged check passed, and the failed log is retained. Both extracted packages passed targeted grouping/navigation/playback/keyboard checks, queue/session/privacy, startup/reopen, source manifests, and offline API checks. Evidence and screenshots are under Git-ignored `docs/evidence/album-grouping/`. No owner music was accessed. The owner subsequently committed and pushed this album-grouping update.

## Subsequent owner fix: functional sidebar navigation

Music now clears old searches/filters and returns to all tracks. Artists, Albums, Album Collections, and Folders have dedicated group browsers beside the track list, with counts and a heading identifying the active view. Album releases stay separate by release identity and default to disc/track order. Group choices narrow the column browser. Favorites and the other subset views reset stale restrictions; Entire library search reaches outside the current group while Current view remains scoped. Refresh preserves the sidebar/group selection, and Last local session restores the chosen group or folder paused. Up Next, History, and playlist-management commands preserve the underlying library view. Folder browsing reads indexed paths only.

The production `sidebarNavigation` test exercises all sidebar destinations by mouse and keyboard, same-title releases, unknown artists, an artist named All, nested folders, collections, repeated/smart playlists, search scope, filter clearing, modal commands, and startup restoration. Full suites passed on macOS (11 core / 15 UI) and emulated Linux/Xvfb (11 core / 15 UI), including the existing playback continuation and 100,000-row filtering checks. Both updated archives were extracted and passed targeted sidebar/playback/keyboard checks, queue/session/privacy, fresh launch/reopen, source manifests, and offline API checks. Normal and 850×650 layouts were inspected. Local evidence and the repeatable package check are in Git-ignored `docs/evidence/sidebar-navigation/`. No owner music was accessed. The owner subsequently authorized committing and pushing this update.

## Subsequent owner fix: continue from a displayed song

Playing one selected row now snapshots the displayed list and starts at that occurrence, then continues through subsequent rows when shuffle is off. Album filters and temporary sorting are respected; repeated playlist entries start at the selected occurrence. Multiple selections still play only those rows, and no selection plays the full view. Offline Help and README describe the behavior. The new production UI regression reproduced the old one-track queue failure before the fix, then rendered through song boundaries to final EOF in five cases: sorted/filtered Albums, repeated playlist occurrence, multiple selections, no selection, and an explicitly chosen song before shuffle. The Linux keyboard test now waits for the window to become active before sending shortcuts.

Full core (11 passes) and native desktop UI (14 passes) suites passed on both the Mac and emulated Linux/Xvfb environment. Updated archives were extracted outside the checkout and passed packaged playback (9 passes), queue/session/privacy (3 passes), fresh launch/reopen, source-manifest, signature (Mac), and offline API checks. Playback regression coverage uses the production deterministic PCM callback; no new physical audio-device check is claimed. Existing hardware limitations below remain. Evidence, before-fix failures, and the repeatable packaged verification script are retained under Git-ignored `docs/evidence/album-playback/`. No owner music was accessed for this fix. Quit and reopen the packaged app to use the update.

## Subsequent owner request: scan review selection filters

Review Scan Results now offers All, Selected, and Not selected views, live counts, and a total on Add Selected. Filtering preserves choices; checking or unchecking updates the affected row immediately. Add Selected still imports checked rows hidden by the current filter. Updated Mac and Linux archives passed the production desktop scan workflow, including existing/error rows, selection preservation, hidden checked imports, recursive opt-out, cancellation, file integrity, directory boundaries, startup/reopen, and offline API checks. Current archive/source hashes match the checkout. Results, screenshot, and repeatable verification command are under the Git-ignored `docs/evidence/scan-filter/`. No owner music was read for this change.

## Subsequent owner request: recursive scans

Selected folders now include subfolders by default. The owner’s request overrides the original §1 default; per-folder opt-out, explicit confirmation, review, link/mount boundaries and read-only access remain. Updated Mac and Linux archives were rebuilt, extracted, and checked through the production desktop scan workflow. A fixture two folders deep was imported by default, excluded after unchecking recursion, and left unchanged on disk. Cancellation, directory boundaries, fresh launch/reopen, source manifests and package checksums pass. Evidence and a repeatable verification command are under `docs/evidence/recursive-scan/`. Current hashes are in `dist/SHA256SUMS`; the full initial release results below remain baseline evidence. No user music was scanned for this change.

## Final evidence

- **macOS 26.6.2 arm64, Apple M2 Pro, Apple Clang 21:** native Cocoa/Metal UI; packaged core, audio and UI suites; 30 format variants with markers/seeks/EOF; actual CoreAudio playback of 17 baseline formats with **zero underruns**. Native desktop filtering of 100,000 rows: **23.62 ms median / 60.93 ms p95**. `docs/evidence/packaged-darwin-arm64/`.
- **Ubuntu 24.04.5 x86-64, GCC 13.3, under ARM-host Docker emulation:** clean source build, core/audio/UI suites, repaired X11/XCB package, actual X11/Xvfb desktop workflows. Native desktop path filtering: **16.82 ms median / 64.57 ms p95**. Container networking was detached during final archive verification. `docs/evidence/packaged-linux-x86_64/` and `docs/evidence/linux/`.
- **120-second stress run:** 30,775,296 rendered frames, 15,027 iterations, zero underruns; max RSS 57,163,776 → 70,041,600 bytes. Production PCM sink, mixed formats, rapid skips/seeks, filtering, playlist edits, full-screen Ambient. `docs/evidence/long-soak.*`.
- **Read-only owner music sample:** 12 real recordings decoded; contents and directory entries unchanged. No personal paths, titles, artists, artwork, PCM, hashes, or source recordings retained; no library import. `docs/evidence/owner-authorized-compatibility.json`.
- **Offline and file safety:** zero internet API attempts in relocated checks; controlled read-only file access, explicit scan/review, one-time privacy, symlink/hostile-media rejection, backup validation, transaction crash recovery and second-instance protection pass.
- **Delivery integrity:** extracted archives match installed stages (217 Mac / 240 Linux files), source manifests match current checkout, macOS signature verifies, dependency/license audits pass for personal packages. `docs/evidence/delivery-summary.json`; `dist/SHA256SUMS`.
- **Spotify §6:** standalone fallback. Coding-tool/product permission prerequisites remain unresolved; no provider docs/API/accounts or live data accessed, no adapter or fake provider UI. Build activation gate and neutral source boundary tests pass. `docs/spotify-review.md`.

## Delivered files and launch

```sh
open 'dist/personal-darwin-arm64/Gene’s Jukebox.app'
# On Ubuntu 24.04 x86-64 with an X11/XWayland desktop:
./dist/personal-linux-x86_64/genes-jukebox
```

Archives: `dist/GenesJukebox-0.1.0-darwin-arm64-personal.tar.gz`, `dist/GenesJukebox-0.1.0-linux-x86_64-personal.tar.gz`, `dist/GenesJukebox-0.1.0-source.tar.gz`. Retained dependency archives, build options, notices, and replacement materials are under `dist/corresponding-sources/` and inside each bundle. Builds use dynamic LGPL-eligible Qt/FFmpeg, local ad-hoc macOS signing, and no notarization.

`README.md`, offline Help, and `docs/verification.md` provide setup/build/test/package/smoke commands, every §9 check, format coverage, measurements, screenshots, and recovery procedures. `./scripts/verify.sh` runs the complete local verification sequence. Native CI definitions exist but were not executed externally.

## Genuine remaining checks

- Physical x86 Linux hardware/audio, device unplug/replug, and monitor removal are unavailable. Software simulations are not presented as physical verification. Exact procedures are in `docs/verification.md`; on the physical Linux machine run `./scripts/verify.sh`, then `GENE_FIXTURE_DIR="$PWD/tests/fixtures" build/gene-native-check`.
- Older macOS, Intel Macs, uncommon codec profiles without fixtures, and optional Windows remain unverified. macOS deployment target 13.0 is not a tested minimum.
- Spotify needs the owner-established §6 permission record before any later integration review. No credentials are requested.
- Public redistribution remains withheld pending codec/patent and distribution review. These are working personal packages, not legal clearance.

All observed runnable failures were resolved and affected checks repeated, including the final missing-XCB packaging defect. Required plugin absence now fails setup/packaging. No tests or required codecs were skipped to obtain the software passes. Container `gene-linux-final` and local build dependencies remain for reproducibility; the container is network-detached and unrelated containers were not modified.
