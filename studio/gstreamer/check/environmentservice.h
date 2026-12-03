// environmentservice.h – the GStreamer check of the process (StartupCheck): run when the window opens and again on
// Retry, never per tab. Its owner starts loading the factory catalog once GStreamer is ready.
#pragma once

#include <QObject>

#include "startupcheck.h"

class EnvironmentService : public QObject {
    Q_OBJECT
public:
    explicit EnvironmentService(QObject* parent = nullptr);

    void check();  // asynchronous; checked() follows
    const StartupResult& result() const { return check_.result(); }
    bool blocked() const { return result().bad(); }  // GStreamer is not usable: the setup page shows instead of the canvas

signals:
    void checked(const StartupResult& result);

private:
    StartupCheck check_;
};
