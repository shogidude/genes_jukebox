#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Build pinned runtime dependencies from retained sources in .deps."""
import hashlib, json, os, pathlib, platform, subprocess, tarfile, urllib.request, zipfile
ROOT = pathlib.Path(__file__).resolve().parent.parent
D = ROOT / '.deps'
PREFIX = D / 'prefix'
ENV = dict(os.environ, PATH=str(ROOT / '.tools/bin') + os.pathsep + os.environ['PATH'])
if platform.system() == 'Darwin':
    SDK = subprocess.check_output(['xcrun', '--show-sdk-path'], text=True).strip()
    # Some CLT installations omit the toolchain header symlink; use the SDK's libc++.
    ENV['CXXFLAGS'] = ENV.get('CXXFLAGS', '') + ' -isystem ' + SDK + '/usr/include/c++/v1'
    ENV['OBJCXXFLAGS'] = ENV['CXXFLAGS']
    ENV['MACOSX_DEPLOYMENT_TARGET'] = '13.0'
JOBS = str(min(os.cpu_count() or 2, 8))

def run(*args, cwd=ROOT):
    print('+', *map(str, args), flush=True)
    subprocess.run(list(map(str, args)), cwd=cwd, env=ENV, check=True)

def main():
    for p in ('downloads', 'src', 'build', 'prefix'): (D / p).mkdir(parents=True, exist_ok=True)
    for name, item in json.loads((ROOT / 'third_party/dependencies.lock.json').read_text()).items():
        dest = D / 'downloads' / name
        if not dest.exists():
            run('curl', '-fL', '--retry', '3', '-o', dest, item['url'])
        if hashlib.sha256(dest.read_bytes()).hexdigest() != item['sha256']:
            raise RuntimeError('Checksum mismatch: ' + name)
        marker = D / 'src' / (name + '.extracted')
        if not marker.exists():
            if name.endswith('.zip'):
                with zipfile.ZipFile(dest) as a: a.extractall(D / 'src')
            else:
                with tarfile.open(dest) as a: a.extractall(D / 'src', filter='data')
            marker.touch()
    qt = D / 'src/qtbase-everywhere-src-6.12.1'
    native_plugin = PREFIX / ('plugins/platforms/libqcocoa.dylib' if platform.system() == 'Darwin' else 'plugins/platforms/libqxcb.so')
    if not (PREFIX / 'lib/cmake/Qt6/Qt6Config.cmake').exists() or not native_plugin.exists() or not (PREFIX / 'lib/cmake/Qt6Network/Qt6NetworkConfig.cmake').exists() or not (D / 'build/qt/cover-network-v1.complete').exists():
        args = ['cmake', '--fresh', '-S', qt, '-B', D/'build/qt', '-G', 'Ninja',
                '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_INSTALL_PREFIX='+str(PREFIX),
                '-DQT_BUILD_EXAMPLES=OFF', '-DQT_BUILD_TESTS=OFF', '-DBUILD_SHARED_LIBS=ON',
                '-DFEATURE_network=ON', '-DFEATURE_ssl=ON', '-DFEATURE_tuiotouch=OFF', '-DFEATURE_sql=OFF', '-DINPUT_opengl=no', '-DFEATURE_opengl=OFF',
                '-DFEATURE_printsupport=OFF', '-DFEATURE_icu=OFF', '-DFEATURE_glib=OFF',
                '-DFEATURE_system_pcre2=OFF', '-DFEATURE_system_zlib=OFF',
                '-DFEATURE_system_libpng=OFF', '-DFEATURE_system_libjpeg=OFF',
                '-DFEATURE_system_harfbuzz=OFF', '-DQT_GENERATE_SBOM=ON']
        if platform.system() == 'Darwin':
            args += ['-DFEATURE_framework=OFF', '-DFEATURE_openssl=OFF', '-DFEATURE_securetransport=ON', '-DCMAKE_OSX_DEPLOYMENT_TARGET=13.0', '-DQT_NO_XCODE_MIN_VERSION_CHECK=ON', '-DCMAKE_CXX_FLAGS='+ENV['CXXFLAGS'], '-DCMAKE_OBJCXX_FLAGS='+ENV['OBJCXXFLAGS']]
        else:
            args += ['-DFEATURE_xcb=ON', '-DFEATURE_openssl_linked=ON', '-DQT_QPA_DEFAULT_PLATFORM=xcb']
        run(*args)
        run('cmake', '--build', D/'build/qt', '--parallel', JOBS)
        run('cmake', '--install', D/'build/qt')
        if not native_plugin.exists():
            raise RuntimeError('Required native desktop plugin was not built: '+str(native_plugin))
        tls_plugin = PREFIX / ('plugins/tls/libqsecuretransportbackend.dylib' if platform.system() == 'Darwin' else 'plugins/tls/libqopensslbackend.so')
        if not tls_plugin.exists(): raise RuntimeError('Required verified TLS backend missing: '+str(tls_plugin))
        (D / 'build/qt/cover-network-v1.complete').touch()
    ff = D / 'src/ffmpeg-9.1'
    if not (D / 'build/ffmpeg/deployment-v2.complete').exists():
        b = D/'build/ffmpeg'; b.mkdir(exist_ok=True)
        args = [ff/'configure', '--prefix='+str(PREFIX), '--enable-shared', '--disable-static',
                '--disable-gpl', '--disable-nonfree', '--disable-autodetect', '--disable-network',
                '--disable-programs', '--disable-doc', '--disable-avdevice', '--disable-avfilter',
                '--disable-swscale', '--disable-encoders', '--disable-muxers', '--disable-protocols',
                '--disable-devices', '--disable-demuxers',
                '--enable-demuxer=mp3,ogg,flac,wav,aiff,mov,aac,matroska,wv,ape,asf,mpc,mpc8,tta,caf,mp2,dsf,iff',
                '--disable-debug', '--disable-x86asm']
        if platform.system() == 'Darwin': args += ['--install-name-dir=@rpath', '--extra-cflags=-mmacosx-version-min=13.0', '--extra-ldflags=-mmacosx-version-min=13.0']
        (b/'build-options.json').write_text(json.dumps(list(map(str,args)),indent=2))
        run(*args, cwd=b)
        run('make', '-j'+JOBS, cwd=b)
        run('make', 'install', cwd=b)
        (b/'deployment-v2.complete').touch()
    if not (D / 'build/ebur128/deployment-v2.complete').exists():
        run('cmake', '-S', D/'src/libebur128-1.2.6', '-B', D/'build/ebur128', '-G','Ninja',
            '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_INSTALL_PREFIX='+str(PREFIX),
            '-DBUILD_SHARED_LIBS=ON', '-DENABLE_INTERNAL_QUEUE_H=ON',
            '-DCMAKE_OSX_DEPLOYMENT_TARGET=13.0', '-DCMAKE_MACOSX_RPATH=ON', '-DCMAKE_INSTALL_NAME_DIR=@rpath')
        run('cmake', '--build', D/'build/ebur128', '--parallel', JOBS)
        run('cmake', '--install', D/'build/ebur128')
        (D/'build/ebur128/deployment-v2.complete').touch()
    # Encoding is separate from the decoder-only FFmpeg build. Only shared
    # libraries are installed; no command-line encoder or CD utility is shipped.
    for source, options in (
        ('libogg-1.3.6', []),
        ('libvorbis-1.3.7', ['--disable-examples']),
        ('lame-3.100', ['--disable-frontend', '--disable-decoder'])):
        b = D/'build'/source; b.mkdir(exist_ok=True)
        if (b/'cd-ripping-v1.complete').exists(): continue
        ENV['PKG_CONFIG_PATH'] = str(PREFIX/'lib/pkgconfig')
        ENV['CPPFLAGS'] = '-I'+str(PREFIX/'include')
        ENV['LDFLAGS'] = '-L'+str(PREFIX/'lib')
        if platform.system() == 'Darwin':
            ENV['CFLAGS'] = '-O2 -mmacosx-version-min=13.0'
            ENV['LDFLAGS'] += ' -mmacosx-version-min=13.0'
        args = [D/'src'/source/'configure', '--prefix='+str(PREFIX),
                '--enable-shared', '--disable-static', *options]
        if source.startswith('lame') and platform.system() == 'Darwin':
            args += ['--build='+('aarch64' if platform.machine() == 'arm64' else platform.machine())+'-apple-darwin']
        make_flags = []
        if source.startswith('libvorbis') and platform.system() == 'Darwin':
            # Override obsolete -force_cpusubtype_ALL added by upstream's
            # configure; keep the retained source archive unmodified.
            make_flags = ['CFLAGS='+ENV['CFLAGS']+' -fPIC -DUSE_MEMORY_H']
        if source.startswith('lame') and platform.system() == 'Darwin':
            # The upstream export list includes disabled decoder functions and
            # an obsolete, undefined compatibility symbol. Modern ld rejects it.
            exports = b/'encoder-symbols.txt'
            exports.write_text('\n'.join(line for line in (D/'src'/source/'include/libmp3lame.sym').read_text().splitlines()
                if not line.startswith(('hip_', 'lame_decode')) and line != 'lame_init_old')+'\n')
            make_flags = ['libmp3lame_la_LDFLAGS=-version-info 0:0 -export-symbols '+str(exports)+' -no-undefined']
        (b/'build-options.json').write_text(json.dumps({'configure':list(map(str,args)), 'makeFlags':make_flags},indent=2))
        run(*args, cwd=b)
        run('make', '-j'+JOBS, *make_flags, cwd=b)
        run('make', 'install', *make_flags, cwd=b)
        (b/'cd-ripping-v1.complete').touch()
    print('Dependencies ready in', PREFIX)

if __name__ == '__main__': main()
