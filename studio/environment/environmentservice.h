// environmentservice.h – the GStreamer check of the process (StartupCheck): run when the window opens and again on
// Retry, never per tab. Its owner starts loading the factory catalog once GStreamer is ready. It also tells what the
// machine is, for a support report.
#pragma once

#include <QObject>

#include "startupcheck.h"
#include "supportreport.h"

class EnvironmentService : public QObject {
    Q_OBJECT
public:
    explicit EnvironmentService(const HelperPaths& helpers, QString userName = {}, QObject* parent = nullptr);
    void setHelpers(const HelperPaths& helpers) { check_.setHelpers(helpers); }

    void check();  // asynchronous; checked() follows
    const StartupResult& result() const { return check_.result(); }
    bool blocked() const { return result().bad(); }  // GStreamer is not usable: the setup page shows instead of the canvas

    // The machine and what the check found: app, OS, CPU, Qt, NVIDIA driver, GStreamer; home / user / host to hide.
    void describe(SupportInfo& info) const;

signals:
    void checked(const StartupResult& result);

private:
    StartupCheck check_;
    QString userName_;
};
