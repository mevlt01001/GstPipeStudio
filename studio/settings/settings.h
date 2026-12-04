// settings.h – what the application remembers between starts, kept in memory and persisted via a callback supplied by
// the process owner.
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <functional>

#include "layoutgraph.h"

class Settings {
public:
    struct Session {
        QStringList tabs;
        QStringList backups;
        int front = 0;
    };

    struct Data {
        QString defaultProjectsLocation;
        QString projectsLocation;
        QStringList recentFiles;
        QString lastDir;
        Session session;
        QByteArray windowGeometry;
        QByteArray windowState;
        layout::Routing linkRouting = layout::Routing::Curves;
        bool lightTheme = false;
        bool autoAlign = false;
        bool onboardingCompleted = false;
    };

    using Persist = std::function<void(const Data&)>;

    Settings() = default;
    explicit Settings(Data initial, Persist persist = {});

    QString projectsLocation() const;
    void setProjectsLocation(const QString& folder);

    QStringList recentFiles() const { return data_.recentFiles; }
    QString lastDir() const { return data_.lastDir; }
    void addRecent(const QString& path);

    Session session() const { return data_.session; }
    void setSession(const Session& session);

    QByteArray windowGeometry() const { return data_.windowGeometry; }
    QByteArray windowState() const { return data_.windowState; }
    void setWindow(const QByteArray& geometry, const QByteArray& state);

    layout::Routing linkRouting() const { return data_.linkRouting; }
    void setLinkRouting(layout::Routing routing);
    bool lightTheme() const { return data_.lightTheme; }
    void setLightTheme(bool on);
    bool autoAlign() const { return data_.autoAlign; }
    void setAutoAlign(bool on);
    bool onboardingCompleted() const { return data_.onboardingCompleted; }
    void setOnboardingCompleted(bool done);

    void clear();

private:
    void save();

    Data data_;
    Persist persist_;
};
