# Application artwork

`app-icon.png` is original colorful jukebox artwork created for this project
with the built-in OpenAI image-generation tool on 2026-12-22. No reference images,
existing logos, album covers or personal media were used. It is included under
the project's Apache-2.0 license. The generated square PNG was resized to
1024 × 1024 with macOS `sips`, preserving transparency.

`app-icon.icns` contains 16, 32, 128, 256 and 512 point images at 1× and 2×.
Recreate it on macOS after changing the PNG:

```sh
.tools/bin/python scripts/build-icons.py
```

Both files are checked in. Ordinary builds use them without generation tools,
accounts or network requests. CMake embeds the ICNS in the Mac bundle and the PNG
as a Qt application resource. The disk image uses the same ICNS for its volume.

Generation prompt (built-in mode):

```text
Use case: logo-brand
Asset type: macOS application icon for Gene’s Jukebox, a personal music player
Primary request: create a beautiful colorful original jukebox icon.
Subject: a friendly retro jukebox with a bold luminous arch and a simple record at its center, recognizable at small Dock sizes.
Style/medium: polished dimensional app icon, clean sculpted shapes, rich joyful color, subtle highlights and restrained depth.
Composition/framing: one centered front-facing jukebox within a rounded-square tile, square 1024 by 1024 canvas, comfortable outer transparent padding, bold readable silhouette.
Scene/backdrop: transparent outside the rounded-square icon tile.
Constraints: no text, no lettering, no watermark, no existing logos, no tiny controls or intricate decorative details; attractive and legible at 32 pixels.
```

