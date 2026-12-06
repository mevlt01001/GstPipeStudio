// icons.h – DPI-aware vector stroke icons tinted to the active Theme palette.
#pragma once

#include <QColor>
#include <QIcon>

namespace Icons {

enum class Name {
    Menu,
    Folder,
    FilePipeline,
    Template,
    Plugin,
    Settings,
    Elements,
    Search,
    Undo,
    Redo,
    Play,
    Stop,
    Validate,
    Export,
    Sun,
    Moon,
    Plus,
    Refresh,
    Close,
    ChevronLeft,
    ChevronRight,
    ChevronDown,
    Reset,
    ZoomIn,
    ZoomOut,
    Fit,
    Arrange,
    Warning,
    Error,
    Check,
    Minimize,
    Maximize,
    Restore,
    Terminal,
    Activity,
    AlertCircle,
    NewPipeline,  // a page with a plus: a new .conf
    NewFolder,    // a folder with a plus
    CollapseAll,  // a box with a minus: every folder shut
};

void initResources();
QIcon icon(Name name, const QColor& color = QColor(), int px = 16);

inline QIcon folder(const QColor& c = QColor(), int px = 16) { return icon(Name::Folder, c, px); }
inline QIcon filePipeline(const QColor& c = QColor(), int px = 16) { return icon(Name::FilePipeline, c, px); }
inline QIcon templateIcon(const QColor& c = QColor(), int px = 16) { return icon(Name::Template, c, px); }
inline QIcon plugin(const QColor& c = QColor(), int px = 16) { return icon(Name::Plugin, c, px); }
inline QIcon plus(const QColor& c = QColor(), int px = 16) { return icon(Name::Plus, c, px); }
inline QIcon refresh(const QColor& c = QColor(), int px = 16) { return icon(Name::Refresh, c, px); }

}  // namespace Icons
