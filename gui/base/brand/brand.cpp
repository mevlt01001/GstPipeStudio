// brand.cpp – see brand.h.
#include "brand.h"

static void initBrandResources() {
    Q_INIT_RESOURCE(branding);
    Q_INIT_RESOURCE(appicon);
}

namespace Brand {

namespace {

void ensureLoaded() {
    static const bool loaded = ([] {
        initBrandResources();
        return true;
    })();
    (void)loaded;
}

}  // namespace

QIcon appIcon() {
    ensureLoaded();
    return QIcon(QStringLiteral(":/brand/gstpipestudio.png"));
}

QPixmap logo(int size) {
    ensureLoaded();
    return QIcon(QStringLiteral(":/brand/gstpipestudio.png")).pixmap(size, size);
}

QString animationPath() {
    ensureLoaded();
    return QStringLiteral(":/brand/animation.gif");
}

}  // namespace Brand
