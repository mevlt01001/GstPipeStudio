// iexplorersource.h – Lakos Protocol Class for Explorer sidebar sections (zero data members, zero QtWidgets).
#pragma once

#include <QList>
#include <QString>

struct EditorState;
struct ExplorerEntry;

class IExplorerSource {
public:
    virtual ~IExplorerSource() = default;
    virtual QString id() const = 0;
    virtual QString label(const EditorState& editor) const = 0;
    virtual QList<ExplorerEntry> entries(const EditorState& editor) const = 0;
    virtual QString emptyHint() const = 0;
};
