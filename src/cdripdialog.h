// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "cdrip.h"
#include <QtWidgets>
namespace gene {
class CdRipDialog : public QDialog {
  Q_OBJECT
public:
  explicit CdRipDialog(QWidget *parent = nullptr, QString worker = {}, QStringList arguments = {});
  ~CdRipDialog() override;
  bool isBusy() const { return busy; }
  void cancelAndClose();
  void reject() override { cancelAndClose(); }
protected:
  void closeEvent(QCloseEvent *) override;
private:
  QComboBox *drive, *format, *quality;
  QLineEdit *album, *artist, *genre, *folder;
  QSpinBox *year;
  QTableWidget *tracks;
  QLabel *status;
  QProgressBar *progress;
  QPushButton *refresh, *readCd, *eject, *rip, *cancel, *browse, *openFolder, *all, *none;
  QProcess process;
  QTimer deadline;
  QString program, operation, lastError, oldArtist;
  QStringList arguments;
  QJsonObject disc, pending;
  QByteArray output;
  std::unique_ptr<RipFiles> files;
  bool busy=false, stopping=false, closeAfter=false, terminal=false, timedOut=false;
  int activeTrack=0, completed=0;
  void start(const QJsonObject &);
  void receive();
  void event(const QJsonObject &);
  void finished(int,QProcess::ExitStatus);
  void controls();
  void loadDisc(const QJsonObject &);
  void ripSelected();
  void stop();
  void updateNames();
};
} // namespace gene
