// modulebuild.h – the build tree of an exported module: its files, its CMake, the runtime SDK it uses, and running the build.
#pragma once

#include <QString>
#include <QStringList>

namespace moduleexport {

bool writeTextFile(const QString& path, const QString& content, QString* error);
bool copyFileOverwrite(const QString& src, const QString& dst, QString* error);
QString findRuntimeSdkDir(const QString& sdkOverride = {});  // the runtime SDK the module builds against, "" when there is none
QString generateCMakeLists(const QString& moduleName);
bool runProcess(const QString& program, const QStringList& args, const QString& workDir, QString* output, QString* error);

}  // namespace moduleexport
