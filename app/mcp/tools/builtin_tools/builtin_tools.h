// builtin_tools.h – Registers built-in IMcpTool implementations into an ExtensionRegistry.
#pragma once

#include <QString>

#include "extension_registry.h"
#include "imcptool.h"

void registerBuiltinMcpTools(gps::core::ExtensionRegistry<IMcpTool>& registry, const QString& driverManualText);
