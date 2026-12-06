// pipeline.h – a live GStreamer pipeline built from a Plan; no GStreamer header, so engine code stays GStreamer-free.
// Secret (C3): building elements, Request and Sometimes pads, linking them as they appear (pad-added), caps filters,
// state changes, bus messages and whom they belong to, EOS, teardown.
// Step 1: free pads stay free (no temporary ends, no ghost pads; docs/v3/step1-gst-pipeline.md marks the rest).
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "gst/base/log.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"

namespace gps::gst {

struct Options {
    model::ParamValues paramValues;  // run-time parameter -> text, written over the plan's own values
};

struct BuildError {
    std::string element;  // the plan element it belongs to, "" when none
    std::string message;
};

struct LinkRefusal {
    model::SrcPadKey src;
    model::SinkPadKey sink;
    std::string reason;
};

struct Snapshot {
    std::optional<BuildError> failure;          // the first problem a pad handler met after create()
    std::vector<model::SrcPadKey> missingPads;  // planned src pads that never appeared (see checkMissing)
    std::vector<model::SrcPadKey> freeSrcPads;  // src pads left without a link
    std::vector<LinkRefusal> refusedLinks;
};

struct BusEvent {
    enum class Kind { Eos, Warning, Error };
    Kind kind;
    std::string element;  // the plan element the message came from, even when a child inside it spoke
    std::string message;  // "<element>: <text>"
};

class LivePipeline {
public:
    struct CreateResult {
        std::unique_ptr<LivePipeline> pipeline;  // null when error is set
        std::optional<BuildError> error;
    };
    // Creates every element, writes values and parameters, links every pad that exists now. Pads that appear later
    // are linked as they come. A link GStreamer refuses is reported in snapshot(), not here.
    static CreateResult create(const model::Plan& plan, const Options& options, LogFn log = {});

    ~LivePipeline();  // stop()
    LivePipeline(const LivePipeline&) = delete;
    LivePipeline& operator=(const LivePipeline&) = delete;

    bool play();                                     // false when GStreamer refused at once; the bus tells why
    std::optional<BusEvent> pollBus(int timeoutMs);  // nullopt when nothing came in time
    bool sendEos();                                  // false, sending nothing, while the pipeline is still starting
    void checkMissing();                             // planned pads still absent now count as missing
    Snapshot snapshot() const;                       // safe from any thread
    void stop();                                     // NULL; afterwards no handler runs; idempotent

private:
    struct Impl;
    explicit LivePipeline(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

}  // namespace gps::gst
