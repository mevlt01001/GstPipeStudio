// pipeline.h – a live GStreamer pipeline built from a Plan; no GStreamer header, so engine code stays GStreamer-free.
// Secret (C3): building elements, Request and Sometimes pads, linking them as they appear (pad-added), caps filters,
// state changes, bus messages and whom they belong to, EOS, teardown, the pad probes that count what flows.
// Free src pads stay free (a run), get a temporary end (a validation) or become ghost pads of the bin (BinHost).
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "gst/base/log.h"
#include "model/caps/caps.h"
#include "model/meter/meter.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"

namespace gps::gst {

enum class FreePadMode {
    Free,          // a free src pad stays free and is listed in Snapshot::freeSrcPads (a run refuses it)
    TemporaryEnd,  // a free or refused src pad gets queue ! typefind ! fakesink, which reads its caps (a validation)
    GhostFreeSrc,  // a free or refused src pad becomes the bin's ghost pad "<element>_<pad>" (BinHost)
};

struct Options {
    model::ParamValues paramValues;  // run-time parameter -> text, written over the plan's own values
    FreePadMode freePads = FreePadMode::Free;
    bool meter = false;  // count what flows through every plan element, for readMeter()
};

struct BuildError {
    std::string element;  // the plan element it belongs to, "" when none
    std::string message;
};

struct LinkRefusal {
    model::SrcPadKey src;
    model::SinkPadKey sink;
    std::string reason;
    bool atSink = false;  // the sink pad could not be had at all; otherwise GStreamer refused the pair
};

struct Snapshot {
    std::optional<BuildError> failure;          // the first problem a pad handler met after create()
    std::vector<model::SrcPadKey> missingPads;  // planned src pads that never appeared (see checkMissing)
    std::vector<model::SrcPadKey> freeSrcPads;  // src pads left without a link
    std::vector<LinkRefusal> refusedLinks;
};

struct BusEvent {
    enum class Kind { Eos, Warning, Error, AsyncDone, UnknownData };  // AsyncDone: the pipeline's own, prerolled
    Kind kind;                                                        // UnknownData: a temporary end could not type its data
    std::string element;  // the plan element the message came from, even when a child inside it spoke
    std::string text;     // GStreamer's words
    std::string message;  // "<element>: <text>"
};

struct PadState {
    std::string element, pad, identity, templateName;  // identity: padText() of a src pad; a sink's name, or its template if Request
    model::PadPresence presence = model::PadPresence::Always;
    bool isSrc = false, linked = false, temporaryEnd = false, unknownData = false;
    std::string caps, allowed;
    std::vector<model::CapsStructure> allowedStructures;
};

struct Readiness {
    bool endsHaveCaps = false;              // every temporary end that is not a dead end has seen a buffer's caps
    bool allLinkedPadsHaveCaps = false;     // and both sides of every link have negotiated caps
    bool allPlannedLinksConnected = false;  // every planned link exists, every Sometimes-src element made a pad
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
    void start();                                    // PAUSED, then PLAYING; a validation's start (see isLive)
    bool isLive() const;                             // start() found a live pipeline (no preroll)
    std::optional<BusEvent> pollBus(int timeoutMs);  // nullopt when nothing came in time
    bool sendEos();                                  // false, sending nothing, while the pipeline is still starting
    void checkMissing();                             // planned pads still absent now count as missing
    Snapshot snapshot() const;                       // safe from any thread
    Readiness readiness() const;                     // safe from any thread
    std::vector<PadState> pads() const;              // every pad in plan order, src before sink; read it before stop()
    std::vector<model::MeterReading> readMeter();    // since the last call, plan order; empty without Options::meter
    void stop();                                     // NULL; afterwards no handler runs; idempotent

private:
    friend class InBin;
    struct Impl;
    explicit LivePipeline(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

}  // namespace gps::gst
