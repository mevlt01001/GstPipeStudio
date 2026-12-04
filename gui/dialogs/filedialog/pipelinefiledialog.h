// pipelinefiledialog.h – the file chooser for a pipeline (.conf): the system's own dialog for users, a widget form for screenshots and tests.
#pragma once
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QSplitter>
#include <QTreeView>
// The widget form is kept for screenshots and tests, which need a dialog they can see inside; users get choose().
class PipelineFileDialog final : public QFileDialog {
  public:
    PipelineFileDialog(QWidget* parent, bool save, const QString& start, const QString& documentsDir = {}) : QFileDialog(parent) {
        setOption(DontUseNativeDialog);
        setWindowTitle(save ? "Save pipeline" : "Open pipeline");
        setAcceptMode(save ? AcceptSave : AcceptOpen);
        setFileMode(save ? AnyFile : ExistingFile);
        setNameFilter("GStreamer pipeline (*.conf)");
        setDefaultSuffix("conf");
        setViewMode(Detail);
        setLabelText(FileName, "Pipeline file:");
        setLabelText(Accept, save ? "Save pipeline" : "Open pipeline");
        QList<QUrl> sidebar{QUrl::fromLocalFile(QDir::homePath())};
        if (!documentsDir.isEmpty()) sidebar.append(QUrl::fromLocalFile(documentsDir));
        setSidebarUrls(sidebar);
        if (!start.isEmpty()) {
            if (QFileInfo(start).isDir())
                setDirectory(start);
            else
                selectFile(start);
        }
        resize(940, 620);
        if (auto* splitter = findChild<QSplitter*>())
            splitter->setSizes({180, 700});
        for (auto* tree : findChildren<QTreeView*>()) {
            tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
            tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        }
    }
    // The system's own file chooser (GNOME, KDE, a portal) where there is one; Qt's widget dialog only as a fallback.
    static QString choose(QWidget* parent, bool save, const QString& start) {
        const QString filter = "GStreamer pipeline (*.conf)";
        QString path = save ? QFileDialog::getSaveFileName(parent, "Save pipeline", start, filter)
                            : QFileDialog::getOpenFileName(parent, "Open pipeline", start, filter);
        if (save && !path.isEmpty() && QFileInfo(path).suffix().isEmpty()) path += ".conf";
        return path;
    }
};
