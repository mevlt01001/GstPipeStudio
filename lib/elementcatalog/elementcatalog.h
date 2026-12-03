// elementcatalog.h – what is known of a GStreamer factory, as a part of a document asks it: its information, its row in
// the factory list and its traits. The studio's catalog answers it; a document's parts know only this question.
#pragma once

#include <QString>

#include "catalog.h"
#include "contract.h"
#include "graph.h"

class ElementCatalog {
public:
    virtual ~ElementCatalog() = default;
    virtual const ElementInfo* info(const QString& factory) const = 0;    // nullptr until it was fetched
    virtual const FactoryEntry* entry(const QString& factory) const = 0;  // nullptr when nothing knows it
    virtual gps::TraitsFn traits() const = 0;
};
