// SPDX-License-Identifier: Apache-2.0
#include "decoder.h"
#include "mainwindow.h"
#include <cmath>
#include <iostream>
class GeneApplication : public QApplication {
public:
  using QApplication::QApplication;
  gene::MainWindow *window = nullptr;
  QStringList pending;
  bool event(QEvent *e) override {
    if (e->type() == QEvent::FileOpen) {
      auto file = static_cast<QFileOpenEvent *>(e)->file();
      if (!file.isEmpty()) {
        if (window)
          QTimer::singleShot(0, window, [this, file] {
            try {
              window->openOnce(file);
            } catch (const std::exception &e) {
              QMessageBox::warning(window, "Cannot open file", e.what());
            }
          });
        else
          pending << file;
      }
      return true;
    }
    return QApplication::event(e);
  }
};
int main(int argc, char **argv) {
  GeneApplication app(argc, argv);
#ifdef Q_OS_MACOS
  // Qt uses Metal composition where available and keeps its raster fallback.
  if (app.platformName() == "cocoa" &&
      !qEnvironmentVariableIsSet("QT_WIDGETS_RHI"))
    qputenv("QT_WIDGETS_RHI", "1");
#endif
  app.setApplicationName("Gene’s Jukebox");
  app.setOrganizationName("GenesJukebox");
  app.setApplicationVersion(GENE_APP_VERSION);
  app.setWindowIcon(QIcon(":/app-icon.png"));
  QCommandLineParser parser;
  parser.setApplicationDescription(
      "An independent, offline music collection player.");
  parser.addHelpOption();
  parser.addVersionOption();
  parser.addOption(
      {"profile",
       "Explicit portable profile (must exist unless --create-profile).",
       "path"});
  parser.addOption({"create-profile",
                    "Create the explicitly selected application profile."});
  parser.addOption({"read-only", "Open an existing profile read-only."});
  parser.addOption({"decode",
                    "Verify one explicitly named file through the production "
                    "decoder, without saving it.",
                    "file"});
  parser.addOption({"seek",
                    "Seek position in seconds for decoder verification.",
                    "seconds", "0"});
  parser.addOption({"pcm",
                    "Write decoded float32 stereo PCM to this NEW test output.",
                    "file"});
  parser.addOption(
      {"rate", "Output sample rate for verification.", "Hz", "48000"});
  parser.addOption({"test-sink", "Use the deterministic sink instead of native "
                                 "output (explicit tests only)."});
  parser.addOption({"quit-after", "Quit after milliseconds (packaging checks).",
                    "milliseconds"});
  parser.addPositionalArgument(
      "file", "Optional local file for one-time playback.", "[file]");
  parser.process(app);
  try {
    if (parser.isSet("decode")) {
      gene::Decoder d(QFileInfo(parser.value("decode")).absoluteFilePath(), {},
                      parser.value("rate").toInt());
      auto meta = d.metadata();
      double start = parser.value("seek").toDouble();
      if (start > 0)
        d.seek(start);
      QFile out;
      if (parser.isSet("pcm")) {
        out.setFileName(parser.value("pcm"));
        if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly))
          throw gene::Error("PCM output must be a new file.");
      }
      std::array<float, 8192> pcm;
      quint64 frames = 0;
      double sum = 0, peak = 0;
      bool finite = true;
      while (auto n = d.read(pcm.data(), 4096)) {
        frames += n;
        for (size_t i = 0; i < n * 2; ++i) {
          finite &= std::isfinite(pcm[i]);
          sum += double(pcm[i]) * pcm[i];
          peak = std::max(peak, double(std::abs(pcm[i])));
        }
        if (out.isOpen())
          out.write(reinterpret_cast<const char *>(pcm.data()),
                    n * 2 * sizeof(float));
      }
      QJsonObject report = meta.json();
      report.remove("path");
      report.remove("identity");
      report["frames"] = qint64(frames);
      report["outputRate"] = d.outputRate();
      report["finite"] = finite;
      report["rms"] = frames ? sqrt(sum / (frames * 2)) : 0;
      report["peakDecoded"] = peak;
      report["configuration"] = gene::Decoder::buildConfiguration();
      std::cout
          << QJsonDocument(report).toJson(QJsonDocument::Compact).constData()
          << std::endl;
      return finite && frames > 0 ? 0 : 2;
    }
    QString profile = parser.value("profile");
    bool explicitProfile = !profile.isEmpty();
    if (profile.isEmpty())
      profile = QStandardPaths::writableLocation(
          QStandardPaths::AppLocalDataLocation);
    profile = QDir::cleanPath(QFileInfo(profile).absoluteFilePath());
    std::unique_ptr<gene::Library> library;
    bool create = !explicitProfile || parser.isSet("create-profile"),
         readOnly = parser.isSet("read-only");
    while (!library) {
      try {
        library = std::make_unique<gene::Library>(profile, create, readOnly);
      } catch (const std::exception &error) {
        if (parser.isSet("quit-after"))
          throw;
        QMessageBox dialog(
            QMessageBox::Warning, "Profile unavailable",
            QString::fromUtf8(error.what()) +
                "\nNo replacement profile or music search was started.",
            QMessageBox::Cancel);
        auto locate =
            dialog.addButton("Locate Profile…", QMessageBox::ActionRole);
        auto readonly =
            dialog.addButton("Open Read-only…", QMessageBox::ActionRole);
        auto fresh =
            dialog.addButton("Create New Profile…", QMessageBox::ActionRole);
        dialog.exec();
        if (dialog.clickedButton() != locate &&
            dialog.clickedButton() != readonly &&
            dialog.clickedButton() != fresh)
          return 1;
        auto chosen = QFileDialog::getExistingDirectory(
            nullptr, "Choose application profile folder");
        if (chosen.isEmpty())
          continue;
        profile = chosen;
        create = dialog.clickedButton() == fresh;
        readOnly = dialog.clickedButton() == readonly;
      }
    }
    auto &db = *library;
    gene::MainWindow window(db, parser.isSet("test-sink"));
    app.window = &window;
    window.show();
    auto files = parser.positionalArguments() + app.pending;
    if (!files.isEmpty())
      QTimer::singleShot(0, &window, [&window, file = files.first()] {
        try {
          window.openOnce(QFileInfo(file).absoluteFilePath());
        } catch (const std::exception &e) {
          QMessageBox::warning(&window, "Cannot open file", e.what());
        }
      });
    if (parser.isSet("quit-after"))
      QTimer::singleShot(parser.value("quit-after").toInt(), &window,
                         &QWidget::close);
    return app.exec();
  } catch (const std::exception &e) {
    std::cerr << "Gene’s Jukebox: " << e.what() << std::endl;
    if (!parser.isSet("decode"))
      QMessageBox::critical(nullptr, "Gene’s Jukebox",
                            QString::fromUtf8(e.what()));
    return 1;
  }
}
