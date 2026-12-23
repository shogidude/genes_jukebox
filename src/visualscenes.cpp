// SPDX-License-Identifier: Apache-2.0
#include "visualizer.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>
namespace gene {
static double noise(int i, quint32 seed) {
  quint32 n = quint32(i) * 1664525u + seed * 1013904223u;
  n ^= n >> 13;
  n *= 1274126177u;
  return double(n % 100000) / 100000;
}
namespace {
constexpr double pi = std::numbers::pi;
double bound(double n, double lo = 0, double hi = 1) {
  return std::isfinite(n) ? std::clamp(n, lo, hi) : lo;
}
QColor alpha(QColor c, double a) {
  c.setAlphaF(bound(a));
  return c;
}
QColor blend(QColor a, QColor b, double f) {
  f = bound(f);
  return QColor::fromRgbF(a.redF() * (1 - f) + b.redF() * f,
                          a.greenF() * (1 - f) + b.greenF() * f,
                          a.blueF() * (1 - f) + b.blueF() * f);
}
using Colors = std::array<QColor, 3>;
Colors colors(const SceneConfig &c, double t) {
  static const std::array<Colors, 9> all{
      {{QColor("#ff3479"), QColor("#ffb94d"), QColor("#7142ff")},
       {QColor("#16d8c5"), QColor("#226aff"), QColor("#ee75fa")},
       {QColor("#ffa12c"), QColor("#fa446b"), QColor("#d1ee97")},
       {QColor("#ff439d"), QColor("#32d9ff"), QColor("#ffb751")},
       {QColor("#7c4dff"), QColor("#00efce"), QColor("#f852d7")},
       {QColor("#e3a46d"), QColor("#84c8eb"), QColor("#ffe4ba")},
       {QColor("#67f7e2"), QColor("#7480ff"), QColor("#ff9ddb")},
       {QColor("#c675ff"), QColor("#4b95ff"), QColor("#ff4db3")},
       {QColor("#ffd083"), QColor("#ff6c59"), QColor("#fff6d1")}}};
  auto result = all[size_t(std::clamp(c.scene - 3, 0, 2) * 3 +
                           std::clamp(c.palette, 0, 2))];
  if (c.journey)
    for (auto &color : result) {
      double hue =
          color.hsvHueF() + .085 * sin(t * .035) + .025 * sin(t * .013);
      color = QColor::fromHsvF(hue - floor(hue), color.hsvSaturationF(),
                               color.valueF());
    }
  return result;
}
void glow(QPainter &p, QPointF center, double radius, QColor color,
          double strength) {
  QRadialGradient g(center, radius);
  g.setColorAt(0, alpha(color, strength));
  g.setColorAt(.35, alpha(color, strength * .36));
  g.setColorAt(1, alpha(color, 0));
  p.setPen(Qt::NoPen);
  p.setBrush(g);
  p.drawEllipse(center, radius, radius);
}
void stars(QPainter &p, int w, int h, const SceneConfig &c, double t,
           double high) {
  p.setPen(Qt::NoPen);
  for (int i = 0; i < 180; ++i) {
    auto x = noise(i + 831, c.seed) * w, y = noise(i + 1351, c.seed) * h;
    double a = .16 + .45 * noise(i + 1741, c.seed) + .12 * sin(t * .4 + i);
    p.setBrush(alpha(QColor(192, 214, 255), a));
    double r = .45 + noise(i + 2211, c.seed) * .65 + high * .3;
    p.drawEllipse(QPointF(x, y), r, r);
  }
}
QPainterPath pool(double cx, double cy, double rx, double ry, double phase,
                  double t, double bend, double inset = 1) {
  QPainterPath path;
  for (int j = 0; j <= 100; ++j) {
    double a = j * 2 * pi / 100;
    double r = 1 + .17 * sin(3 * a + t * .23 + phase) +
               .09 * cos(5 * a - t * .17 + phase * 2) +
               bend * .06 * sin(7 * a + t * .4);
    QPointF pt(cx + rx * r * inset * cos(a), cy + ry * r * inset * sin(a));
    if (!j)
      path.moveTo(pt);
    else
      path.lineTo(pt);
  }
  path.closeSubpath();
  return path;
}
void liquid(QPainter &p, int w, int h, const SceneConfig &c, double t,
            double bass, double high, double energy, const Colors &col) {
  p.scale(w / 1000.0, h / 700.0);
  QLinearGradient bg(0, 0, 1000, 700);
  bg.setColorAt(0, QColor("#110c29"));
  bg.setColorAt(.5, QColor("#180e32"));
  bg.setColorAt(1, QColor("#030e21"));
  p.fillRect(QRectF(0, 0, 1000, 700), bg);
  p.setCompositionMode(QPainter::CompositionMode_Screen);
  double power = .4 + c.intensity * .6;
  for (int i = 0; i < 9; ++i) {
    double phase = noise(i + 55, c.seed) * 2 * pi;
    double cx = 100 + noise(i + 17, c.seed) * 800 + sin(t * .13 + phase) * 75;
    double cy =
        60 + noise(i + 35, c.seed) * 580 + cos(t * .11 + phase * 2) * 60;
    double rx = (110 + noise(i + 91, c.seed) * 140) * (1 + bass * .14 * power);
    double ry = (90 + noise(i + 151, c.seed) * 125) * (1 + bass * .18 * power);
    QColor a = col[size_t(i % 3)], b = col[size_t((i + 1) % 3)];
    glow(p, QPointF(cx, cy), rx * 1.45, a, .10 * power);
    for (int layer = 0; layer < 5; ++layer) {
      double inset = 1 - layer * .135;
      auto path = pool(cx + layer * 8 * sin(t * .2 + phase),
                       cy + layer * 6 * cos(phase + t * .17), rx, ry,
                       phase + layer * .22, t, energy, inset);
      QLinearGradient g(cx - rx, cy - ry, cx + rx * .7, cy + ry);
      g.setColorAt(0, alpha(a, .07 * power));
      g.setColorAt(.44, alpha(b, (.15 + layer * .025) * power));
      g.setColorAt(.78, alpha(a, .40 * power));
      g.setColorAt(1, alpha(blend(b, QColor("#fff4cc"), .55), .13 * power));
      p.setBrush(g);
      p.setPen(QPen(alpha(blend(a, b, .45), (.28 - layer * .03) * power),
                    1.1 + energy * .8));
      p.drawPath(path);
      // A displaced, partial contour gives the pools a thin glassy rim.
      auto rim = path.toReversed();
      p.setBrush(Qt::NoBrush);
      p.setPen(QPen(alpha(blend(b, QColor("#fff6db"), .6), .13 * power), .65));
      p.drawPath(rim.translated(-2, -2));
    }
  }
  p.setPen(Qt::NoPen);
  for (int i = 0; i < 95; ++i) {
    double x = noise(i + 511, c.seed) * 1000 + sin(t * .2 + i) * 14;
    double y = fmod(noise(i + 624, c.seed) * 700 + 700 -
                        t * (1 + noise(i + 847, c.seed) * 3),
                    700);
    if (y < 0)
      y += 700;
    double radius = .6 + noise(i + 943, c.seed) * 2.6 * (.4 + high);
    p.setBrush(alpha(blend(col[size_t(i % 3)], QColor("#fff6de"), .6),
                     (.15 + high * .6) * power));
    p.drawEllipse(QPointF(x, y), radius, radius);
  }
}
void drive(QPainter &p, int w, int h, const SceneConfig &c, double t,
           double bass, double high, double beat, const Colors &col) {
  double horizon = h * .52, power = .35 + c.intensity * .65;
  QLinearGradient sky(0, 0, 0, horizon);
  sky.setColorAt(0, QColor("#050a20"));
  sky.setColorAt(.55, blend(QColor("#14102b"), col[0], .08));
  sky.setColorAt(1, blend(QColor("#190f34"), col[0], .43));
  p.fillRect(QRectF(0, 0, w, h), sky);
  stars(p, w, int(horizon), c, t, high);
  QPointF sun(w * .5, h * .34);
  double r = std::min(w * .13, h * .18);
  glow(p, sun, r * 2.6, col[0], .20);
  QLinearGradient disk(sun.x(), sun.y() - r, sun.x(), sun.y() + r);
  disk.setColorAt(0, blend(col[2], QColor("#fff1ba"), .35));
  disk.setColorAt(1, col[0]);
  p.setBrush(disk);
  p.setPen(Qt::NoPen);
  p.drawEllipse(sun, r, r);
  p.save();
  QPainterPath cut;
  cut.addEllipse(sun, r, r);
  p.setClipPath(cut);
  for (int i = 0; i < 9; ++i) {
    double y = sun.y() + r * (i * .135 - .10);
    p.fillRect(QRectF(sun.x() - r, y, r * 2, 2 + i * .7),
               alpha(QColor("#221039"), .95));
  }
  p.restore();
  // Different silhouette frequencies and parallax produce three terrain depths.
  for (int layer = 0; layer < 3; ++layer) {
    QPainterPath mountains;
    mountains.moveTo(0, horizon + layer * 10);
    for (int j = 0; j <= 100; ++j) {
      double x = j * w / 100.0;
      double shape = abs(sin(j * .21 + layer * 1.7) +
                         .45 * sin(j * .63 + layer) + .2 * sin(j * 1.31));
      double edge = pow(abs(x - w * .5) / (w * .5), .5);
      double y =
          horizon -
          (shape * .05 + .035) * h * (.2 + edge) * (1 + bass * .22 * power) +
          layer * 13;
      mountains.lineTo(x, y);
    }
    mountains.lineTo(w, horizon + 35);
    mountains.lineTo(0, horizon + 35);
    mountains.closeSubpath();
    p.setBrush(blend(QColor("#060b1b"), col[0], .22 - layer * .075));
    p.setPen(QPen(alpha(col[0], .35 - layer * .07), 1.2));
    p.drawPath(mountains);
  }
  QLinearGradient ground(0, horizon, 0, h);
  ground.setColorAt(0, QColor("#111025"));
  ground.setColorAt(1, QColor("#030913"));
  p.fillRect(QRectF(0, horizon + 10, w, h - horizon), ground);
  auto center = [&](double z) {
    return w * .5 + sin(t * .075 + z * 2.2) * w * .07 * z * z;
  };
  auto point = [&](double z, double side) {
    return QPointF(center(z) + side * (w * .012 + w * .53 * z * z),
                   horizon + (h - horizon) * z * z);
  };
  QPainterPath road;
  road.moveTo(point(0, -1));
  for (int j = 1; j <= 64; ++j)
    road.lineTo(point(j / 64., -1));
  for (int j = 64; j >= 0; --j)
    road.lineTo(point(j / 64., 1));
  road.closeSubpath();
  p.fillPath(road, QColor("#050819"));
  // Perspective grid on the ground, with a clear dark carriageway.
  p.setPen(QPen(alpha(col[0], .17 * power), 1));
  for (int i = -12; i <= 12; ++i)
    if (abs(i) > 1) {
      QPainterPath line;
      for (int j = 0; j <= 40; ++j) {
        auto pt = point(j / 40., i);
        if (j)
          line.lineTo(pt);
        else
          line.moveTo(pt);
      }
      p.drawPath(line);
    }
  double travel = t * .12;
  for (int i = 0; i < 26; ++i) {
    double z = fmod(i / 26. + travel, 1.0);
    auto a = point(z, -1), b = point(z, 1);
    p.setPen(QPen(alpha(col[0], (.05 + z * .25) * power), .5 + z));
    p.drawLine(QPointF(0, a.y()), a);
    p.drawLine(b, QPointF(w, b.y()));
  }
  for (double side : {-1., 1.}) {
    QPainterPath edge;
    for (int j = 0; j <= 64; ++j) {
      auto pt = point(j / 64., side);
      if (j)
        edge.lineTo(pt);
      else
        edge.moveTo(pt);
    }
    p.setPen(QPen(alpha(col[1], .10), 12 + 6 * bass));
    p.drawPath(edge);
    p.setPen(QPen(alpha(col[1], .32), 5));
    p.drawPath(edge);
    p.setPen(
        QPen(alpha(blend(col[1], Qt::white, .45), .9), 1.5 + bass * power));
    p.drawPath(edge);
  }
  for (int i = 0; i < 20; ++i) {
    double z = fmod(i / 20. + travel, 1.0), end = std::min(1., z + .017);
    for (double side : {-.34, .34}) {
      p.setPen(QPen(alpha(col[2], (.15 + .7 * z) * power), .6 + z * 2));
      p.drawLine(point(z, side), point(end, side));
    }
    // Roadside light posts stream past the camera.
    for (double side : {-1.15, 1.15}) {
      auto bottom = point(z, side), top = bottom - QPointF(0, h * .09 * z * z);
      p.setPen(QPen(alpha(col[0], .75 * z), 1 + z));
      p.drawLine(bottom, top);
      glow(p, top, 2 + 7 * z, col[0], .25 + z * .3);
    }
  }
  // Accent wave travels outwards as the smoothed transient decays.
  if (beat > .015 && !c.reduced) {
    double z = .18 + .77 * (1 - beat);
    auto a = point(z, -1), b = point(z, 1);
    p.setPen(QPen(alpha(col[0], beat * .65 * power), 2 + 4 * z));
    p.drawLine(a, b);
  }
  if (!c.reduced)
    for (int i = 0; i < 3; ++i) {
      double phase = fmod(t * .055 + i * .37, 1.0);
      if (phase < .20) {
        double f = phase / .20;
        QPointF head(w * (.15 + i * .28) + f * w * .10,
                     h * (.09 + i * .05) + f * h * .08);
        QLinearGradient tail(head - QPointF(w * .06, h * .045), head);
        tail.setColorAt(0, alpha(col[1], 0));
        tail.setColorAt(1, alpha(Qt::white, sin(f * pi) * (.25 + high * .5)));
        p.setPen(QPen(tail, 1.5));
        p.drawLine(head - QPointF(w * .06, h * .045), head);
      }
    }
}
struct V3 {
  double x, y, z;
};
void bloom(QPainter &p, int w, int h, const SceneConfig &c, double t,
           double bass, double high, double beat, double energy,
           const Colors &col) {
  QLinearGradient bg(0, 0, w, h);
  bg.setColorAt(0, QColor("#030615"));
  bg.setColorAt(.5, QColor("#100b26"));
  bg.setColorAt(1, QColor("#020c1b"));
  p.fillRect(QRect(0, 0, w, h), bg);
  stars(p, w, h, c, t, high);
  double radius = std::min(w, h) * .34 * (.92 + bass * .09),
         power = .4 + c.intensity * .6;
  QPointF center(w * .5, h * .5);
  glow(p, center, radius * 1.25, col[1], .08 * power);
  double yaw = t * .07, tilt = .45 + sin(t * .037) * .12;
  auto rotate = [&](V3 a) {
    double x = a.x * cos(yaw) + a.z * sin(yaw),
           z = -a.x * sin(yaw) + a.z * cos(yaw);
    return V3{x, a.y * cos(tilt) - z * sin(tilt),
              a.y * sin(tilt) + z * cos(tilt)};
  };
  auto project = [&](V3 a) {
    double perspective = 3.8 / (3.8 - a.z);
    return center +
           QPointF(a.x * radius * perspective, a.y * radius * perspective);
  };
  auto flower = [&](double u, double v) {
    double petal = .69 + .25 * cos(6 * u + t * .1),
           r = petal * (1 + .13 * cos(v)) * (1 + energy * .05);
    return rotate(
        {r * cos(u), r * sin(u), .26 * sin(6 * u + t * .12) + .13 * sin(v)});
  };
  p.setCompositionMode(QPainter::CompositionMode_Screen);
  // Glass ribbon petals: adjacent paths form thin translucent surfaces.
  for (int ribbon = 0; ribbon < 12; ++ribbon) {
    QPainterPath shape, line;
    double phase = ribbon * 2 * pi / 12;
    for (int j = 0; j <= 180; ++j) {
      double u = j * 2 * pi / 180;
      auto pt = project(flower(u, phase));
      if (j) {
        shape.lineTo(pt);
        line.lineTo(pt);
      } else {
        shape.moveTo(pt);
        line.moveTo(pt);
      }
    }
    for (int j = 180; j >= 0; --j) {
      double u = j * 2 * pi / 180;
      shape.lineTo(project(flower(u, phase + .16)));
    }
    shape.closeSubpath();
    QColor color = blend(col[0], col[2], ribbon / 11.0);
    p.fillPath(shape, alpha(color, .055 * power));
    p.setPen(QPen(alpha(color, .08 * power), 3.2));
    p.drawPath(line);
    p.setPen(QPen(alpha(color, .46 * power), .8));
    p.drawPath(line);
  }
  struct Particle {
    V3 pos;
    int band;
    double shine;
  };
  std::vector<Particle> points;
  points.reserve(2800);
  int count = c.reduced ? 1500 : 2600;
  for (int i = 0; i < count; ++i) {
    double u = noise(i + 179, c.seed) * 2 * pi,
           v = noise(i + 389, c.seed) * 2 * pi;
    auto a = flower(u, v);
    points.push_back({a, i % 3, noise(i + 744, c.seed)});
  }
  std::sort(points.begin(), points.end(),
            [](auto &a, auto &b) { return a.pos.z < b.pos.z; });
  p.setPen(Qt::NoPen);
  for (auto &particle : points) {
    double depth = bound((particle.pos.z + .5)),
           r = (.45 + particle.shine * .8) * (1 + depth * .45);
    QColor color =
        blend(col[size_t(particle.band)], Qt::white, particle.shine * .5);
    p.setBrush(alpha(color, (.32 + depth * .55 + high * .2) * power));
    p.drawEllipse(project(particle.pos), r, r);
  }
  // Inner counter-wound filaments give the sculpture depth around its core.
  for (int strand = 0; strand < 7; ++strand) {
    QPainterPath path;
    for (int j = 0; j <= 220; ++j) {
      double u = j * 2 * pi / 220, r = .13 + .48 * pow(sin(3 * u + t * .09), 2);
      auto pt =
          project(rotate({r * cos(u + strand * .08), r * sin(u + strand * .08),
                          .28 * cos(3 * u - t * .12) + strand * .012}));
      if (j)
        path.lineTo(pt);
      else
        path.moveTo(pt);
    }
    p.setPen(QPen(alpha(col[size_t(strand % 3)], .34 * power), .7));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
  }
  // Orbit filaments tilt independently around the central flower.
  for (int ring = 0; ring < 3; ++ring) {
    QPainterPath path;
    for (int j = 0; j <= 200; ++j) {
      double u = j * 2 * pi / 200;
      double r = 1.18 + ring * .055;
      auto pt = project(rotate({r * cos(u), r * sin(u) * cos(ring * .9 + .35),
                                r * sin(u) * sin(ring * .9 + .35)}));
      if (j)
        path.lineTo(pt);
      else
        path.moveTo(pt);
    }
    p.setPen(QPen(alpha(col[size_t(ring)], .25 * power), .7));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
  }
  if (!c.reduced && beat > .01) {
    double r = radius * (.35 + (1 - beat) * 1.1);
    p.setPen(QPen(alpha(col[2], beat * .55 * power), 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(center, r, r * .72);
  }
  glow(p, center, radius * (.24 + bass * .055), col[0], .48 * power);
  glow(p, center, radius * .09, col[2], .85 * power);
  glow(p, center, radius * .027, QColor("#fffdf3"), .9);
}
} // namespace

QString sceneName(int id) {
  return QStringList{"Aurora",
                     "Kaleidoscope",
                     "Fireflies",
                     "Liquid Light Show",
                     "Midnight Neon Drive",
                     "Orbital Bloom"}
      .value(id, "Liquid Light Show");
}
QStringList scenePalettes(int id) {
  if (id == 3)
    return {"Prismatic Oil", "Deep Ocean", "Golden Hour"};
  if (id == 4)
    return {"Miami Sunset", "Electric Tokyo", "Moonlit Desert"};
  if (id == 5)
    return {"Celestial Opal", "Ultraviolet", "Solar Gold"};
  return {"Emerald & gold", "Violet", "Ember"};
}
QJsonObject SceneConfig::json() const {
  return {{"scene", scene},         {"palette", palette}, {"speed", speed},
          {"intensity", intensity}, {"reduced", reduced}, {"journey", journey},
          {"seed", double(seed)}};
}
SceneConfig SceneConfig::fromJson(const QJsonObject &o) {
  SceneConfig c;
  c.scene = std::clamp(o.value("scene").toInt(3), 0, 5);
  c.palette = std::clamp(o.value("palette").toInt(), 0, 2);
  c.speed = bound(o.value("speed").toDouble(1), .1, 3);
  c.intensity = bound(o.value("intensity").toDouble(.7), .1, 1);
  c.reduced = o.value("reduced").toBool();
  c.journey = o.value("journey").toBool(c.scene >= 3);
  c.seed = quint32(bound(o.value("seed").toDouble(512), 0, 4294967295.));
  return c;
}

QImage renderScene(QSize size, double seconds, const SceneConfig &c,
                   double energy, bool ambient, std::array<float, 3> features) {
  if (size.isEmpty())
    return {};
  size.scale(size.boundedTo(QSize(1920, 1080)), Qt::KeepAspectRatio);
  if (size.isEmpty())
    return {};
  QImage image(size, QImage::Format_ARGB32_Premultiplied);
  image.fill(QColor(5, 12, 24));
  QPainter p(&image);
  p.setRenderHint(QPainter::Antialiasing);
  double t = bound(seconds, 0, 1e9) * bound(c.speed, .1, 3) *
             (c.reduced ? 0.12 : 1),
         pulse = ambient ? 0.4 + 0.25 * sin(t * 0.7) : bound(energy * 6);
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
  if (c.scene >= 3) {
    double response = c.reduced ? .18 : (.3 + c.intensity * .7);
    bass *= response;
    treble *= response;
    beat *= response;
    const auto col = colors(c, t);
    if (c.scene == 3)
      liquid(p, w, h, c, t, bass, treble, pulse * response, col);
    else if (c.scene == 4)
      drive(p, w, h, c, t, bass, treble, beat, col);
    else
      bloom(p, w, h, c, t, bass, treble, beat, pulse * response, col);
    return image;
  }
  QColor primary = c.palette == 0   ? QColor(39, 205, 151)
                   : c.palette == 1 ? QColor(133, 111, 240)
                                    : QColor(234, 148, 72);
  QColor gold(236, 198, 112);
  if (c.journey) {
    double hue = primary.hsvHueF() + .085 * sin(t * .035);
    primary = QColor::fromHsvF(hue - floor(hue), primary.hsvSaturationF(),
                               primary.valueF());
  }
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
} // namespace gene
