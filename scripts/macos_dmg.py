# SPDX-License-Identifier: Apache-2.0
"""Create a local drag-to-Applications image and verify a copy after ejecting it."""
from contextlib import contextmanager
import hashlib
import os
import pathlib
import plistlib
import shutil
import stat
import subprocess
import tempfile

APP_NAME = 'Gene’s Jukebox.app'


def run(*args):
    return subprocess.check_output(list(map(str, args)))


def create_dmg(app, destination):
    # Build next to the destination so replacement is atomic. A failed build
    # leaves the previous disk image available.
    with tempfile.TemporaryDirectory(prefix='.gene-dmg-', dir=destination.parent) as temporary:
        work = pathlib.Path(temporary)
        payload = work / 'payload'
        payload.mkdir()
        run('ditto', app, payload / APP_NAME)
        (payload / 'Applications').symlink_to('/Applications')
        (payload / 'Install.txt').write_text(
            'Gene’s Jukebox\n\n'
            'Drag Gene’s Jukebox.app onto Applications. Eject this disk image, '
            'then open Gene’s Jukebox from Applications.\n\n'
            'To update: quit Gene’s Jukebox, drag the new app onto Applications, '
            'and choose Replace. Your library, playlists, settings and saved '
            'covers are stored separately from the app.\n\n'
            'This is a personal build with local ad-hoc signing, not Apple '
            'notarization. No administrator installer or startup service is added.\n',
            encoding='utf-8')
        shutil.copy2(app / 'Contents/Resources/app-icon.icns', payload / '.VolumeIcon.icns')
        writable = work / 'writable.dmg'
        run('hdiutil', 'create', '-quiet', '-fs', 'HFS+', '-format', 'UDRW',
            '-volname', 'Gene’s Jukebox', '-srcfolder', payload, writable)
        # hdiutil does not transfer the source directory's Finder flags onto
        # the volume root. Set the custom icon on the actual writable volume.
        with mounted_dmg(writable, read_only=False) as volume:
            run('SetFile', '-a', 'C', volume)
        image = work / 'jukebox.dmg'
        run('hdiutil', 'convert', '-quiet', writable, '-format', 'UDZO',
            '-imagekey', 'zlib-level=9', '-o', image)
        run('hdiutil', 'verify', '-quiet', image)
        os.replace(image, destination)
    print(destination)


@contextmanager
def mounted_dmg(image, read_only=True):
    with tempfile.TemporaryDirectory(prefix='gene-dmg-mount-') as temporary:
        mount = pathlib.Path(temporary) / 'volume'
        info = plistlib.loads(run('hdiutil', 'attach', '-readonly' if read_only else '-readwrite', '-nobrowse',
                                 '-noautoopen', '-mountpoint', mount, '-plist', image))
        devices = [e['dev-entry'] for e in info['system-entities'] if 'mount-point' in e]
        try:
            if len(devices) != 1 or not mount.is_dir():
                raise RuntimeError('Expected one mounted application volume.')
            yield mount
        finally:
            for device in devices:
                run('hdiutil', 'detach', '-quiet', device)


def tree_inventory(root):
    inventory = {}
    for path in sorted(root.rglob('*')):
        name = str(path.relative_to(root))
        mode = stat.S_IMODE(path.lstat().st_mode)
        if path.is_symlink():
            inventory[name] = ('link', os.readlink(path))
        elif path.is_file():
            inventory[name] = ('file', mode, hashlib.sha256(path.read_bytes()).hexdigest())
        elif path.is_dir():
            inventory[name] = ('directory', mode)
    return inventory


def install_from_dmg(image, destination, expected_app, version):
    """Copy into an isolated Applications directory; never touch the owner's app."""
    run('hdiutil', 'verify', '-quiet', image)
    with mounted_dmg(image) as volume:
        link = volume / 'Applications'
        if not link.is_symlink() or os.readlink(link) != '/Applications':
            raise RuntimeError('Disk image is missing its Applications shortcut.')
        app = volume / APP_NAME
        info = plistlib.loads((app / 'Contents/Info.plist').read_bytes())
        if (info.get('CFBundleShortVersionString') != version or
                info.get('CFBundleVersion') != version or
                info.get('CFBundleIconFile') != 'app-icon.icns'):
            raise RuntimeError('Disk image has incorrect version or icon metadata.')
        icon = app / 'Contents/Resources/app-icon.icns'
        if icon.read_bytes() != (volume / '.VolumeIcon.icns').read_bytes():
            raise RuntimeError('Disk image volume icon differs from the app icon.')
        finder_info = bytes.fromhex(run('xattr', '-px', 'com.apple.FinderInfo', volume).decode())
        if not int.from_bytes(finder_info[8:10], 'big') & 0x400:
            raise RuntimeError('Disk image volume is missing its custom-icon flag.')
        run('codesign', '--verify', '--deep', '--strict', app)
        if tree_inventory(app) != tree_inventory(expected_app):
            raise RuntimeError('Disk image app differs from the tar archive.')
        destination.parent.mkdir(parents=True, exist_ok=True)
        run('ditto', app, destination)
    # The image has been ejected before any installed-app execution.
    run('codesign', '--verify', '--deep', '--strict', destination)
    if tree_inventory(destination) != tree_inventory(expected_app):
        raise RuntimeError('Installed application differs from the archive.')
    return {'verified': True, 'applicationsShortcut': '/Applications',
            'installedCopyMatchesArchive': True, 'ejectedBeforeLaunch': True,
            'version': version, 'appAndVolumeIcon': 'app-icon.icns',
            'sha256': hashlib.sha256(image.read_bytes()).hexdigest()}
