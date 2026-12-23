#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Rebuild the checked-in macOS icon from the original PNG using Apple tools."""
import pathlib
import platform
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent

if __name__ == '__main__':
    if platform.system() != 'Darwin':
        raise SystemExit('Icon conversion requires macOS sips and iconutil.')
    with tempfile.TemporaryDirectory(prefix='gene-icon-') as temporary:
        iconset = pathlib.Path(temporary) / 'app-icon.iconset'
        iconset.mkdir()
        for size in (16, 32, 128, 256, 512):
            for scale in (1, 2):
                suffix = '@2x' if scale == 2 else ''
                subprocess.run(['sips', '-z', str(size * scale), str(size * scale),
                                str(ROOT / 'resources/app-icon.png'), '--out',
                                str(iconset / f'icon_{size}x{size}{suffix}.png')],
                               check=True, capture_output=True)
        target = ROOT / 'resources/app-icon.icns'
        subprocess.run(['iconutil', '-c', 'icns', str(iconset), '-o', str(target)], check=True)
        print(target)
