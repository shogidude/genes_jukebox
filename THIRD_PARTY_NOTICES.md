# Third-party components

Original Gene’s Jukebox code is Apache-2.0; see LICENSE. Third-party components retain their own terms. This is a personal build, not a claim of public redistribution or patent clearance. No artifacts are published.

Runtime sources are pinned by URL and SHA-256 in `third_party/dependencies.lock.json`. `scripts/setup.py` builds these sources in `.deps`; it does not repackage Homebrew Qt or FFmpeg. Unmodified corresponding archives and build options are retained under `dist/corresponding-sources` when packaging. Package license texts are under `Contents/Resources/licenses` on macOS and `share/genes-jukebox/licenses` on Linux.

| Component | Version | Use | License |
|---|---|---|---|
| Qt Base (Core, Gui, Widgets, Concurrent, Network, DBus; platform, image and TLS plugins) | 6.12.1 | Dynamically linked native UI | LGPL-3.0 option; bundled third-party notices apply |
| FFmpeg avformat, avcodec, avutil, swresample | 9.1 | Dynamically linked decoder/resampler | LGPL-2.1-or-later eligible build; GPL and nonfree disabled |
| miniaudio | 0.11.26 | Native device output only; built into application | MIT option, full license retained |
| libebur128 | 1.2.6 | Dynamically linked loudness measurement | MIT |
| LAME (libmp3lame) | 3.100 | Dynamically linked MP3 encoder for CD ripping; frontend/decoder disabled | LGPL-2.0-or-later |
| libogg | 1.3.6 | Dynamically linked Ogg stream writer | BSD-3-Clause |
| libvorbis / libvorbisenc | 1.3.7 | Dynamically linked Vorbis encoder | BSD-3-Clause |
| SQLite amalgamation / FTS5 | 3.55.0 | Independent local database | Public domain dedication in source |

Qt includes third-party code such as PCRE2, zlib, libpng, libjpeg-turbo, HarfBuzz, double-conversion, and Unicode data. Its retained source archive contains the complete notices, attribution manifests, and license texts. The personal package audit checks the generated Qt SBOM, actual runtime inventory, license allowlist, and required notice files; an unknown component or missing obligation fails packaging. Full distribution clearance remains withheld. Build-only tools (moc, rcc, CMake, Ninja, pkg-config) are not shipped as player runtimes. Native OS frameworks are declared through the binary dependency inventory.

Fixtures are original generated waveforms, fictional tags, and procedural artwork. Fixture encoding uses `imageio-ffmpeg` 0.6.0’s separate FFmpeg binary as a test tool only. That binary is **not** linked or shipped with the application. No user music is packaged. System fonts are selected by Qt; no font files are bundled. Scene artwork and placeholder rendering are original project code.

The colorful jukebox application icon is original artwork generated for this project with OpenAI's built-in image-generation tool, without reference images or third-party logos. Its PNG, macOS ICNS variants and generation prompt are recorded under `resources/` and included under the project's Apache-2.0 license.

FFmpeg is built with networking, protocols, programs, devices, GPL, and nonfree disabled. Actual configuration and binary links are checked in verification. Container and codec patent obligations may vary by jurisdiction and use; public binary redistribution is withheld until reviewed. See `docs/relinking.md` for replacement instructions. There is no prohibition on modification or reverse engineering for debugging modifications to LGPL components.

Primary licensing references reviewed on 2026-12-22: [Qt Licensing](https://doc.qt.io/qt-6/licensing.html), [FFmpeg legal guidance](https://www.ffmpeg.org/legal.html), and the license texts retained in each exact source archive. Those references do not establish legal clearance for redistribution.

CD encoding uses the pinned original [LAME](https://lame.sourceforge.io/download.php) and [Xiph](https://xiph.org/downloads/) releases. Their complete COPYING files, source archives and build options accompany the package. macOS setup overrides Vorbis's obsolete CPU compiler flag and filters disabled/obsolete LAME export symbols in a generated build-directory list; the source archives are unmodified. The recipe and generated export list are retained for rebuilding/replacing these shared libraries. Native CD access uses macOS IOKit/Disk Arbitration or Linux CD-ROM ioctls; no CD utility or encoder executable is repackaged. FFmpeg remains decoder-only and network-disabled.

Album-cover lookup uses Qt Network only after an explicit user action. macOS uses the system Secure Transport framework; Linux uses Qt's OpenSSL TLS plugin linked to the Ubuntu `libssl3t64` runtime (OpenSSL 3, Apache-2.0), declared as a system dependency rather than repackaged. Certificate verification remains enabled. Qt Network includes the Public Suffix List (MPL-2.0) and its libpsl lookup code (BSD-3-Clause); both license texts and the unmodified corresponding Qt sources accompany the package. No credentials or service libraries are needed.

MusicBrainz metadata and Cover Art Archive / Internet Archive images are optional remote content, not bundled music or artwork. Cover images retain their owners' rights; public access is not a public-domain dedication. The app records the chosen release/source in the private profile. No downloaded cover is distributed with these packages.
