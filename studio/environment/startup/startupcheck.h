// startupcheck.h – the first-run check (UI_RULES 3.5). No widgets. It asks `gps-inspect version`; when that does not
// give a usable answer it asks `gst-inspect-1.0 --version` to tell "not installed" from "the helper is broken".
// The app never installs anything.
#pragma once

#include <QObject>
#include <QString>

#include "catalog.h"
#include "helperclient.h"

// The oldest GStreamer the app supports: the one place to change it.
struct GstVersion {
    int major, minor;
};
constexpr GstVersion kMinGstVersion{1, 16};

struct StartupResult {
    enum State { Checking, Ready, NotInstalled, TooOld, HelperBroken };

    State state = Checking;
    QString version;           // "1.20.3" for Ready and TooOld, when known
    bool nvidia = false;       // Ready: the NVIDIA elements are present
    int nvidiaElements = 0;
    QString detail;            // HelperBroken: what the helper said

    bool bad() const { return state == NotInstalled || state == TooOld || state == HelperBroken; }
    QString statusText() const;  // "GStreamer 1.20.3 · NVIDIA elements: 57"
};

class StartupCheck : public QObject {
    Q_OBJECT
public:
    explicit StartupCheck(const HelperPaths& helpers, QObject* parent = nullptr);
    void setHelpers(const HelperPaths& helpers) { helpers_ = helpers; }

    void start();  // asynchronous; finished() comes once, for the last start
    const StartupResult& result() const { return result_; }

signals:
    void finished(const StartupResult& result);

private:
    void onVersion(bool usable, const gps::VersionInfo& version, const QString& error);
    void askSystemTool();
    void done(const StartupResult& result);

    HelperPaths helpers_;
    StartupResult result_;
    int run_ = 0;  // which start the answers on their way belong to
};
