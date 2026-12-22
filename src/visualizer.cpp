// SPDX-License-Identifier: Apache-2.0
#include "visualizer.h"
#include <cmath>
#include <numbers>
namespace gene {
static double noise(int i, quint32 seed) {
  quint32 n = quint32(i) * 1664525u + seed * 1013904223u;
  n ^= n >> 13;
  n *= 1274126177u;
  return double(n % 100000) / 100000;
}
QImage renderScene(QSize size, double seconds, const SceneConfig &c,
                   double energy, bool ambient, std::array<float, 3> features) {
  size = size.boundedTo(QSize(1920, 1080));
  QImage image(size, QImage::Format_ARGB32_Premultiplied);
  image.fill(QColor(5, 12, 24));
  QPainter p(&image);
  p.setRenderHint(QPainter::Antialiasing);
  double t = seconds * c.speed * (c.reduced ? 0.12 : 1),
         pulse = ambient ? 0.4 + 0.25 * sin(t * 0.7)
                         : std::clamp(energy * 6, 0.0, 1.0);
  double bass =
      ambient ? pulse
              : std::clamp(std::max(double(features[0]) * 12, pulse * .25), 0.0,
                           1.0);
  double treble =
      ambient ? pulse
              : std::clamp(std::max(double(features[1]) * 30, pulse * .15), 0.0,
                           1.0);
  double beat =
      ambient ? pulse : std::clamp(double(features[2]) * 30, 0.0, 1.0);
  int w = size.width(), h = size.height();
  QColor primary = c.palette == 0   ? QColor(39, 205, 151)
                   : c.palette == 1 ? QColor(133, 111, 240)
                                    : QColor(234, 148, 72);
  QColor gold(236, 198, 112);
  if (c.scene == 0) {
    for (int layer = 0; layer < 9; ++layer) {
      QPainterPath path;
      for (int x = 0; x <= w; x += 8) {
        double y =
            h * (0.3 + layer * .035) +
            sin(x * .004 + t * .35 + layer * .18) * h * (.06 + bass * .1) +
            sin(x * .009 - t * .2) * h * .05;
        if (x == 0)
          path.moveTo(x, y);
        else
          path.lineTo(x, y);
      }
      QColor color = layer % 3 ? primary : gold;
      color.setAlphaF(std::clamp(c.intensity * (.08 + layer * .025), 0.0, 1.0));
      p.setPen(QPen(color, 20 + layer * 5));
      p.drawPath(path);
    }
    for (int i = 0; i < 80; ++i) {
      double x = noise(i, c.seed) * w,
             y = fmod(noise(i + 100, c.seed) * h +
                          t * (5 + noise(i + 200, c.seed) * 10),
                      h);
      p.setPen(Qt::NoPen);
      p.setBrush(QColor(238, 213, 150,
                        int(50 + 100 * noise(i + 400, c.seed) * treble)));
      p.drawEllipse(QPointF(x, y), 1.2, 1.2);
    }
  } else if (c.scene == 1) {
    p.translate(w / 2, h / 2);
    for (int layer = 0; layer < 2; ++layer) {
      p.save();
      p.rotate(t * (layer ? 6 : -8));
      for (int i = 0; i < 12; ++i) {
        p.rotate(30);
        for (int ring = 0; ring < 5; ++ring) {
          double radius = (ring + 1) * std::min(w, h) * .075 *
                          (.8 + .25 * pulse + .3 * beat);
          QPolygonF poly;
          poly << QPointF(0, radius * .3) << QPointF(radius * .3, radius)
               << QPointF(0, radius * 1.3) << QPointF(-radius * .3, radius);
          QColor color = QColor::fromHsv(
              (primary.hue() + i * 12 + ring * 24 + layer * 80) % 360, 160, 220,
              int(c.intensity * 115));
          p.setBrush(color);
          p.setPen(QPen(QColor(230, 224, 209, 80), 1));
          p.drawPolygon(poly);
        }
      }
      p.restore();
    }
  } else {
    QLinearGradient sky(0, 0, 0, h);
    sky.setColorAt(0, QColor(8, 12, 35));
    sky.setColorAt(1, QColor(30, 51, 53));
    p.fillRect(image.rect(), sky);
    p.setPen(QPen(QColor(7, 21, 27), 12));
    for (int i = 0; i < 14; ++i) {
      double x = noise(i, c.seed) * w;
      p.drawLine(QPointF(x, h), QPointF(x + sin(i) * 40, h * .3));
      p.drawLine(QPointF(x, h * .6), QPointF(x - 40, h * .4));
    }
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 110; ++i) {
      double x = fmod(noise(i, c.seed) * w + sin(t * .2 + i) * 60 + w, w),
             y = h * (.3 + .65 * noise(i + 100, c.seed)) + cos(t * .4 + i) * 25,
             glow = .25 + .75 * pow(sin(t * .6 + i), 2);
      if (!ambient)
        glow *= .3 + pulse;
      if (!ambient) {
        p.setPen(QPen(
            QColor(150, 210, 150, int(80 * std::min(1.0, pulse + beat))), 1.5));
        p.drawLine(QPointF(x, y), QPointF(x - 20 * pulse, y + 8 * beat));
        p.setPen(Qt::NoPen);
      }
      double r = (2 + glow * 5) * c.intensity;
      QRadialGradient g(QPointF(x, y), r * 5);
      QColor col = primary;
      col.setAlphaF(std::clamp(glow * .7, 0.0, 1.0));
      g.setColorAt(0, gold);
      g.setColorAt(.2, col);
      col.setAlpha(0);
      g.setColorAt(1, col);
      p.setBrush(g);
      p.drawEllipse(QPointF(x, y), r * 5, r * 5);
    }
  }
  return image;
}
Visualizer::Visualizer(AudioEngine &a, bool ambient, QWidget *parent,
                       Library *library)
    : QWidget(parent, Qt::Window), audio(a), independent(ambient) {
  setAttribute(Qt::WA_DeleteOnClose);
  setWindowTitle(ambient ? "Ambient · Gene’s Jukebox"
                         : "Music Responsive · Gene’s Jukebox");
  resize(1000, 650);
  auto layout = new QVBoxLayout(this);
  controls = new QWidget;
  auto bar = new QHBoxLayout(controls);
  auto scene = new QComboBox;
  scene->addItems({"Aurora", "Kaleidoscope", "Fireflies"});
  bar->addWidget(scene);
  auto palette = new QComboBox;
  palette->addItems({"Emerald & gold", "Violet", "Ember"});
  bar->addWidget(palette);
  auto speed = new QDoubleSpinBox;
  speed->setRange(.1, 3);
  speed->setValue(1);
  speed->setPrefix("Speed ");
  bar->addWidget(speed);
  auto intensity = new QDoubleSpinBox;
  intensity->setRange(.1, 1);
  intensity->setSingleStep(.1);
  intensity->setValue(.7);
  intensity->setPrefix("Intensity ");
  bar->addWidget(intensity);
  auto reduced = new QCheckBox("Reduced motion");
  bar->addWidget(reduced);
  auto screen = new QComboBox;
  for (auto s : QGuiApplication::screens())
    screen->addItem(s->name());
  bar->addWidget(screen);
  auto full = new QPushButton("Full Screen");
  bar->addWidget(full);
  layout->addWidget(controls);
  if (library) {
    auto favorites = new QWidget;
    auto row = new QHBoxLayout(favorites);
    auto presets = new QComboBox;
    presets->addItem("Favorite presets");
    auto saved = library->setting("visualPresets").toObject();
    for (auto it = saved.begin(); it != saved.end(); ++it)
      presets->addItem(it.key());
    auto save = new QPushButton("Save Favorite…");
    auto remove = new QPushButton("Remove Favorite");
    row->addWidget(presets);
    row->addWidget(save);
    row->addWidget(remove);
    row->addStretch();
    layout->addWidget(favorites);
    connect(save, &QPushButton::clicked, this, [=, this] {
      bool ok = false;
      auto name = QInputDialog::getText(this, "Save Visual Favorite", "Name",
                                        QLineEdit::Normal, {}, &ok)
                      .trimmed();
      if (!ok || name.isEmpty())
        return;
      auto values = library->setting("visualPresets").toObject();
      values[name] = QJsonObject{{"scene", config.scene},
                                 {"palette", config.palette},
                                 {"speed", config.speed},
                                 {"intensity", config.intensity},
                                 {"reduced", config.reduced}};
      library->setSetting("visualPresets", values);
      if (presets->findText(name) < 0)
        presets->addItem(name);
      presets->setCurrentText(name);
    });
    connect(presets, &QComboBox::currentIndexChanged, this,
            [=, this](int index) {
              if (index <= 0)
                return;
              auto value = library->setting("visualPresets")
                               .toObject()[presets->currentText()]
                               .toObject();
              scene->setCurrentIndex(value["scene"].toInt());
              palette->setCurrentIndex(value["palette"].toInt());
              speed->setValue(value["speed"].toDouble(1));
              intensity->setValue(value["intensity"].toDouble(.7));
              reduced->setChecked(value["reduced"].toBool());
            });
    connect(remove, &QPushButton::clicked, this, [=] {
      if (presets->currentIndex() <= 0)
        return;
      auto values = library->setting("visualPresets").toObject();
      values.remove(presets->currentText());
      library->setSetting("visualPresets", values);
      presets->removeItem(presets->currentIndex());
    });
  }
  layout->addStretch();
  connect(scene, &QComboBox::currentIndexChanged, this,
          [=, this](int n) { config.scene = n; });
  connect(palette, &QComboBox::currentIndexChanged, this,
          [=, this](int n) { config.palette = n; });
  connect(speed, &QDoubleSpinBox::valueChanged, this,
          [=, this](double n) { config.speed = n; });
  connect(intensity, &QDoubleSpinBox::valueChanged, this,
          [=, this](double n) { config.intensity = n; });
  connect(reduced, &QCheckBox::toggled, this,
          [=, this](bool n) { config.reduced = n; });
  connect(full, &QPushButton::clicked, this, [=, this] {
    auto screens = QGuiApplication::screens();
    if (screen->currentIndex() < screens.size())
      setScreen(screens[screen->currentIndex()]);
    isFullScreen() ? showNormal() : showFullScreen();
  });
  connect(&timer, &QTimer::timeout, this, [this] {
    if (!independent && !audio.playing()) {
      close();
      return;
    }
    update();
  });
  clock.start();
  timer.start(33);
}
void Visualizer::paintEvent(QPaintEvent *) {
  QPainter p(this);
  p.drawImage(rect(), renderScene(size(), clock.elapsed() / 1000.0, config,
                                  independent ? 0 : audio.energy(), independent,
                                  independent ? std::array<float, 3>{}
                                              : audio.visualFeatures()));
}
void Visualizer::keyPressEvent(QKeyEvent *e) {
  if (e->key() == Qt::Key_Escape)
    close();
  else
    QWidget::keyPressEvent(e);
}
} // namespace gene
