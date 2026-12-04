// componentcatalog.h – placeable canvas components as the picker, Explorer, Controller discover them.
#pragma once

#include <QList>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <optional>

#include "graph.h"
#include "nodes.h"

// Which component: its catalog (ComponentCatalog::kind) and its id there, a template's name for instance.
struct ComponentRef {
    QString provider, id;
    bool operator==(const ComponentRef& other) const { return provider == other.provider && id == other.id; }
};
Q_DECLARE_METATYPE(ComponentRef)

enum class ComponentStatus { None, Ready, Pending, Failed };

// What a list shows of a component, and what it can be linked to.
struct ComponentInfo {
    ComponentRef ref;
    QString title;        // "Tail"
    QString description;  // "videoconvert → fakesink"
    QString hint;         // "template · 2"
    gps::Role role = gps::Role::Filter;
    bool takesInput = false;   // it can follow a free src pad: a free sink pad, a Request sink, or not known yet
    bool givesOutput = false;  // a free src pad
    ComponentStatus status = ComponentStatus::None;
};

class ComponentCatalog : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;

    virtual QString kind() const = 0;       // ComponentRef::provider, and the word for one: "template"
    virtual QString title() const = 0;      // its section's header: "Templates"
    virtual QString emptyHint() const = 0;  // what its section says while it is empty
    virtual QList<ComponentInfo> components() const = 0;
    virtual QString placementError(const QString&) const { return {}; }
    virtual gps::Graph peek(const QString& id) const = 0;  // what is inside, for a quick look; empty when there is none
    // Places it on g with the top left corner of its content at (x, y): the node it became, nothing when there is none.
    virtual std::optional<gps::NodeRef> place(gps::Graph& g, const QString& id, double x, double y) const = 0;

signals:
    void changed();
};

// The face of this kind among these; nullptr when there is none.
template <typename Provider>
Provider* providerOf(const QList<Provider*>& providers, const QString& kind) {
    for (Provider* p : providers) {
        if (p->kind() == kind) return p;
    }
    return nullptr;
}
