// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "audio.h"
#include "library.h"
#include <QtWidgets>
namespace gene {
struct SceneConfig {
  int scene = 0, palette = 0;
  double speed = 1, intensity = 0.7;
  bool reduced = false;
  quint32 seed = 512;
};
QImage renderScene(QSize, double, const SceneConfig &, double energy,
                   bool ambient, std::array<float, 3> features = {});
class Visualizer : public QWidget {
  Q_OBJECT
public:
  Visualizer(AudioEngine &, bool ambient, QWidget *parent = nullptr,
             Library *library = nullptr);
  bool ambient() const { return independent; }

protected:
  void paintEvent(QPaintEvent *) override;
  void keyPressEvent(QKeyEvent *) override;

private:
  AudioEngine &audio;
  bool independent;
  QElapsedTimer clock;
  QTimer timer;
  SceneConfig config;
  QWidget *controls;
};
} // namespace gene
