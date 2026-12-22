# Album covers

Left-click the lower-left album image and choose **Download Cover Automatically** for the pictured album. It shows a single selected library song, falling back to the playing song when no single row is selected. The tooltip identifies the target. Missing covers are searched and downloaded in a persistent background queue. Only clear matches meeting the same conservative criteria below are applied automatically; uncertain candidates remain ready for review. Existing covers are preserved and automatic changes support Undo. Repeated clicks reuse an active or ready result.

**Finding covers…** / **Cover results…** opens the background review window. Closing that window leaves downloads running; its Pause/Cancel controls stop requests. Closing the player pauses everything, and reopening never resumes network work automatically. Background downloads, bulk review and single-album replacement use separate queues. All cover windows are nonmodal so library browsing and playback controls remain usable. **Choose / Replace Cover…** is also available from the image menu. One-time files and read-only profiles cannot save covers.

Use **Library → Find Missing Covers…**, choose Selected albums, Current view, or Entire library, then **Prepare Missing Albums**. Preparing is local. **Start / Resume** begins the search. Review results and click **Apply Selected**; uncertain matches are unchecked. Bulk application preserves every existing embedded or chosen cover, including partially covered albums.

Select a song and use **Change Album Cover…** for replacement. Its separate queue preserves unfinished bulk work. Preview another release using the candidate selector, refine the album/artist search fields, or choose a local JPEG/PNG/BMP image. Apply only after reviewing the preview. Restore Embedded Cover removes the override; Undo Cover Change or Edit → Undo restores the previous choices within the current session. No music file or tag is written.

The queue saves completed candidates, checkmarks and pending albums in the private profile. For bulk lookup and single-album replacement, Pause, Cancel Lookup and closing the dialog stop requests. Reopening remains offline until you explicitly resume. Retry Unmatched retries service errors and releases without covers; individual searches can be refined. Preparing a new bulk queue asks before replacing saved results. Applied covers remain in the library.

The service searches up to 25 MusicBrainz release records and offers up to eight ranked editions. It tries front covers until one exists. Preselection requires a unique exact artist/title/edition/year/track-count match in a non-truncated result set. Missing tags, mixed artists, edition differences and multiple plausible releases require review. Internal grouping uses album artist, album title, edition, year and the indexed album folder, keeping disc folders together. It does not merge unrelated albums just because the Albums view combines their titles. A selected/view album expands to its library tracks; only missing members change in bulk.

Requests use verified HTTPS, a meaningful application User-Agent, a fixed provider host allowlist, and a shared interval of at least 1.1 seconds, including redirects and retries. Busy/transient services receive up to three delayed retries (2/4/8-second backoff, honoring Retry-After up to an hour). Larger delays stop for a later explicit retry. Exhausted service/network errors pause the remaining queue, preserving pending albums rather than continuing to send requests during an outage. Requests time out after 20 seconds. JSON is limited to 2 MB; images to 8 MB and 40 megapixels. JPEG/PNG/BMP images are decoded and copied without source metadata into a JPEG of at most 1200 pixels; originals remain untouched. Local image paths are not retained in cover provenance.

Only requested album/artist search terms and release IDs leave the app. Local paths, audio, listening history and identifiers used for private grouping are not sent. MusicBrainz, Cover Art Archive and Internet Archive necessarily receive the requests and network address. Profile databases/backups contain private paths and should remain private. Saved images, provenance and lookup progress are included in backups. Schema 1 profiles migrate with a pre-migration backup; restoring an older backup also migrates. Older application versions cannot open schema 2 profiles.

Sources: [MusicBrainz API](https://musicbrainz.org/doc/MusicBrainz_API), [rate limiting](https://musicbrainz.org/doc/MusicBrainz_API/Rate_Limiting), [Cover Art Archive API](https://musicbrainz.org/doc/Cover_Art_Archive/API). No API key or subscription is required. Cover images retain their owners' rights; free access does not transfer copyright. No remote art is included in the distribution.

Tests use fictional metadata and a deterministic transport. A separate explicit online probe uses only the public release example from the CAA documentation, never a user library:

```sh
QT_QPA_PLATFORM=cocoa build/gene-cover-tests
# Linux desktop: xvfb-run -a env QT_QPA_PLATFORM=xcb build/gene-cover-tests
build/gene-cover-check --public-example
```

The normal test suite and packaged smoke check do not make online requests. See `docs/verification.md` for recorded results and platform limitations.
