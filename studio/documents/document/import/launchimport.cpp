// launchimport.cpp – see launchimport.h.
#include "launchimport.h"

#include "contract.h"
#include "helperclient.h"
#include "wire.h"

bool LaunchImport::start(QObject* context, const HelperPaths& helpers, const QString& description, const QString& path,
                         std::function<void(const QString&)> log, std::function<void(const LaunchImport&)> done) {
    if (helpers.helper("gps-import").isEmpty()) return false;
    HelperClient::run(context, helpers, "gps-import", {"--output", path, "--probe-ms", "1000", description.trimmed()},
                      13000, std::move(log),
                      [path, done = std::move(done)](const HelperResult& result) {
        LaunchImport out;
        gps::ImportReply reply;
        reply.status.clear();
        const bool answered = result.read(&reply);
        if (reply.status != "ok") {
            out.error = answered ? fromStd(reply.message) : QString("gps-import did not answer");
            return done(out);
        }
        out.ok = true;
        out.path = path;
        out.summary = QString("Imported native pipeline %1: %2 elements, %3 links").arg(fromStd(reply.nativeName)).arg(reply.elements).arg(reply.links);
        for (const std::string& warning : reply.warnings) out.warnings << fromStd(warning);
        done(out);
    });
    return true;
}
