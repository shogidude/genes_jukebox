#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Personal native package. Never silently copies host package-manager libraries."""
import hashlib,json,os,pathlib,platform,re,shutil,subprocess,tarfile
from license_audit import audit
from package_metadata import package_stem,require_current_build
ROOT=pathlib.Path(__file__).resolve().parent.parent
PREFIX=ROOT/'.deps/prefix'
DIST=ROOT/'dist'
def run(*args):return subprocess.check_output(list(map(str,args)),text=True)
def main():
    version=require_current_build()
    DIST.mkdir(exist_ok=True)
    system=platform.system();arch=platform.machine()
    stage=DIST/f'personal-{system.lower()}-{arch}'
    if stage.exists():
        # Preserve earlier builds for comparison rather than removing them.
        previous=stage.with_name(stage.name+'-previous')
        n=1
        while previous.exists():previous=stage.with_name(stage.name+f'-previous-{n}');n+=1
        # shutil.move also preserves an earlier stage across Docker overlay
        # layers, where renaming a directory can return EXDEV.
        shutil.move(stage,previous)
    stage.mkdir()
    if system=='Darwin':
        app=stage/'Gene’s Jukebox.app';shutil.copytree(ROOT/'build/genes-jukebox.app',app)
        libs=app/'Contents/Frameworks';plugins=app/'Contents/PlugIns';resources=app/'Contents/Resources'
        libs.mkdir();resources.mkdir(exist_ok=True)
        executable=app/'Contents/MacOS/genes-jukebox'
        (resources/'qt.conf').write_text('[Paths]\nPlugins = PlugIns\nLibraries = Frameworks\n')
        for sub,names in {'platforms':['libqcocoa.dylib','libqoffscreen.dylib'],'imageformats':['libqjpeg.dylib','libqgif.dylib','libqico.dylib'],'styles':['libqmacstyle.dylib'],'tls':['libqsecuretransportbackend.dylib']}.items():
            (plugins/sub).mkdir(parents=True)
            for name in names:
                src=PREFIX/'plugins'/sub/name
                if not src.exists():raise RuntimeError('Required Qt plugin missing: '+str(src))
                shutil.copy2(src,plugins/sub/name)
        helpers=[]
        for name in ('gene-ui-tests','gene-tests','gene-audio-tests','gene-native-check','gene-crash-writer','gene-cover-tests','gene-cover-check','gene-cd-worker','gene-cd-tests'):
            target=app/'Contents/MacOS'/name;shutil.copy2(ROOT/'build'/name,target);helpers.append(target)
        pending=[executable,*helpers,*plugins.rglob('*.dylib')];seen=set();inventory=[]
        while pending:
            binary=pending.pop()
            if binary in seen:continue
            seen.add(binary)
            dependencies=[line.strip().split(' (')[0] for line in run('otool','-L',binary).splitlines()[1:]]
            for dep in dependencies:
                if dep.startswith('/System/') or dep.startswith('/usr/lib/'):continue
                name=pathlib.Path(dep).name
                candidate=PREFIX/'lib'/name
                if not candidate.exists():
                    if name==binary.name:continue
                    raise RuntimeError('Unreviewed runtime dependency: '+dep)
                target=libs/name
                if not target.exists():shutil.copy2(candidate.resolve(),target);pending.append(target);inventory.append({'file':name,'source':str(candidate.relative_to(ROOT))})
                if dep!=f'@rpath/{name}':run('install_name_tool','-change',dep,f'@rpath/{name}',binary)
            if binary.suffix=='.dylib':run('install_name_tool','-id',f'@rpath/{binary.name}',binary)
            commands=run('otool','-l',binary).splitlines()
            rpaths=[]
            for i,line in enumerate(commands):
                if line.strip()=='cmd LC_RPATH':rpaths.append(commands[i+2].strip().split(' ')[1])
            for rpath in rpaths:
                if str(ROOT) in rpath or rpath.startswith('/opt/homebrew'):run('install_name_tool','-delete_rpath',rpath,binary)
            if binary in [executable,*helpers] and '@executable_path/../Frameworks' not in rpaths:run('install_name_tool','-add_rpath','@executable_path/../Frameworks',binary)
        for binary in sorted(seen,key=lambda x:x==executable):run('codesign','--force','--sign','-',binary)
        run('codesign','--force','--deep','--sign','-',app)
    else:
        resources=stage/'share/genes-jukebox';resources.mkdir(parents=True)
        (stage/'bin').mkdir();libs=stage/'lib';libs.mkdir();plugins=stage/'plugins';plugins.mkdir()
        executable=stage/'bin/genes-jukebox';shutil.copy2(ROOT/'build/genes-jukebox',executable)
        inventory=[]
        for pattern in ('libQt6Core.so*','libQt6Gui.so*','libQt6Widgets.so*','libQt6Concurrent.so*','libQt6Network.so*','libQt6DBus.so*','libQt6Test.so*','libQt6XcbQpa.so*','libav*.so*','libswresample.so*','libebur128.so*','libmp3lame.so*','libvorbis.so*','libvorbisenc.so*','libogg.so*'):
            for src in (PREFIX/'lib').glob(pattern):
                if not (libs/src.name).exists():shutil.copy2(src.resolve(),libs/src.name);inventory.append({'file':src.name,'source':str(src.relative_to(ROOT))})
        for sub,names in {'platforms':['libqxcb.so','libqoffscreen.so'],'imageformats':['libqjpeg.so','libqgif.so','libqico.so'],'platforminputcontexts':['libcomposeplatforminputcontextplugin.so','libibusplatforminputcontextplugin.so'],'tls':['libqopensslbackend.so']}.items():
            (plugins/sub).mkdir(parents=True,exist_ok=True)
            for name in names:
                src=PREFIX/'plugins'/sub/name
                if not src.exists():raise RuntimeError('Required Qt plugin missing: '+str(src))
                shutil.copy2(src,plugins/sub/name)
        helpers=[]
        for name in ('gene-ui-tests','gene-tests','gene-audio-tests','gene-native-check','gene-crash-writer','gene-cover-tests','gene-cover-check','gene-cd-worker','gene-cd-tests'):
            target=stage/'bin'/name;shutil.copy2(ROOT/'build'/name,target);helpers.append(target)
        if not shutil.which('patchelf'):raise RuntimeError('Install the build-only patchelf utility before packaging Linux')
        seen={executable,*helpers,*libs.iterdir(),*plugins.rglob('*.so')}
        for binary in seen:
            origin='$ORIGIN' if binary.parent==libs else '$ORIGIN/../lib' if binary.parent==stage/'bin' else '$ORIGIN/../../lib'
            run('patchelf','--set-rpath',origin,binary)
        (stage/'bin/qt.conf').write_text('[Paths]\nPrefix = ..\nPlugins = plugins\nLibraries = lib\n')
        launcher=stage/'genes-jukebox';launcher.write_text('#!/bin/sh\nset -eu\ngene_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)\nexport LD_LIBRARY_PATH="$gene_dir/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"\nexec "$gene_dir/bin/genes-jukebox" "$@"\n');launcher.chmod(0o755)
        (resources/'SYSTEM_DEPENDENCIES.txt').write_text(run('ldd',executable))
    legal=resources/'licenses';legal.mkdir(exist_ok=True)
    for name in ('LICENSE','THIRD_PARTY_NOTICES.md','README.md'):
        if (ROOT/name).exists():shutil.copy2(ROOT/name,resources/name)
    for name in ('help.md','spotify-review.md','relinking.md','verification.md','cover-art.md','cd-ripping.md','now-playing-design.md','visualizers-design.md'):
        if (ROOT/'docs'/name).exists():
            shutil.copy2(ROOT/'docs'/name,resources/name)
            (resources/'docs').mkdir(exist_ok=True)
            shutil.copy2(ROOT/'docs'/name,resources/'docs'/name)
    for name in ('qtbase-everywhere-src-6.12.1','ffmpeg-9.1','miniaudio-0.11.26','libebur128-1.2.6','lame-3.100','libogg-1.3.6','libvorbis-1.3.7'):
        src=ROOT/'.deps/src'/name;dest=legal/name;dest.mkdir(exist_ok=True)
        for pattern in ('LICENSE*','COPYING*'):
            for p in src.glob(pattern):
                if p.is_dir():shutil.copytree(p,dest/p.name,dirs_exist_ok=True)
                else:shutil.copy2(p,dest/p.name)
    # Corresponding unmodified sources, embedded notices, and exact setup options accompany the archive.
    sources=DIST/'corresponding-sources';sources.mkdir(exist_ok=True)
    for src in (ROOT/'.deps/downloads').iterdir():
        if src.is_file() and not (sources/src.name).exists():shutil.copy2(src,sources/src.name)
    shutil.copy2(ROOT/'third_party/dependencies.lock.json',sources/'dependencies.lock.json')
    for name in ('setup.py','setup.sh','build.sh','build-package.sh','package.py','package_metadata.py','macos_dmg.py','license_audit.py'):
        shutil.copy2(ROOT/'scripts'/name,sources/name)
    options=sources/f'{system.lower()}-{arch}';options.mkdir(exist_ok=True)
    shutil.copy2(ROOT/'.deps/build/ffmpeg/build-options.json',options/'ffmpeg-build-options.json')
    shutil.copy2(ROOT/'.deps/build/qt/config.summary',options/'qt-config.summary')
    for encoder in ('lame-3.100','libogg-1.3.6','libvorbis-1.3.7'):
        shutil.copy2(ROOT/'.deps/build'/encoder/'build-options.json',options/(encoder+'-build-options.json'))
    exports=ROOT/'.deps/build/lame-3.100/encoder-symbols.txt'
    if system=='Darwin':shutil.copy2(exports,options/'lame-encoder-symbols.txt')
    source_files=[]
    for name in ('src','tests','scripts','resources','third_party','.github','docs'):
        source_files.extend(p for p in (ROOT/name).rglob('*') if p.is_file() and not any(x in p.parts for x in ('__pycache__','fixtures','evidence')))
    source_files.extend(ROOT/name for name in ('CMakeLists.txt','resources.qrc','LICENSE','README.md','THIRD_PARTY_NOTICES.md','Genes_Jukebox_Design.md','.gitignore'))
    source_archive=DIST/f'GenesJukebox-{version}-source.tar.gz'
    with tarfile.open(source_archive,'w:gz') as a:
        for p in sorted(source_files):a.add(p,arcname=f'GenesJukebox-{version}/'+str(p.relative_to(ROOT)))
    (resources/'source-build.json').write_text(json.dumps({'platform':system,'architecture':arch,'version':version,'build':'Release','sourceFiles':{str(p.relative_to(ROOT)):hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(source_files)}},indent=2)+'\n')
    if system=='Linux':
        dependencies=[]
        for binary in sorted(seen):
            links=run('ldd',binary)
            if 'not found' in links:raise RuntimeError('Missing runtime dependency for '+binary.name+'\n'+links)
            dependencies.append(str(binary.relative_to(stage))+'\n'+links)
        (resources/'SYSTEM_DEPENDENCIES.txt').write_text('\n'.join(dependencies))
    audit(ROOT,resources,seen)
    (resources/'runtime-inventory.json').write_text(json.dumps(inventory,indent=2)+'\n')
    if system=='Darwin':run('codesign','--force','--deep','--sign','-',app)
    archive=DIST/(package_stem(system,arch)+'.tar.gz')
    with tarfile.open(archive,'w:gz') as a:a.add(stage,arcname=stage.name)
    if system=='Darwin':
        from macos_dmg import create_dmg
        create_dmg(app,DIST/(package_stem(system,arch)+'.dmg'))
    sums={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(DIST.iterdir()) if p.name.endswith(('.tar.gz','.dmg'))}
    (DIST/'SHA256SUMS').write_text(''.join(f'{digest}  {name}\n' for name,digest in sums.items()))
    print(archive)
    print('Retained corresponding sources:',sources)

if __name__=='__main__':main()
