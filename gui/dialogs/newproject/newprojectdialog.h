// newprojectdialog.h – asks a project's name; its folder is <location>/<name>/ and its conf <name>.conf in it. The
// location starts at ~/workspace/GstPipeStudio and is remembered when the user changes it. File > New project uses it,
// and so does Save of a canvas that was never saved.
#pragma once

#include <QDialog>

class QLabel;
class QLineEdit;
class Settings;

class NewProjectDialog : public QDialog {
    Q_OBJECT
public:
    // open: the confs open in tabs (a new project not saved yet among them): their names are taken too.
    NewProjectDialog(Settings& settings, QWidget* parent = nullptr, const QStringList& open = {});

    QString confPath() const;  // <location>/<name>/<name>.conf

    // Asks; "" when cancelled. Nothing is made yet: the first save writes the folder.
    static QString ask(Settings& settings, QWidget* parent, const QStringList& open = {});

private:
    void check();

    Settings& settings_;
    QLineEdit* name_;
    QLabel* where_;
    QLabel* error_;
    QString location_;
    QStringList open_;
};
