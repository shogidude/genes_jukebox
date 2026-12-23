#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Verify the actual relocated bundle and its production UI test helpers offline."""
import array,hashlib,json,math,os,pathlib,platform,shutil,subprocess,tarfile,tempfile,time
from package_metadata import package_stem,project_version
ROOT=pathlib.Path(__file__).resolve().parent.parent

def main():
    system=platform.system();arch=platform.machine();stage=ROOT/'dist'/f'personal-{system.lower()}-{arch}'
    if not stage.is_dir():raise RuntimeError('Build and package first: .tools/bin/python scripts/package.py')
    archive=ROOT/'dist'/(package_stem(system,arch)+'.tar.gz')
    if not archive.is_file():raise RuntimeError('Missing packaged archive: '+str(archive))
    evidence=pathlib.Path(os.environ.get('GENE_PACKAGE_EVIDENCE_DIR',str(ROOT/'docs/evidence'/f'packaged-{system.lower()}-{arch}')));evidence.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='gene-package-check-') as temporary:
        clean=pathlib.Path(temporary).resolve();bundle=clean/'installed'
        with tarfile.open(archive) as packed:packed.extractall(clean/'unpacked',filter='data')
        disk_image=None
        if system=='Darwin':
            from macos_dmg import APP_NAME,install_from_dmg
            bundle=clean/'Applications'
            disk_image=install_from_dmg(ROOT/'dist'/(package_stem(system,arch)+'.dmg'),
                bundle/APP_NAME,clean/'unpacked'/stage.name/APP_NAME,project_version())
        else:
            shutil.move(clean/'unpacked'/stage.name,bundle)
        fixtures=clean/'generated-media';shutil.copytree(ROOT/'tests/fixtures',fixtures)
        output=clean/'results';output.mkdir();(clean/'home').mkdir();(clean/'tmp').mkdir()
        env={k:v for k,v in os.environ.items() if not k.startswith(('DYLD_','LD_','QT_','GENE_'))}
        env.update(HOME=str(clean/'home'),TMPDIR=str(clean/'tmp'),PATH='/usr/bin:/bin:/usr/sbin:/sbin',QT_QPA_PLATFORM='offscreen',GENE_FIXTURE_DIR=str(fixtures),GENE_EVIDENCE_DIR=str(output),GENE_NETWORK_LOG=str(output/'network-attempts.txt'))
        if system=='Darwin':
            app=bundle/'Gene’s Jukebox.app';binaries=app/'Contents/MacOS';executable=binaries/'genes-jukebox';resources=app/'Contents/Resources'
            interposer=clean/'network-audit.dylib'
            subprocess.run(['cc','-dynamiclib',str(ROOT/'tests/network_audit.c'),'-o',str(interposer)],check=True)
            env['DYLD_INSERT_LIBRARIES']=str(interposer)
            subprocess.run(['codesign','--verify','--deep','--strict',str(app)],check=True,capture_output=True)
        else:
            binaries=bundle/'bin';executable=binaries/'genes-jukebox';resources=bundle/'share/genes-jukebox'
            interposer=clean/'network-audit.so';subprocess.run(['cc','-shared','-fPIC',str(ROOT/'tests/network_audit.c'),'-ldl','-o',str(interposer)],check=True)
            env['LD_PRELOAD']=str(interposer);env['LD_LIBRARY_PATH']=str(bundle/'lib')
        def run(args,timeout=90,environment=None):
            result=subprocess.run(list(map(str,args)),cwd=clean,env=environment or env,text=True,capture_output=True,timeout=timeout)
            if result.returncode:raise RuntimeError(f'Packaged command failed ({result.returncode}): {args[0].name if isinstance(args[0],pathlib.Path) else args[0]}\n{result.stdout[-2000:]}\n{result.stderr[-2000:]}')
            return result
        launchenv=dict(env)
        if system=='Darwin':launchenv['DYLD_PRINT_LIBRARIES']='1'
        launch=run([executable,'--profile',clean/'first-profile','--create-profile','--test-sink','--quit-after','600'],environment=launchenv)
        (evidence/'launch.txt').write_text(launch.stdout+launch.stderr)
        actual_version=run([executable,'--version']).stdout.strip()
        if actual_version!='Gene’s Jukebox '+project_version():raise RuntimeError('Packaged executable version is stale: '+actual_version)
        if str(ROOT/'.deps') in launch.stderr:raise RuntimeError('Launch loaded a checkout dependency')
        run([executable,'--profile',clean/'first-profile','--test-sink','--quit-after','300'])
        manifest=json.loads((fixtures/'manifest.json').read_text());results=[]
        names=manifest['required']+manifest['extended']+['he-aac.m4a','mono-mp3.mp3','mono-vorbis.ogg','mono-opus.opus','hires.flac','hires-alac.m4a','misleading.mp3','art.flac']
        for name in names:
            pcmfile=output/(name+'.f32');result=run([executable,'--decode',fixtures/name,'--pcm',pcmfile]);report=json.loads(result.stdout)
            pcm=array.array('f');pcm.frombytes(pcmfile.read_bytes());duration=len(pcm)/2/48000
            if not report['finite'] or not .04<report['rms']<.2 or abs(duration-3)>.15:raise RuntimeError('Invalid decoded signal: '+name)
            markers=[]
            for at,hz in ((.5,440),(1.5,550),(2.5,660)):
                start=int(at*48000);n=4800
                a=sum(pcm[(start+i)*2]*math.sin(2*math.pi*hz*i/48000) for i in range(n))
                b=sum(pcm[(start+i)*2]*math.cos(2*math.pi*hz*i/48000) for i in range(n));amplitude=2*math.hypot(a,b)/n
                if amplitude<.04:raise RuntimeError('Missing original timing marker: '+name)
                markers.append(amplitude)
            seeks=[]
            for at in (.05,1.5,2.8):
                seek=json.loads(run([executable,'--decode',fixtures/name,'--seek',str(at)]).stdout)
                if not seek['finite'] or seek['rms']<.04 or abs(seek['frames']/48000-(duration-at))>.15:raise RuntimeError('Packaged seek failed: '+name)
                seeks.append({'seconds':at,'frames':seek['frames']})
            results.append({'file':name,'codec':report['codec'],'frames':report['frames'],'duration':duration,'rms':report['rms'],'markerAmplitudes':markers,'seeks':seeks})
        for name in ('gene-tests','gene-audio-tests','gene-ui-tests','gene-cover-tests','gene-cd-tests'):
            tested=run([binaries/name],timeout=300);(evidence/(name+'.txt')).write_text(tested.stdout+tested.stderr)
        native_output='blocked: no physical Linux audio device in this environment'
        desktop_env=dict(env);desktop_output=output/'desktop';desktop_output.mkdir()
        desktop_env['GENE_EVIDENCE_DIR']=str(desktop_output)
        desktop_args=[binaries/'gene-ui-tests','windowAndKeyboard','scanReviewAndIntegrity','aboutAndPlaylistKeyboard','filterBenchmark','alphabeticalSorting','consumingQueueAndInterruption','independentSourcesAndPlaylistReveal','unifiedFiltersMemoryAndLayouts','visualizerControlsAndPlayback']
        if system=='Darwin':
            desktop_env.update(QT_QPA_PLATFORM='cocoa',QT_WIDGETS_RHI='1',QT_LOGGING_RULES='qt.rhi.*=true')
            native=run([binaries/'gene-native-check'],timeout=90)
            (evidence/'native-audio.json').write_text(native.stdout)
            native_output='passed: actual CoreAudio callback, 17 codec/container variants'
        else:
            desktop_env['QT_QPA_PLATFORM']='xcb'
            desktop_args=['/usr/bin/xvfb-run','-a',*desktop_args]
        desktop=run(desktop_args,environment=desktop_env)
        cover_args=[binaries/'gene-cover-tests','nativeDialogWorkflow']
        if system!='Darwin':cover_args=['/usr/bin/xvfb-run','-a',*cover_args]
        covers=run(cover_args,environment=desktop_env)
        cd_args=[binaries/'gene-cd-tests','noDriveAndMenu','dialogRipCancelAndPlayback','workerCrashAndClose']
        if system!='Darwin':cd_args=['/usr/bin/xvfb-run','-a',*cd_args]
        cd_result=run(cd_args,environment=desktop_env)
        (evidence/'desktop-cd-ripping.txt').write_text(cd_result.stdout+cd_result.stderr)
        (evidence/'desktop-covers.txt').write_text(covers.stdout+covers.stderr)
        (evidence/'desktop-ui.txt').write_text(desktop.stdout+desktop.stderr)
        for path in desktop_output.iterdir():shutil.copy2(path,evidence/('desktop-'+path.name))
        desktop_launch=[executable,'--profile',clean/'first-profile','--test-sink','--quit-after','500']
        if system!='Darwin':desktop_launch=['/usr/bin/xvfb-run','-a',*desktop_launch]
        run(desktop_launch,environment=desktop_env)
        network=output/'network-attempts.txt';attempts=network.read_text() if network.exists() else ''
        (evidence/'network-attempts.txt').write_text(attempts or 'No internet socket, connect, or name-resolution calls observed. These APIs were denied in every verification process.\n')
        if attempts:raise RuntimeError('Application attempted network access: '+attempts)
        for path in output.iterdir():
            if path.suffix in {'.json','.png'}:shutil.copy2(path,evidence/path.name)
        audit=json.loads((resources/'dependency-audit.json').read_text())
        report={'platform':system,'architecture':arch,'relocatedOutsideCheckout':True,'freshProfileAndReopen':'passed','generatedFixtures':results,'productionUiHelper':'scan confirmation and Add Selected, read-only integrity, keyboard playlist editing, one-time privacy, soak and 100k visible filtering passed','desktopUi':'Cocoa with Metal requested' if system=='Darwin' else 'X11 under Xvfb','nativeOutput':native_output,'internetAttempts':0,'instrumentation':'denied socket(AF_INET/AF_INET6), internet connect, and getaddrinfo; not a kernel packet capture','dependencyAudit':audit['personalPackageDependencyCheck'],'executableSHA256':hashlib.sha256(executable.read_bytes()).hexdigest()}
        manifest=json.loads((resources/'source-build.json').read_text())
        for filename,digest in manifest['sourceFiles'].items():
            if hashlib.sha256((ROOT/filename).read_bytes()).hexdigest()!=digest:raise RuntimeError('Package source manifest differs: '+filename)
        report['sourceManifestMatchesCheckout']=True
        report['nowPlaying']='Consuming duplicate occurrences, interruption/resume offsets, independent normal playlists, bulk add, edit/undo, saved queue priority, unified filters, browsing memory and exact-occurrence reveal passed. Native normal/narrow/large-text workflows included.'
        report['visualizers']='Liquid Light Show, Midnight Neon Drive and Orbital Bloom render/palette/motion/audio-band checks passed; all six scenes retain Ambient independence. Native decoder/PCM plus controls, legacy/new presets, read-only profile, fullscreen shortcuts, narrow/large text and local EOF workflows passed. Frame costs and original rendered screenshots are retained.'
        report['alphabeticalSorting']='Leading A/The ignored only when another word follows; table directions, smart playlists, browser groups/facets, saved names, stable occurrences and unchanged identities passed.'
        report['coverArtwork']='Storage/migration, conservative matching, throttle/retry/cancel/resume, image bounds, review/apply, local picker, undo and native dialog passed using a deterministic transport; no public API requests in this offline check.'
        report['cdRipping']='MP3/Vorbis round trips, tags, PCM timing, file safety, failures/retries, modeless UI, concurrent playback, worker crash/cancel/cleanup and native drive enumeration passed. Physical CD reads/eject/unplug remain unverified: no optical drive available.'
        report['archiveSHA256']=hashlib.sha256(archive.read_bytes()).hexdigest()
        report['verifiedByExtractingArchive']=True
        if disk_image:report['diskImage']=disk_image
        (evidence/'report.json').write_text(json.dumps(report,indent=2)+'\n')
        print('Packaged verification passed:',evidence/'report.json')
if __name__=='__main__':main()
