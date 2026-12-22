# Gene’s Jukebox — delivered

Implementation, runnable testing, fixes, and personal packaging are complete. Both delivered archives were extracted outside the checkout and verified. The original Apache LICENSE and supplied design were preserved. The owner subsequently authorized committing and pushing the current source to the configured repository. Binary release publication and hosted CI execution are outside this delivery.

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
