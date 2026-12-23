# SPDX-License-Identifier: Apache-2.0
"""Retain dependency attributions and verify the explicitly selected runtime set."""
import hashlib,json,pathlib,re,shutil
ALLOWED_QT_LICENSES={
 'MIT','MIT AND MIT-open-group','BSD-2-Clause','BSD-3-Clause','BSD-4-Clause','Zlib','Apache-2.0','CC0-1.0','BSL-1.0',
 'AFL-2.1 OR GPL-2.0-or-later','GPL-2.0-only WITH Linux-syscall-note','HPND-sell-variant',
 'FTL OR GPL-2.0-only','BSD-2-Clause AND Imlib2','X11 AND HPND','CC0-1.0 OR Apache-2.0',
 'IJG AND BSD-3-Clause','Libpng AND libpng-2.0','LicenseRef-ICC-License',
 'LicenseRef-SHA1-Public-Domain','LicenseRef-BSD-3-Clause-with-PCRE2-Binary-Like-Packages-Exception',
 'Unicode-3.0','Unicode-DFS-2016','MIT AND LicenseRef-gnulib','FTL','HPND','LicenseRef-Adobe-2006',
 'LicenseRef-Freetype-BDF','LicenseRef-Freetype-PCF','LicenseRef-Freetype-Zlib','FSFAP','0BSD','MPL-2.0'
}
def audit(root,resources,binaries):
    qt=root/'.deps/src/qtbase-everywhere-src-6.12.1'
    sbom=root/'.deps/prefix/sbom/qtbase-6.12.1.spdx'
    if not sbom.exists():raise RuntimeError('Missing Qt build SBOM')
    shutil.copy2(sbom,resources/'qt-build.spdx')
    names=set(re.findall(r'PackageName: (.+)',sbom.read_text()))
    attribution_ids={name.split('_Attribution_',1)[1] for name in names if '_Attribution_' in name and name.split('_Attribution_',1)[0] in {'Core','Network','QTlsBackendSecureTransportPlugin','QTlsBackendOpenSSLPlugin','Gui','Widgets','DBus','Test','QCocoaIntegrationPlugin','QXcbIntegrationPlugin','XcbQpa','QComposePlatformInputContextPlugin','QIbusPlatformInputContextPlugin','BundledPcre2','BundledFreetype'}}
    attribution_ids.update({'pcre2','pcre2-sljit','zlib','libpng','libjpeg','harfbuzz-ng','freetype','doubleconversion'})
    retained=resources/'licenses/qt-attributions';retained.mkdir(parents=True,exist_ok=True)
    inventory=[]
    for path in qt.rglob('qt_attribution.json'):
        data=json.loads(path.read_text(),strict=False);items=data if isinstance(data,list) else [data]
        for item in items:
            if item.get('Id') not in attribution_ids:continue
            license_id=item.get('LicenseId','')
            if license_id not in ALLOWED_QT_LICENSES:raise RuntimeError('Unreviewed Qt attribution: '+item.get('Id','?')+' '+license_id)
            entry=dict(item);entry['sourceManifest']=str(path.relative_to(qt));inventory.append(entry)
            files=item.get('LicenseFiles',[])+([item['LicenseFile']] if 'LicenseFile' in item else [])+([item['CopyrightFile']] if 'CopyrightFile' in item else [])
            for name in files:
                src=path.parent/name
                if not src.is_file():raise RuntimeError('Missing required notice: '+str(src))
                dest=retained/path.parent.relative_to(qt)/name;dest.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(src,dest)
    # Retain all attribution declarations and license/copyright texts as a source-notice superset.
    for path in qt.rglob('*'):
        if path.is_file() and (path.name=='qt_attribution.json' or re.match(r'^(LICENSE|LICENCE|COPYING|COPYRIGHT|NOTICE)(\.|-|$)',path.name,re.I)):
            dest=retained/path.relative_to(qt);dest.parent.mkdir(parents=True,exist_ok=True)
            if not dest.exists():shutil.copy2(path,dest)
    (resources/'qt-runtime-attributions.json').write_text(json.dumps(inventory,indent=2)+'\n')
    sqlite=root/'.deps/src/sqlite-amalgamation-3550000/sqlite3.c'
    (resources/'licenses/SQLite-public-domain.txt').write_text(sqlite.read_text()[sqlite.read_text().index('/*\n** 2001 September 15'):sqlite.read_text().index('/*\n** 2001 September 15')+sqlite.read_text()[sqlite.read_text().index('/*\n** 2001 September 15'):].index('*/')+2])
    options=json.loads((root/'.deps/build/ffmpeg/build-options.json').read_text())
    text=json.dumps(options)
    if '--disable-gpl' not in text or '--disable-nonfree' not in text or '--disable-network' not in text:raise RuntimeError('FFmpeg configuration is not the audited local LGPL configuration')
    for encoder in ('lame-3.100','libogg-1.3.6','libvorbis-1.3.7'):
        options=json.loads((root/'.deps/build'/encoder/'build-options.json').read_text())
        flags=options['configure'] if isinstance(options,dict) else options
        if '--enable-shared' not in flags or '--disable-static' not in flags:
            raise RuntimeError('CD encoder was not built as an audited shared library: '+encoder)
        if not (resources/'licenses'/encoder/'COPYING').is_file():
            raise RuntimeError('Missing CD encoder license: '+encoder)
    checked=[]
    for binary in binaries:
        name=binary.name
        allowed=re.fullmatch(r'lib(?:Qt6(?:Core|Network|Gui|Widgets|Concurrent|DBus|Test|XcbQpa)|avcodec|avformat|avutil|swresample|ebur128|mp3lame|vorbis|vorbisenc|ogg)(?:[.0-9a-z_-]+)',name)
        allowed=allowed or name in {'genes-jukebox','gene-ui-tests','gene-tests','gene-audio-tests','gene-native-check','gene-crash-writer','gene-cover-tests','gene-cover-check','gene-cd-worker','gene-cd-tests'} or re.fullmatch(r'libq(?:cocoa|offscreen|xcb|jpeg|gif|ico|macstyle|securetransportbackend|opensslbackend)\.(?:dylib|so)',name)
        allowed=allowed or name in {'libcomposeplatforminputcontextplugin.so','libibusplatforminputcontextplugin.so'}
        if not allowed:raise RuntimeError('Unreviewed bundled binary: '+name)
        checked.append({'file':str(binary.relative_to(resources.parent.parent) if 'Contents' in binary.parts else binary.name),'sha256':hashlib.sha256(binary.read_bytes()).hexdigest() if name!='genes-jukebox' else 'See final archive checksum and packaged verification report'})
    report={'personalPackageDependencyCheck':'passed','publicRedistribution':'withheld pending codec/patent and distribution review','qtRuntimeAttributions':len(inventory),'binaryFiles':checked,'buildTools':'Qt build tools and their GPL-with-exception licenses are not player runtimes','licenseChoices':{'Qt':'LGPL-3.0-only','FFmpeg':'LGPL-2.1-or-later','miniaudio':'MIT','FreeType':'FTL','libdbus headers':'AFL-2.1','LAME':'LGPL-2.0-or-later','libogg':'BSD-3-Clause','libvorbis':'BSD-3-Clause'}}
    (resources/'dependency-audit.json').write_text(json.dumps(report,indent=2)+'\n')
    return report
