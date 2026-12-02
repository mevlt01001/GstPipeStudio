// aboutdialog.h – the About dialog: what this build is and the GStreamer it runs with.
#pragma once
#include <QDialog>
class AboutDialog final : public QDialog {
  public:
    explicit AboutDialog(const QString& runtime, QWidget* parent = nullptr);
};
