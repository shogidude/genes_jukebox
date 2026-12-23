# Replacing shared dependencies

CD ripping also dynamically links LAME, libogg, libvorbis and libvorbisenc. Replace
their ABI-compatible libraries alongside the others or rebuild from the pinned
archives. Encoder configure/make options and the generated macOS LAME export list
are retained under the platform folder in `dist/corresponding-sources/`.
`setup.py` reproduces the compiler/export overrides without patching the archives.

The personal package uses dynamic Qt and FFmpeg libraries, ordinary library search paths, and only local ad-hoc macOS signatures. It has no library-validation entitlement, DRM, remote gate, installer lock, or notarization restriction. Modified LGPL components may be replaced and the application may be rebuilt. Debugging modifications, including reverse engineering for that purpose, is allowed.

Retain the exact corresponding archives in `dist/corresponding-sources`, the SHA-256 lockfile, Qt configuration summary, FFmpeg configure options, and `scripts/setup.py`. Original application sources and CMake build files are in this repository. No dependency source patches were applied. The CLT header search path and Xcode-version-check configuration are recorded in setup.py; they do not modify Qt sources.

Build modified dependencies into `.deps/prefix`, then run `./scripts/build.sh` and `.tools/bin/python scripts/package.py`. On macOS, replacement libraries live in `Gene’s Jukebox.app/Contents/Frameworks`; plugins live in `Contents/PlugIns`. Preserve install names or adjust them with `install_name_tool`. Re-sign locally with `codesign --force --deep --sign - 'Gene’s Jukebox.app'` after changing binaries. No public signing credential is required.

On Linux, the relocatable personal bundle uses `lib/` and `plugins/`, with a launcher setting its own library path. Replace ABI-compatible shared objects there or rebuild with the supplied recipe. System libraries declared in `SYSTEM_DEPENDENCIES.txt` are supplied by the operating system.

The complete Apache-2.0 license for original sources and full third-party license texts accompany the build. A public redistribution needs a fresh inventory, corresponding-source delivery, notices review, and a decision on codec/patent obligations. The personal package is not a clearance statement.

Cover lookup additionally requires the bundled Qt Network library and TLS plugin. Replace them with ABI-compatible Qt 6 builds alongside the other Qt modules. macOS uses system Secure Transport; Ubuntu uses system OpenSSL 3 (`libssl3t64`) and `ca-certificates`, with no bundled private certificate store. The Public Suffix List and lookup code are retained unmodified in the corresponding Qt sources with MPL-2.0/BSD notices. FFmpeg remains network-disabled.
