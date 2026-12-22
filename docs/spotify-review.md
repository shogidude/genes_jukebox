# Spotify review — 2026-12-22

**Result: unresolved permission prerequisites; standalone product only.** No live adapter, authentication flow, Spotify SDK, Spotify network client, credentials, branding, catalog, or synthetic provider UI is shipped. Enabling `GENE_ENABLE_SPOTIFY` fails configuration with this explanation. The offline player has no dependency on any music service.

The supplied specification §6 requires establishing the coding-tool provider’s retention, training, and disclosure conditions before using Spotify documentation, samples, or APIs. This session does not establish those contractual conditions. Consequently no Spotify site, documentation, API, real account, playlist, token, artwork, or response was accessed. This is a prerequisite that cannot be resolved by implementing an adapter or hiding it behind a switch.

The specification also identifies unresolved whole-product questions involving a local music player with effects and visualizers, reproduction of core Spotify functionality, and requirements for written permission. Separate tabs and disabled controls would not resolve these questions. The product therefore follows §6’s standalone fallback. This is a project decision based on the owner-supplied requirements, **not a claim that current Spotify terms were independently verified**.

Sources supplied by the owner, **not fetched or independently validated** during this review:

- Developer Terms, especially §IV.4: https://developer.spotify.com/personal/documentation/terms
- Developer Policy: https://developer.spotify.com/personal/documentation/policy
- Design guidelines: https://developer.spotify.com/personal/documentation/design
- Personal access: https://developer.spotify.com/personal/documentation/web-api/concepts/access-tiers
- December announcement: https://developer.spotify.com/blog/2026-12-08-updates-to-spotify-for-developers

Save albums, follow artists, playlist drafts and cleanup, authorization, official-device control, and catalog search are **awaiting permission review**, not implemented or verified with invented provider responses. Transport batching tests for those workflows would amount to developing an unresolved workflow, so they are also unrun. Public reverse-membership discovery and both visual modes in a Spotify context are excluded under the supplied specification. No live smoke test is appropriate until an actual permitted adapter exists.

The independent `SourceBoundary` uses only booleans and an abstract Local/External enum. Tests must establish that an unresolved review denies activation, uncertain source-stop state denies a handoff, and external context denies visualization. This does not implement Spotify or establish permission for any future feature.

To resume: the owner must independently establish the coding-tool conditions and applicable product permissions, then provide a reviewable record without secrets or live Spotify data. A later explicitly invoked review can check current official sources, determine permitted scope narrowly, implement only that scope, and create a separate owner-run live smoke test. No signup, login, credential request, or contact with Spotify is part of this goal.
