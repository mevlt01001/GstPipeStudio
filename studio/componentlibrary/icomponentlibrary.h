// icomponentlibrary.h – library management operations on reusable components for Explorer file flows.
#pragma once

#include <QList>
#include <QString>
#include <functional>

class QObject;

enum class ComponentAction {
    Edit,
    Rename,
    Export,
    Delete,
    Place,
    EditCode,
    EditSpec,
    Build,
    CopyAiPrompt,
    ExternalEditor,
    Reveal
};

class IComponentLibrary {
public:
    virtual ~IComponentLibrary() = default;

    virtual QString kind() const = 0;
    virtual QList<ComponentAction> actions(const QString& id) const = 0;
    virtual bool canCreate() const { return false; }
    virtual bool canImport() const { return false; }
    virtual QString nameError(const QString& id, const QString& wanted) const = 0;
    virtual bool rename(const QString& id, const QString& to, QString* newId, QString* error) = 0;
    virtual bool remove(const QString& id) = 0;
    virtual QString removalNote(const QString&) const { return {}; }
    virtual bool exportTo(const QString& id, const QString& file, QString* error) const = 0;
    virtual QString importFrom(const QString& file, QString* error) = 0;
    virtual void reload() {}
    // Lifetime-bound observer: callback fires on rename while context is alive.
    virtual void onRenamed(QObject* context,
                           std::function<void(const QString& from, const QString& to)> callback) = 0;
};
