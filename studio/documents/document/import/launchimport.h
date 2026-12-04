// launchimport.h – a gst-launch description read into a .conf file by gps-import, in the background: the file, or why
// not, and the warnings it gave.
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

struct HelperPaths;

struct LaunchImport {
    bool ok = false;
    QString path;      // the .conf written, when ok
    QString error;     // why not, in the user's words
    QString summary;   // "Imported native pipeline <name>: <n> elements, <m> links"
    QStringList warnings;

    // Runs gps-import for description into path; done gets the answer on context's thread. log gets the helper's
    // stderr lines. False, and nothing runs, when gps-import is not installed.
    static bool start(QObject* context, const HelperPaths& helpers, const QString& description, const QString& path,
                      std::function<void(const QString&)> log, std::function<void(const LaunchImport&)> done);
};
