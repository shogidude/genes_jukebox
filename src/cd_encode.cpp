// SPDX-License-Identifier: Apache-2.0
#include "cd_encode.h"
#include <lame/lame.h>
#include <vorbis/vorbisenc.h>
#include <cerrno>
#include <unistd.h>

namespace gene {
namespace {
void writeAll(int fd, const void *data, size_t size) {
  auto p = static_cast<const char *>(data);
  while (size) {
    auto n = ::write(fd,p,size);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) throw Error("Cannot write the ripped track. Check free space and the output drive.");
    size -= size_t(n); p += n;
  }
}
class Encoder {
public:
  virtual ~Encoder() = default;
  virtual void samples(const QVector<short> &) = 0;
  virtual void finish() = 0;
};
class Mp3Encoder : public Encoder {
public:
  Mp3Encoder(int descriptor, int quality, qint64 frames, const QJsonObject &tags) : fd(descriptor) {
    lame = lame_init();
    if (!lame) throw Error("Cannot initialize the MP3 encoder.");
    try {
      int q[] = {0,2,4,6};
      if (lame_set_in_samplerate(lame,CdRate) || lame_set_out_samplerate(lame,CdRate) ||
          lame_set_num_channels(lame,2) || lame_set_num_samples(lame,static_cast<unsigned long>(frames)) ||
          lame_set_VBR(lame,vbr_default) || lame_set_VBR_quality(lame,float(q[quality])) ||
          lame_set_bWriteVbrTag(lame,1)) throw Error("Cannot configure the MP3 encoder.");
      lame_set_write_id3tag_automatic(lame,0);
      id3tag_init(lame); id3tag_v2_only(lame);
      auto tag = [&](const char *name, const QString &value) {
        if (value.isEmpty()) return;
        auto utf16 = QString(QChar(0xfeff))+value;
        if (id3tag_set_textinfo_utf16(lame,name,reinterpret_cast<const unsigned short *>(utf16.utf16())))
          throw Error("Cannot encode MP3 metadata.");
      };
      tag("TIT2",tags["title"].toString()); tag("TPE1",tags["artist"].toString());
      tag("TPE2",tags["albumArtist"].toString()); tag("TALB",tags["album"].toString());
      tag("TCON",tags["genre"].toString()); tag("TYER",tags["year"].toString());
      auto number = QString("%1/%2").arg(tags["number"].toInt()).arg(tags["total"].toInt()).toLatin1();
      if (id3tag_set_track(lame,number.constData()) || lame_init_params(lame) < 0)
        throw Error("Cannot initialize MP3 encoding parameters.");
      auto length = lame_get_id3v2_tag(lame,nullptr,0);
      if (length > 65536) throw Error("MP3 metadata exceeds the limit.");
      QByteArray header(int(length),0);
      if (lame_get_id3v2_tag(lame,reinterpret_cast<unsigned char *>(header.data()),length) != length)
        throw Error("Cannot write MP3 metadata.");
      writeAll(fd,header.constData(),size_t(header.size()));
      audioOffset = lseek(fd,0,SEEK_CUR);
      if (audioOffset < 0) throw Error("Cannot prepare the MP3 duration header.");
    } catch (...) { lame_close(lame); lame = nullptr; throw; }
  }
  ~Mp3Encoder() override { if (lame) lame_close(lame); }
  void samples(const QVector<short> &pcm) override {
    QByteArray buffer(pcm.size()*2+16384,0);
    int size = lame_encode_buffer_interleaved(lame,const_cast<short *>(pcm.constData()),int(pcm.size()/2),
                                             reinterpret_cast<unsigned char *>(buffer.data()),int(buffer.size()));
    if (size < 0) throw Error("MP3 encoding failed.");
    writeAll(fd,buffer.constData(),size_t(size));
  }
  void finish() override {
    QByteArray buffer(16384,0);
    int size = lame_encode_flush(lame,reinterpret_cast<unsigned char *>(buffer.data()),int(buffer.size()));
    if (size < 0) throw Error("Cannot finish the MP3 stream.");
    writeAll(fd,buffer.constData(),size_t(size));
    auto headerSize = lame_get_lametag_frame(lame,reinterpret_cast<unsigned char *>(buffer.data()),size_t(buffer.size()));
    if (!headerSize || headerSize > size_t(buffer.size()) || lseek(fd,audioOffset,SEEK_SET) != audioOffset)
      throw Error("Cannot finalize MP3 timing information.");
    writeAll(fd,buffer.constData(),headerSize);
  }
private:
  lame_t lame = nullptr; int fd; off_t audioOffset = 0;
};
class VorbisEncoder : public Encoder {
public:
  VorbisEncoder(int descriptor,int quality,const QJsonObject &tags) : fd(descriptor) {
    vorbis_info_init(&info); vorbis_comment_init(&comment);
    try {
      float q[] = {.8f,.6f,.4f,.2f};
      if (vorbis_encode_init_vbr(&info,2,CdRate,q[quality])) throw Error("Cannot initialize the Ogg Vorbis encoder.");
      for (auto pair : {qMakePair("TITLE","title"),qMakePair("ARTIST","artist"),qMakePair("ALBUMARTIST","albumArtist"),
                        qMakePair("ALBUM","album"),qMakePair("GENRE","genre"),qMakePair("DATE","year")}) {
        auto value = tags[pair.second].toString().toUtf8();
        if (!value.isEmpty()) vorbis_comment_add_tag(&comment,pair.first,value.constData());
      }
      auto number = QString::number(tags["number"].toInt()).toLatin1();
      auto total = QString::number(tags["total"].toInt()).toLatin1();
      vorbis_comment_add_tag(&comment,"TRACKNUMBER",number.constData());
      vorbis_comment_add_tag(&comment,"TRACKTOTAL",total.constData());
      if (vorbis_analysis_init(&dsp,&info)) throw Error("Cannot initialize Vorbis analysis.");
      dspReady = true;
      if (vorbis_block_init(&dsp,&block)) throw Error("Cannot initialize Vorbis blocks.");
      blockReady = true;
      if (ogg_stream_init(&stream,int(QRandomGenerator::global()->generate()))) throw Error("Cannot initialize the Ogg stream.");
      streamReady = true;
      ogg_packet header{},comments{},codebook{};
      if (vorbis_analysis_headerout(&dsp,&comment,&header,&comments,&codebook)) throw Error("Cannot create Vorbis metadata.");
      for (auto packet : {&header,&comments,&codebook})
        if (ogg_stream_packetin(&stream,packet)) throw Error("Cannot write Ogg headers.");
      ogg_page page{};
      while (ogg_stream_flush(&stream,&page)) writePage(page);
    } catch (...) { clear(); throw; }
  }
  ~VorbisEncoder() override { clear(); }
  void samples(const QVector<short> &pcm) override {
    int frames = int(pcm.size()/2);
    auto buffer = vorbis_analysis_buffer(&dsp,frames);
    if (!buffer) throw Error("Cannot allocate a Vorbis audio block.");
    for (int i = 0; i < frames; ++i) {
      buffer[0][i] = pcm[i*2]/32768.f; buffer[1][i] = pcm[i*2+1]/32768.f;
    }
    if (vorbis_analysis_wrote(&dsp,frames)) throw Error("Cannot encode Vorbis audio.");
    drain();
  }
  void finish() override {
    if (vorbis_analysis_wrote(&dsp,0)) throw Error("Cannot finish Vorbis audio.");
    drain();
    ogg_page page{};
    while (ogg_stream_flush(&stream,&page)) writePage(page);
    if (!ended) throw Error("The Ogg stream did not finish correctly.");
  }
private:
  int fd; vorbis_info info{}; vorbis_comment comment{}; vorbis_dsp_state dsp{};
  vorbis_block block{}; ogg_stream_state stream{};
  bool dspReady=false,blockReady=false,streamReady=false,ended=false;
  void clear() {
    if (streamReady) ogg_stream_clear(&stream);
    if (blockReady) vorbis_block_clear(&block);
    if (dspReady) vorbis_dsp_clear(&dsp);
    vorbis_comment_clear(&comment); vorbis_info_clear(&info);
    streamReady=blockReady=dspReady=false;
  }
  void writePage(ogg_page &page) {
    writeAll(fd,page.header,size_t(page.header_len)); writeAll(fd,page.body,size_t(page.body_len));
    ended |= ogg_page_eos(&page) != 0;
  }
  void drain() {
    while (vorbis_analysis_blockout(&dsp,&block) == 1) {
      if (vorbis_analysis(&block,nullptr) || vorbis_bitrate_addblock(&block)) throw Error("Vorbis analysis failed.");
      ogg_packet packet{};
      while (vorbis_bitrate_flushpacket(&dsp,&packet)) {
        if (ogg_stream_packetin(&stream,&packet)) throw Error("Ogg packet encoding failed.");
        ogg_page page{};
        while (ogg_stream_pageout(&stream,&page)) writePage(page);
      }
    }
  }
};
} // namespace
void encodeCdTrack(CdReader &reader,const CdTrack &track,const QJsonObject &tags,
                   const QString &format,int quality,int output,const std::function<void(int)> &progress) {
  std::unique_ptr<Encoder> encoder;
  if (format == "mp3") encoder = std::make_unique<Mp3Encoder>(output,quality,qint64(track.sectors)*CdSectorFrames,tags);
  else encoder = std::make_unique<VorbisEncoder>(output,quality,tags);
  QElapsedTimer clock; clock.start();
  for (int done = 0; done < track.sectors;) {
    int count = qMin(16,track.sectors-done); QByteArray bytes;
    for (int attempt = 0;; ++attempt) {
      try {
        bytes = reader.read(track.first+done,count);
        if (bytes.size() != count*CdSectorBytes) throw Error("The drive returned incomplete audio data.");
        break;
      } catch (const std::exception &) { if (attempt == 2) throw; }
    }
    QVector<short> pcm(bytes.size()/2);
    auto *data = reinterpret_cast<const uchar *>(bytes.constData());
    for (qsizetype i = 0; i < pcm.size(); ++i) pcm[i] = qFromLittleEndian<qint16>(data+i*2);
    encoder->samples(pcm); done += count;
    if (clock.elapsed() > 150 || done == track.sectors) { progress(done); clock.restart(); }
  }
  encoder->finish();
}
} // namespace gene
