# Third-party components

Original Gene’s Jukebox code is Apache-2.0; see LICENSE. Third-party components retain their own terms. This is a personal build, not a claim of public redistribution or patent clearance. No artifacts are published.

Runtime sources are pinned by URL and SHA-256 in `third_party/dependencies.lock.json`. `scripts/setup.py` builds these sources in `.deps`; it does not repackage Homebrew Qt or FFmpeg. Unmodified corresponding archives and build options are retained under `dist/corresponding-sources` when packaging. Package license texts are under `Contents/Resources/licenses` on macOS and `share/genes-jukebox/licenses` on Linux.

| Component | Version | Use | License |
|---|---|---|---|
| Qt Base (Core, Gui, Widgets, Concurrent, DBus; Cocoa/offscreen and image plugins) | 6.12.1 | Dynamically linked native UI | LGPL-3.0 option; bundled third-party notices apply |
| FFmpeg avformat, avcodec, avutil, swresample | 9.1 | Dynamically linked decoder/resampler | LGPL-2.1-or-later eligible build; GPL and nonfree disabled |
| miniaudio | 0.11.26 | Native device output only; built into application | MIT option, full license retained |
| libebur128 | 1.2.6 | Dynamically linked loudness measurement | MIT |
| SQLite amalgamation / FTS5 | 3.55.0 | Independent local database | Public domain dedication in source |

Qt includes third-party code such as PCRE2, zlib, libpng, libjpeg-turbo, HarfBuzz, double-conversion, and Unicode data. Its retained source archive contains the complete notices, attribution manifests, and license texts. The personal package audit checks the generated Qt SBOM, actual runtime inventory, license allowlist, and required notice files; an unknown component or missing obligation fails packaging. Full distribution clearance remains withheld. Build-only tools (moc, rcc, CMake, Ninja, pkg-config) are not shipped as player runtimes. Native OS frameworks are declared through the binary dependency inventory.

Fixtures are original generated waveforms, fictional tags, and procedural artwork. Fixture encoding uses `imageio-ffmpeg` 0.6.0’s separate FFmpeg binary as a test tool only. That binary is **not** linked or shipped with the application. No user music is packaged. System fonts are selected by Qt; no font files are bundled. Scene artwork and placeholder rendering are original project code.

FFmpeg is built with networking, protocols, programs, devices, GPL, and nonfree disabled. Actual configuration and binary links are checked in verification. Container and codec patent obligations may vary by jurisdiction and use; public binary redistribution is withheld until reviewed. See `docs/relinking.md` for replacement instructions. There is no prohibition on modification or reverse engineering for debugging modifications to LGPL components.

Primary licensing references reviewed on 2026-12-22: [Qt Licensing](https://doc.qt.io/qt-6/licensing.html), [FFmpeg legal guidance](https://www.ffmpeg.org/legal.html), and the license texts retained in each exact source archive. Those references do not establish legal clearance for redistribution.
