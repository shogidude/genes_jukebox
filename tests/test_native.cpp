// SPDX-License-Identifier: Apache-2.0
#include "audio.h"
#include <QCoreApplication>
#include <QThread>
#include <iostream>
using namespace gene;
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  QString directory =
      qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR);
  try {
    AudioEngine audio(false);
    if (audio.deviceLost())
      throw Error(audio.takeError());
    DspSettings settings;
    settings.volume = .06;
    audio.settings(settings, 0, 0);
    QJsonArray results;
    for (auto file :
         {"mp3-cbr.mp3", "mp3-vbr.mp3", "vorbis.ogg", "opus.opus",
          "native.flac", "ogg-flac.oga", "integer.wav", "float.wav", "pcm.aiff",
          "pcm.aifc", "aac.m4a", "adts.aac", "alac.m4a", "webm-opus.webm",
          "webm-vorbis.webm", "matroska-flac.mka", "matroska-opus.mka"}) {
      Decoder decoder(directory + "/" + file);
      audio.load({{file, decoder.metadata()}});
      QElapsedTimer timer;
      timer.start();
      while (audio.bufferedFrames() < 4096 && timer.elapsed() < 3000)
        QThread::msleep(2);
      if (audio.bufferedFrames() < 4096)
        throw Error("No buffered audio for native output.");
      audio.play();
      double peakEnergy = 0;
      bool paused = false, sought = false;
      while (audio.playing() && timer.elapsed() < 7000) {
        QCoreApplication::processEvents();
        audio.checkDevice();
        QThread::msleep(10);
        peakEnergy = std::max(peakEnergy, double(audio.energy()));
        if (audio.position() > .25 && !paused) {
          audio.pause();
          double position = audio.position();
          QThread::msleep(60);
          if (std::abs(audio.position() - position) > .03)
            throw Error("Native pause advanced position.");
          audio.play();
          paused = true;
        }
        if (audio.position() > .5 && !sought) {
          audio.seek(2);
          sought = true;
        }
      }
      auto error = audio.takeError();
      if (!error.isEmpty())
        throw Error(error);
      if (audio.playing() || peakEnergy < .0001 || audio.position() < 2.9)
        throw Error("Native output did not reach the expected signal and EOF.");
      results << QJsonObject{{"file", file},
                             {"position", audio.position()},
                             {"maxRms", peakEnergy},
                             {"pauseResumeSeek", true}};
    }
    QJsonObject report{{"platform", QSysInfo::prettyProductName()},
                       {"architecture", QSysInfo::currentCpuArchitecture()},
                       {"output", audio.outputDescription()},
                       {"nativeCallback", true},
                       {"underruns", qint64(audio.underruns())},
                       {"results", results}};
    std::cout << QJsonDocument(report).toJson().constData();
    return 0;
  } catch (const std::exception &e) {
    std::cerr << e.what() << std::endl;
    return 1;
  }
}
