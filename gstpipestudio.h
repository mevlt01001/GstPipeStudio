#pragma once

#include "appservices.h"
#include "documentsession.h"
#include "mainwindow.h"

class QApplication;
class Settings;

class GstPipeStudio final {
public:
    GstPipeStudio(StudioConfig config, Settings& settings, bool testMode = false);

    int run(QApplication& application, const QString& pipelinePath);
    void reportError(const QString& title, const QString& detail);

private:
    AppServices services_;
    DocumentSessions documents_{services_};
    MainWindow window_;
};
