#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Original generated signals encoded by a separate test-only FFmpeg executable."""
import array, hashlib, json, math, pathlib, shutil, struct, subprocess, wave, zlib
import imageio_ffmpeg
ROOT = pathlib.Path(__file__).resolve().parent.parent
FIX = ROOT/'tests/fixtures'

def wav(path, rate=48000, channels=2, seconds=3, amplitude=.18, start=0):
    samples=array.array('h')
    for i in range(round(rate*seconds)):
        t=(i+start)/rate
        for c in range(channels):
            frequency=(440 if c%2==0 else 660)+int(t)*110
            value=amplitude*math.sin(2*math.pi*frequency*t)
            samples.append(round(value*32767))
    with wave.open(str(path),'wb') as f:
        f.setnchannels(channels);f.setsampwidth(2);f.setframerate(rate);f.writeframes(samples.tobytes())

def png(path):
    width=128;height=128
    raw=b''.join(b'\0'+b''.join(bytes((25+x//2,70+y,85+x//3)) for x in range(width)) for y in range(height))
    def chunk(kind,data): return struct.pack('>I',len(data))+kind+data+struct.pack('>I',zlib.crc32(kind+data))
    path.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',width,height,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b''))

def main():
    FIX.mkdir(parents=True,exist_ok=True)
    encoder=imageio_ffmpeg.get_ffmpeg_exe()
    def encode(src,name,options,extra=()):
        dest=FIX/name
        subprocess.run([encoder,'-hide_banner','-loglevel','error','-y','-i',str(src),*extra,
            '-map','0:a:0','-metadata','title=Café at Dawn','-metadata','artist=The Example Quartet',
            '-metadata','album=Imaginary Horizons','-metadata','album_artist=The Example Quartet',
            '-metadata','genre=Jazz','-metadata','date=1967','-metadata','track=1/3','-metadata','disc=1/2',
            *options,str(dest)],check=True)
        return dest
    wav(FIX/'reference.wav');wav(FIX/'mono.wav',44100,1);wav(FIX/'source-96k.wav',96000)
    wav(FIX/'surround.wav',48000,6);wav(FIX/'quiet.wav',amplitude=.025,seconds=5);wav(FIX/'loud.wav',amplitude=.1,seconds=5)
    wav(FIX/'silence.wav',amplitude=0);wav(FIX/'continuous.wav',seconds=4);wav(FIX/'part1.wav',seconds=2);wav(FIX/'part2.wav',seconds=2,start=96000)
    png(FIX/'original-cover.png')
    matrix=[('mp3-cbr.mp3',['-c:a','libmp3lame','-b:a','192k']),('mp3-vbr.mp3',['-c:a','libmp3lame','-q:a','2']),
        ('vorbis.ogg',['-c:a','libvorbis','-q:a','5']),('opus.opus',['-c:a','libopus','-b:a','128k']),
        ('native.flac',['-c:a','flac']),('ogg-flac.oga',['-c:a','flac','-f','ogg']),
        ('integer.wav',['-c:a','pcm_s24le']),('float.wav',['-c:a','pcm_f32le']),
        ('pcm.aiff',['-c:a','pcm_s24be']),('pcm.aifc',['-c:a','pcm_s16le','-f','aiff']),
        ('aac.m4a',['-c:a','aac','-b:a','192k']),('adts.aac',['-c:a','aac','-b:a','192k','-f','adts']),
        ('alac.m4a',['-c:a','alac']),('webm-opus.webm',['-c:a','libopus']),('webm-vorbis.webm',['-c:a','libvorbis']),
        ('matroska-flac.mka',['-c:a','flac']),('matroska-opus.mka',['-c:a','libopus']),
        ('wavpack.wv',['-c:a','wavpack']),('wma.wma',['-c:a','wmav2']),('tta.tta',['-c:a','tta']),
        ('pcm.caf',['-c:a','pcm_s24le']),('layer2.mp2',['-c:a','mp2'])]
    for name,options in matrix:encode(FIX/'reference.wav',name,options)
    encode(FIX/'mono.wav','mono-mp3.mp3',['-c:a','libmp3lame','-q:a','3'])
    encode(FIX/'mono.wav','mono-vorbis.ogg',['-c:a','libvorbis'])
    encode(FIX/'mono.wav','mono-opus.opus',['-c:a','libopus'])
    encode(FIX/'source-96k.wav','hires.flac',['-c:a','flac','-sample_fmt','s32'])
    encode(FIX/'source-96k.wav','hires-alac.m4a',['-c:a','alac','-sample_fmt','s32p'])
    shutil.copyfile(FIX/'opus.opus',FIX/'misleading.mp3')
    (FIX/'manifest.mp3').write_text('#EXTM3U\nhttps://example.invalid/audio.mp3\n../unapproved.wav\n')
    (FIX/'truncated.ogg').write_bytes((FIX/'vorbis.ogg').read_bytes()[:150])
    (FIX/'unknown.m3u8').write_text('#EXTM3U\nnot-approved/missing.mp3\nhttps://example.invalid/music\n')
    shutil.copyfile(ROOT/'tests/assets/generated-he-aac.m4a',FIX/'he-aac.m4a')
    # Original FLAC with embedded artwork; the encoder is separate from the player.
    subprocess.run([encoder,'-hide_banner','-loglevel','error','-y','-i',str(FIX/'reference.wav'),'-i',str(FIX/'original-cover.png'),'-map','0:a','-map','1:v','-c:a','flac','-c:v','copy','-disposition:v','attached_pic','-metadata','title=Art Study','-metadata','artist=The Example Quartet',str(FIX/'art.flac')],check=True)
    malformed=b'ID3\x04\x00\x00\x7f\x7f\x7f\x7f'+(FIX/'mp3-cbr.mp3').read_bytes()[10:]
    (FIX/'malformed-tags.mp3').write_bytes(malformed)
    def atom(kind,payload):return struct.pack('>I',len(payload)+8)+kind+payload
    url=b'https://example.invalid/unapproved.m4a\0'
    ref=atom(b'rdrf',b'\0'*4+b'url '+struct.pack('>I',len(url))+url)
    (FIX/'external-reference.mov').write_bytes(atom(b'ftyp',b'qt  '+b'\0'*4+b'qt  ')+atom(b'moov',atom(b'rmra',atom(b'rmda',ref))))
    # Replace the PNG IHDR with a declared huge image, retaining a tiny payload.
    pngdata=(FIX/'original-cover.png').read_bytes(); huge=struct.pack('>IIBBBBB',100000,100000,8,2,0,0,0)
    hugepng=pngdata[:8]+atom(b'IHDR',huge) # Construct PNG chunks separately (length excludes type/CRC).
    def chunk(kind,data):return struct.pack('>I',len(data))+kind+data+struct.pack('>I',zlib.crc32(kind+data))
    hugepng=pngdata[:8]+chunk(b'IHDR',huge)+pngdata[33:]
    # FLAC PICTURE block declares absurd dimensions. Decoder must reject artwork before allocation.
    data=(FIX/'native.flac').read_bytes(); at=4; blocks=[]
    while True:
        flag=data[at];length=int.from_bytes(data[at+1:at+4],'big');blocks.append((flag&127,data[at+4:at+4+length]));at+=4+length
        if flag&128:break
    picture=struct.pack('>II',3,9)+b'image/png'+struct.pack('>I',0)+struct.pack('>IIIII',100000,100000,24,0,len(hugepng))+hugepng
    blocks.append((6,picture)); encoded=b'fLaC'
    for index,(kind,payload) in enumerate(blocks):encoded+=bytes([kind|(128 if index==len(blocks)-1 else 0)])+len(payload).to_bytes(3,'big')+payload
    (FIX/'oversized-art.flac').write_bytes(encoded+data[at:])
    report={'generator':'original Python sine signals; independent test encoder','encoder':subprocess.check_output([encoder,'-version'],text=True).splitlines()[0],
        'required':[name for name,_ in matrix[:17]],'extended':[name for name,_ in matrix[17:]],
        'files':{p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(FIX.iterdir()) if p.is_file()}}
    (FIX/'manifest.json').write_text(json.dumps(report,indent=2)+'\n')
    print('Generated',len(report['files']),'fixtures at',FIX)

if __name__=='__main__':main()
