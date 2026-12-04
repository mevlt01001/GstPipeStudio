// icomponentdocuments.h – editable document targets for component libraries opened as canvas tabs.
#pragma once

#include <QString>
#include <memory>

class SaveTarget;

class IComponentDocuments {
public:
    // A restored document may have a backup even after its library entry disappears.
    enum class DocumentAccess { Open, Restore };

    virtual ~IComponentDocuments() = default;
    virtual QString kind() const = 0;
    virtual std::unique_ptr<SaveTarget> documentTarget(const QString& id, DocumentAccess access,
                                                       QString* error = nullptr) = 0;
};
