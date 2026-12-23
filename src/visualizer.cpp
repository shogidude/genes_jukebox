// SPDX-License-Identifier: Apache-2.0
#include "visualizer.h"
#include "wraplayout.h"
#include <cmath>

namespace gene {
namespace {
class SceneCanvas : public QWidget {
public:
  QImage frame;
  explicit SceneCanvas(QWidget *parent) : QWidget(parent) {
    setObjectName("visualCanvas");
    setMinimumSize(240, 180);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setAttribute(Qt::WA_OpaquePaintEvent);
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.fillRect(rect(), QColor("#070b16"));
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (!frame.isNull())
      p.drawImage(rect(), frame);
  }
};
} // namespace
Visualizer::Visualizer(AudioEngine &a, bool ambient, QWidget *parent,
                       Library *db)
    : QWidget(parent, Qt::Window), audio(a), independent(ambient), library(db) {
  setAttribute(Qt::WA_DeleteOnClose);
  setWindowTitle(ambient ? "Ambient · Gene’s Jukebox"
                         : "Music Responsive · Gene’s Jukebox");
  setObjectName("visualizerWindow");
  resize(1120, 780);
  if (library) {
    const auto saved =
        library->setting(independent ? "ambientScene" : "reactiveScene")
            .toObject();
    if (!saved.isEmpty())
      config = SceneConfig::fromJson(saved);
    else
      config.seed = QRandomGenerator::global()->generate();
  }
  setStyleSheet(
      "#visualizerWindow { background:#090e1c; color:#e9edf8; }"
      "#visualControls { background:#131c2e; color:#e9edf8; }"
      "#visualControls QLabel, #visualControls QCheckBox { color:#d5def1; }"
      "#visualControls QComboBox, #visualControls QDoubleSpinBox, "
      "#visualControls QPushButton, #visualReveal { color:#e9edf8; "
      "background:#243149; "
      "border:1px solid #435271; border-radius:5px; padding:5px 8px; }"
      "#visualControls QPushButton:disabled { color:#79869c; }"
      "#visualControls QComboBox QAbstractItemView { color:#e9edf8; "
      "background:#243149; selection-background-color:#416b9d; }"
      "#visualControls QCheckBox { spacing:6px; }"
      "#visualControls QCheckBox::indicator:unchecked { background:#293955; "
      "border:1px solid #8b9fbc; border-radius:3px; }");
  auto layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  canvas = new SceneCanvas(this);
  canvas->installEventFilter(this);
  layout->addWidget(canvas, 1);
  reveal = new QPushButton("Controls · H", canvas);
  reveal->setObjectName("visualReveal");
  reveal->setToolTip(
      "Show or hide controls (H). F toggles fullscreen; Escape returns.");
  reveal->adjustSize();
  connect(reveal, &QPushButton::clicked, this,
          [this] { showControls(controls->isHidden()); });
  controls = new QWidget(this);
  controls->setObjectName("visualControls");
  auto footer = new QVBoxLayout(controls);
  footer->setContentsMargins(12, 8, 12, 8);
  footer->setSpacing(0);
  auto title = new QLabel(independent ? "AMBIENT  ·  Independent motion"
                                      : "MUSIC RESPONSIVE  ·  Local audio");
  title->setObjectName("visualMode");
  footer->addWidget(title);
  auto options = new QWidget;
  auto bar = new WrapLayout(options);
  bar->setContentsMargins(0, 8, 0, 8);
  footer->addWidget(options);
  auto scene = new QComboBox;
  scene->setObjectName("visualScene");
  scene->setAccessibleName("Visual scene");
  for (int id : {3, 4, 5, 0, 1, 2})
    scene->addItem(sceneName(id), id);
  scene->setCurrentIndex(scene->findData(config.scene));
  bar->addWidget(scene);
  auto palette = new QComboBox;
  palette->setObjectName("visualPalette");
  palette->setAccessibleName("Scene palette");
  palette->addItems(scenePalettes(config.scene));
  palette->setCurrentIndex(config.palette);
  bar->addWidget(palette);
  auto mood = new QComboBox;
  mood->setObjectName("visualMood");
  mood->setAccessibleName("Intensity preset");
  mood->addItems({"Calm", "Balanced", "Dramatic", "Custom intensity"});
  bar->addWidget(mood);
  auto speed = new QDoubleSpinBox;
  speed->setObjectName("visualSpeed");
  speed->setAccessibleName("Animation speed");
  speed->setRange(.1, 3);
  speed->setSingleStep(.1);
  speed->setValue(config.speed);
  speed->setPrefix("Speed ");
  bar->addWidget(speed);
  auto intensity = new QDoubleSpinBox;
  intensity->setObjectName("visualIntensity");
  intensity->setAccessibleName("Visual intensity");
  intensity->setRange(.1, 1);
  intensity->setSingleStep(.05);
  intensity->setValue(config.intensity);
  intensity->setPrefix("Intensity ");
  bar->addWidget(intensity);
  auto journey = new QCheckBox("Color journey");
  journey->setObjectName("visualJourney");
  journey->setChecked(config.journey);
  journey->setToolTip(
      "Slowly evolve the chosen palette. Turn off to keep its colors fixed.");
  bar->addWidget(journey);
  auto reduced = new QCheckBox("Reduced motion");
  reduced->setObjectName("visualReduced");
  reduced->setChecked(config.reduced);
  bar->addWidget(reduced);
  auto screen = new QComboBox;
  screen->setObjectName("visualScreen");
  screen->setAccessibleName("Display");
  bar->addWidget(screen);
  auto refreshScreens = [this, screen] {
    const QSignalBlocker blocked(screen);
    QScreen *selected = screen->currentData().value<QScreen *>();
    screen->clear();
    int index = 0;
    for (auto s : QGuiApplication::screens()) {
      screen->addItem(QString("Display %1 · %2").arg(++index).arg(s->name()),
                      QVariant::fromValue(s));
      if (s == selected || (!selected && s == this->screen()))
        screen->setCurrentIndex(index - 1);
    }
  };
  refreshScreens();
  connect(qApp, &QGuiApplication::screenAdded, this,
          [refreshScreens](QScreen *) { refreshScreens(); });
  connect(qApp, &QGuiApplication::screenRemoved, this,
          [this, refreshScreens](QScreen *) {
            refreshScreens();
            if (!isFullScreen() && this->screen()) {
              const auto area = this->screen()->availableGeometry();
              if (!area.intersects(frameGeometry()))
                move(area.topLeft() + QPoint(30, 30));
            }
          });
  auto full = new QPushButton("Full Screen · F");
  full->setObjectName("visualFullscreen");
  bar->addWidget(full);
  connect(full, &QPushButton::clicked, this, [this] { toggleFullScreen(); });
  connect(screen, &QComboBox::currentIndexChanged, this, [this, screen](int) {
    auto selected = screen->currentData().value<QScreen *>();
    if (!selected || !QGuiApplication::screens().contains(selected))
      return;
    setScreen(selected);
    if (!isFullScreen())
      move(selected->availableGeometry().topLeft() + QPoint(30, 30));
  });
  auto updateMood = [=, this] {
    int preset = std::abs(config.intensity - .35) < .001  ? 0
                 : std::abs(config.intensity - .7) < .001 ? 1
                 : std::abs(config.intensity - 1) < .001  ? 2
                                                          : 3;
    const QSignalBlocker block(mood);
    mood->setCurrentIndex(preset);
  };
  updateMood();
  auto changed = [this] {
    persist();
    drawFrame();
  };
  connect(scene, &QComboBox::currentIndexChanged, this, [=, this](int) {
    config.scene = scene->currentData().toInt();
    config.palette = 0;
    {
      QSignalBlocker block(palette);
      palette->clear();
      palette->addItems(scenePalettes(config.scene));
      palette->setCurrentIndex(0);
    }
    fitControls();
    changed();
  });
  connect(palette, &QComboBox::currentIndexChanged, this, [=, this](int n) {
    config.palette = n;
    changed();
  });
  connect(speed, &QDoubleSpinBox::valueChanged, this, [=, this](double n) {
    config.speed = n;
    changed();
  });
  connect(intensity, &QDoubleSpinBox::valueChanged, this, [=, this](double n) {
    config.intensity = n;
    updateMood();
    changed();
  });
  connect(mood, &QComboBox::currentIndexChanged, this, [intensity](int n) {
    if (n < 3)
      intensity->setValue(std::array<double, 3>{.35, .7, 1}[size_t(n)]);
  });
  connect(journey, &QCheckBox::toggled, this, [=, this](bool n) {
    config.journey = n;
    changed();
  });
  connect(reduced, &QCheckBox::toggled, this, [=, this](bool n) {
    config.reduced = n;
    timer.setInterval(n ? 67 : 33);
    changed();
  });
  if (library) {
    auto favorites = new QWidget;
    auto row = new WrapLayout(favorites);
    row->setContentsMargins(0, 2, 0, 6);
    auto presets = new QComboBox;
    presets->setObjectName("visualFavorites");
    presets->setAccessibleName("Favorite visual presets");
    presets->addItem("Favorite presets");
    presets->addItems(alphabeticallySorted(
        library->setting("visualPresets").toObject().keys()));
    auto save = new QPushButton("Save Favorite…");
    save->setObjectName("saveVisualFavorite");
    auto remove = new QPushButton("Remove Favorite");
    remove->setObjectName("removeVisualFavorite");
    save->setEnabled(!library->readOnly());
    remove->setEnabled(false);
    row->addWidget(presets);
    row->addWidget(save);
    row->addWidget(remove);
    footer->addWidget(favorites);
    connect(presets, &QComboBox::currentIndexChanged, this, [=, this](int n) {
      remove->setEnabled(n > 0 && !library->readOnly());
      if (n <= 0)
        return;
      config = SceneConfig::fromJson(library->setting("visualPresets")
                                         .toObject()
                                         .value(presets->currentText())
                                         .toObject());
      const QSignalBlocker a(scene), b(palette), c(speed), d(intensity),
          e(journey), f(reduced);
      scene->setCurrentIndex(scene->findData(config.scene));
      palette->clear();
      palette->addItems(scenePalettes(config.scene));
      palette->setCurrentIndex(config.palette);
      speed->setValue(config.speed);
      intensity->setValue(config.intensity);
      journey->setChecked(config.journey);
      reduced->setChecked(config.reduced);
      fitControls();
      timer.setInterval(config.reduced ? 67 : 33);
      updateMood();
      changed();
    });
    connect(save, &QPushButton::clicked, this, [=, this] {
      bool ok = false;
      auto name = QInputDialog::getText(this, "Save Visual Favorite", "Name",
                                        QLineEdit::Normal, {}, &ok)
                      .trimmed();
      if (!ok || name.isEmpty())
        return;
      try {
        auto values = library->setting("visualPresets").toObject();
        values[name] = config.json();
        library->setSetting("visualPresets", values);
        if (presets->findText(name) < 0) {
          QSignalBlocker block(presets);
          int at = 1;
          while (at < presets->count() && alphabeticalKey(presets->itemText(
                                              at)) <= alphabeticalKey(name))
            ++at;
          presets->insertItem(at, name);
        }
        presets->setCurrentText(name);
      } catch (const std::exception &e) {
        QMessageBox::warning(this, "Cannot Save Favorite",
                             QString::fromUtf8(e.what()));
      }
    });
    connect(remove, &QPushButton::clicked, this, [=, this] {
      if (presets->currentIndex() <= 0)
        return;
      try {
        auto values = library->setting("visualPresets").toObject();
        values.remove(presets->currentText());
        library->setSetting("visualPresets", values);
        presets->removeItem(presets->currentIndex());
      } catch (const std::exception &e) {
        QMessageBox::warning(this, "Cannot Remove Favorite",
                             QString::fromUtf8(e.what()));
      }
    });
  }
  layout->addWidget(controls);
  auto hideShortcut = new QShortcut(QKeySequence("H"), this);
  connect(hideShortcut, &QShortcut::activated, this,
          [this] { showControls(controls->isHidden()); });
  auto fullShortcut = new QShortcut(QKeySequence("F"), this);
  connect(fullShortcut, &QShortcut::activated, this,
          [this] { toggleFullScreen(); });
  connect(&timer, &QTimer::timeout, this, [this] {
    if (!independent && !audio.playing()) {
      close();
      return;
    }
    drawFrame();
  });
  clock.start();
  timer.start(config.reduced ? 67 : 33);
  fitControls();
  showControls(true);
}
void Visualizer::fitControls() {
  if (!controls)
    return;
  // Stylesheet widgets do not consistently inherit later font changes on Cocoa.
  for (auto child : controls->findChildren<QWidget *>())
    child->setFont(font());
  reveal->setFont(font());
  for (auto combo : controls->findChildren<QComboBox *>()) {
    int width = 0;
    for (int i = 0; i < combo->count(); ++i)
      width = qMax(width,
                   combo->fontMetrics().horizontalAdvance(combo->itemText(i)));
    combo->setMinimumWidth(width + 48);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
  }
  for (auto box : controls->findChildren<QCheckBox *>()) {
    box->setMinimumWidth(box->fontMetrics().horizontalAdvance(box->text()) +
                         40);
    box->setMinimumHeight(qMax(26, box->fontMetrics().height() + 10));
  }
  controls->layout()->invalidate();
  layout()->invalidate();
  reveal->adjustSize();
}
void Visualizer::persist() {
  if (!library || library->readOnly())
    return;
  try {
    library->setSetting(independent ? "ambientScene" : "reactiveScene",
                        config.json());
  } catch (const std::exception &e) {
    controls->setToolTip("Could not remember these settings: " +
                         QString::fromUtf8(e.what()));
  }
}
QImage Visualizer::currentFrame() const {
  return static_cast<SceneCanvas *>(canvas)->frame;
}
void Visualizer::drawFrame() {
  if (!isVisible() || isMinimized())
    return;
  double seconds = clock.nsecsElapsed() / 1e9,
         dt = std::clamp(seconds - lastTick, 0., .1);
  // Integrate the animation clock so a speed/reduced-motion change cannot jump
  // to a completely different point in the scene or its palette journey.
  const double rate = config.speed * (config.reduced ? .12 : 1);
  animationTime += qMax(0., seconds - lastTick) * rate;
  lastTick = seconds;
  if (!independent) {
    auto smooth = [dt](double current, double target, double release) {
      double tau = target > current ? .075 : release;
      return current + (target - current) * (1 - std::exp(-dt / tau));
    };
    smoothedEnergy = smooth(smoothedEnergy, audio.energy(), .38);
    auto input = audio.visualFeatures();
    for (size_t i = 0; i < 3; ++i)
      smoothed[i] = float(smooth(smoothed[i], input[i], i == 2 ? .6 : .32));
  }
  auto size = canvas->size() * devicePixelRatioF();
  size.scale(QSize(renderLimit, renderLimit * 3 / 4), Qt::KeepAspectRatio);
  QElapsedTimer cost;
  cost.start();
  static_cast<SceneCanvas *>(canvas)->frame = renderScene(
      size, animationTime / rate, config, independent ? 0 : smoothedEnergy,
      independent, independent ? std::array<float, 3>{} : smoothed);
  frameMs = cost.nsecsElapsed() / 1e6;
  if (frameMs > 28) {
    if (++slowFrames >= 6) {
      renderLimit = qMax(640, renderLimit - 160);
      slowFrames = 0;
    }
  } else
    slowFrames = qMax(0, slowFrames - 1);
  canvas->update();
}
void Visualizer::showControls(bool visible) {
  controls->setVisible(visible);
  reveal->setText(visible ? "Hide controls · H" : "Controls · H");
  reveal->adjustSize();
  reveal->move(qMax(8, canvas->width() - reveal->width() - 14), 14);
  drawFrame();
}
void Visualizer::toggleFullScreen() {
  isFullScreen() ? showNormal() : showFullScreen();
}
void Visualizer::changeEvent(QEvent *event) {
  QWidget::changeEvent(event);
  if (event->type() == QEvent::WindowStateChange)
    showControls(!isFullScreen());
  if (event->type() == QEvent::FontChange && controls)
    fitControls();
}
bool Visualizer::eventFilter(QObject *target, QEvent *event) {
  if (target == canvas && event->type() == QEvent::Resize) {
    reveal->move(qMax(8, canvas->width() - reveal->width() - 14), 14);
    drawFrame();
  }
  if (target == canvas && event->type() == QEvent::MouseButtonDblClick) {
    toggleFullScreen();
    return true;
  }
  return QWidget::eventFilter(target, event);
}
void Visualizer::keyPressEvent(QKeyEvent *e) {
  if (e->key() == Qt::Key_Escape) {
    if (isFullScreen())
      showNormal();
    else
      close();
  } else if (e->key() == Qt::Key_H)
    showControls(controls->isHidden());
  else if (e->key() == Qt::Key_F)
    toggleFullScreen();
  else
    QWidget::keyPressEvent(e);
}
void Visualizer::closeEvent(QCloseEvent *event) {
  timer.stop();
  persist();
  QWidget::closeEvent(event);
}
} // namespace gene
