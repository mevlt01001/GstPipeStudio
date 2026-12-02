// exportdialog.h – single-step dialog for exporting a pipeline as a standalone RuntimeSDK shared library (.so).
#pragma once

#include <QDialog>

class QLabel;
class QLineEdit;
class QPushButton;

class ExportDialog final : public QDialog {
    Q_OBJECT
public:
    ExportDialog(const QString& defaultModule, const QString& defaultDir, QWidget* parent = nullptr);

    QString moduleName() const;
    QString outputDir() const;

private:
    void refreshPreview();

    QLineEdit* moduleEdit_ = nullptr;
    QLineEdit* dirEdit_ = nullptr;
    QLabel* preview_ = nullptr;
    QLabel* error_ = nullptr;
    QPushButton* exportBtn_ = nullptr;
};
