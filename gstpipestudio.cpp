#include "gstpipestudio.h"

#include <QApplication>
#include <utility>

#include "notice.h"

GstPipeStudio::GstPipeStudio(StudioConfig config, Settings& settings, bool testMode)
    : services_(std::move(config), settings), window_(services_, documents_, settings, testMode) {}

int GstPipeStudio::run(QApplication& application, const QString& pipelinePath) {
    window_.show();
    window_.restoreSession();
    if (!pipelinePath.isEmpty()) window_.openFile(pipelinePath);
    return application.exec();
}

void GstPipeStudio::reportError(const QString& title, const QString& detail) {
    services_.diagnosticLog().error(LogChannel::System, title, detail.isEmpty() ? title : detail);
    window_.notify({NoticeSeverity::Error, title, detail, true});
}
