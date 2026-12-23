// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "audio.h"
#include "library.h"
#include <QtWidgets>
namespace gene {
struct SceneConfig {
  int scene = 3, palette = 0; // IDs 0–2 are kept for existing favorites.
  double speed = 1, intensity = 0.7;
  bool reduced = false;
  bool journey = true;
  quint32 seed = 512;
  QJsonObject json() const;
  static SceneConfig fromJson(const QJsonObject &);
};
QString sceneName(int);
QStringList scenePalettes(int);
QImage renderScene(QSize, double, const SceneConfig &, double energy,
                   bool ambient, std::array<float, 3> features = {});
class Visualizer : public QWidget {
  Q_OBJECT
public:
  Visualizer(AudioEngine &, bool ambient, QWidget *parent = nullptr,
             Library *library = nullptr);
  bool ambient() const { return independent; }
  SceneConfig configuration() const { return config; }
  QImage currentFrame() const;
  double lastFrameMilliseconds() const { return frameMs; }

protected:
  void keyPressEvent(QKeyEvent *) override;
  bool eventFilter(QObject *, QEvent *) override;
  void closeEvent(QCloseEvent *) override;
  void changeEvent(QEvent *) override;

private:
  AudioEngine &audio;
  bool independent;
  QElapsedTimer clock;
  QTimer timer;
  SceneConfig config;
  QWidget *controls = nullptr, *canvas = nullptr;
  QPushButton *reveal = nullptr;
  Library *library;
  std::array<float, 3> smoothed{};
  double smoothedEnergy = 0, lastTick = 0, animationTime = 0, frameMs = 0;
  int renderLimit = 1280, slowFrames = 0;
  void drawFrame();
  void persist();
  void toggleFullScreen();
  void showControls(bool);
  void fitControls();
};
} // namespace gene
