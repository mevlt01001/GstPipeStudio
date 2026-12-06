// brand.h – application brand artwork with self-initializing embedded resources.
#pragma once

#include <QIcon>
#include <QPixmap>
#include <QString>

namespace Brand {

QIcon appIcon();
QPixmap logo(int size = 22);
QString animationPath();

}  // namespace Brand
