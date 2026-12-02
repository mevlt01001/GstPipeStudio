// modulebuild.cpp – see modulebuild.h.
#include "modulebuild.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace moduleexport {

bool writeTextFile(const QString& path, const QString& content, QString* error) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        if (error) *error = "Cannot create directory for " + path;
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) *error = "Cannot open " + path + ": " + file.errorString();
        return false;
    }
    const QByteArray bytes = content.toUtf8();
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (error) *error = "Cannot write " + path + ": " + file.errorString();
        return false;
    }
    return true;
}

bool copyFileOverwrite(const QString& src, const QString& dst, QString* error) {
    if (!QDir().mkpath(QFileInfo(dst).absolutePath())) {
        if (error) *error = "Cannot create directory for " + dst;
        return false;
    }
    if (QFileInfo::exists(dst)) QFile::remove(dst);
    if (!QFile::copy(src, dst)) {
        if (error) *error = "Cannot copy " + src + " to " + dst;
        return false;
    }
    return true;
}

QString findRuntimeSdkDir() {
    auto valid = [](const QString& path) {
        return !path.isEmpty() && QFileInfo::exists(QDir(path).filePath("include/gps_runtime/abi.h")) &&
               QFileInfo::exists(QDir(path).filePath("include/gps_runtime/pipeline.hpp"));
    };
    const QString env = qEnvironmentVariable("GPS_RUNTIME_SDK_DIR");
    if (valid(env)) return QDir(env).absolutePath();
    const QString installed = QDir::cleanPath(QCoreApplication::applicationDirPath() + "/../runtime_sdk");
    if (valid(installed)) return installed;
#ifdef GPS_RUNTIME_SDK_DIR
    const QString compiled = QStringLiteral(GPS_RUNTIME_SDK_DIR);
    if (valid(compiled)) return QDir(compiled).absolutePath();
#endif
    return {};
}

QString generateCMakeLists(const QString& moduleName) {
    return QString(
               "cmake_minimum_required(VERSION 3.16)\n"
               "project(%1 LANGUAGES CXX)\n\n"
               "set(CMAKE_CXX_STANDARD 17)\n"
               "set(CMAKE_CXX_STANDARD_REQUIRED ON)\n"
               "set(CMAKE_CXX_EXTENSIONS OFF)\n\n"
               "find_package(PkgConfig REQUIRED)\n"
               "pkg_check_modules(GST REQUIRED IMPORTED_TARGET gstreamer-1.0)\n\n"
               "add_library(%1 SHARED %1_module.cpp)\n"
               "set_target_properties(%1 PROPERTIES PREFIX \"lib\" OUTPUT_NAME \"%1\")\n"
               "target_include_directories(%1 PRIVATE \"${CMAKE_CURRENT_SOURCE_DIR}/include\")\n"
               "target_link_libraries(%1 PRIVATE PkgConfig::GST ${CMAKE_DL_LIBS})\n"
               "target_compile_options(%1 PRIVATE -Wall -Wextra)\n")
        .arg(moduleName);
}

bool runProcess(const QString& program, const QStringList& args, const QString& workDir, QString* output, QString* error) {
    QProcess proc;
    proc.setWorkingDirectory(workDir);
    proc.setProcessChannelMode(QProcess::MergedChannels);
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("LC_ALL", "C");
    proc.setProcessEnvironment(env);
    proc.start(program, args);
    if (!proc.waitForStarted(10000)) {
        if (error) *error = "Failed to start " + program + ": " + proc.errorString();
        return false;
    }
    if (!proc.waitForFinished(180000)) {
        proc.kill();
        if (error) *error = program + " timed out.";
        return false;
    }
    const QString out = QString::fromUtf8(proc.readAllStandardOutput());
    if (output) *output += "$ " + program + " " + args.join(' ') + "\n" + out;
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        if (error) *error = program + " failed (exit " + QString::number(proc.exitCode()) + ").";
        return false;
    }
    return true;
}

}  // namespace moduleexport
