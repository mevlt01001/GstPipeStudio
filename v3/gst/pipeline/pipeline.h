// pipeline.h – a live GStreamer pipeline built from a Plan; no GStreamer
// header, so engine code stays GStreamer-free. Secret (C3): building elements,
// Request and Sometimes pads, linking them as they appear (pad-added), caps
// filters, state changes, bus messages and whom they belong to, EOS, teardown,
// the pad probes that count what flows. Free src pads stay free (a run), get a
// temporary end (a validation) or become ghost pads of the bin (BinHost); a
// host program gives and takes frames at the free pads it names (frames.h,
// C51).
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_GST_PIPELINE_PIPELINE_H_
#define GPS_V3_GST_PIPELINE_PIPELINE_H_

#include <cstddef>
#include <cstdint>
#include <functional>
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
  Free,  // a free src pad stays free and is listed in Snapshot::freeSrcPads (a
         // run refuses it)
  TemporaryEnd,  // a free or refused src pad gets queue ! typefind ! fakesink,
                 // which reads its caps (a validation)
  GhostFree,  // a free or refused src pad, and a free Always sink pad, becomes
              // the bin's ghost pad model::openName (BinHost)
};

// A free Always pad the host program uses itself: it gives frames to a sink pad
// and takes them from a src pad.
struct HostPort {
  std::string name, element, pad;
  bool isSrc = false;
  std::string caps;  // a sink pad's, used when they are one exact format;
                     // otherwise the first frame must tell
};

struct Frame {  // the data is valid during the call only
  const std::uint8_t* data = nullptr;
  std::size_t size = 0;
  std::uint64_t ptsNs = 0, durationNs = 0;  // durationNs 0: not known
  std::string caps;                         // to push: "" = as before
};
using FrameFn = std::function<void(const Frame&)>;

struct Options {
  model::ParamValues paramValues;  // run-time parameter -> text, written over
                                   // the plan's own values
  FreePadMode freePads = FreePadMode::Free;
  std::vector<HostPort> hostPorts{};
  bool meter =
      false;  // count what flows through every plan element, for readMeter()
};

struct BuildError {
  std::string element;  // the plan element it belongs to, "" when none
  std::string message;
};

struct LinkRefusal {
  model::SrcPadKey src;
  model::SinkPadKey sink;
  std::string reason;
  bool atSink = false;  // the sink pad could not be had at all; otherwise
                        // GStreamer refused the pair
};

struct Snapshot {
  std::optional<BuildError>
      failure;  // the first problem a pad handler met after create()
  std::vector<model::SrcPadKey>
      missingPads;  // planned src pads that never appeared (see checkMissing)
  std::vector<model::SrcPadKey> freeSrcPads;  // src pads left without a link
  std::vector<LinkRefusal> refusedLinks;
};

struct BusEvent {
  enum class Kind {
    Eos,
    Warning,
    Error,
    AsyncDone,
    UnknownData
  };  // AsyncDone: the pipeline's own, prerolled
  Kind kind;            // UnknownData: a temporary end could not type its data
  std::string element;  // the plan element the message came from, even when a
                        // child inside it spoke
  std::string text;     // GStreamer's words
  std::string message;  // "<element>: <text>"
};

struct PadState {
  std::string element, pad, identity,
      templateName;  // identity: padText() of a src pad; a sink's name, or its
                     // template if Request
  model::PadPresence presence = model::PadPresence::Always;
  bool isSrc = false, linked = false, temporaryEnd = false, unknownData = false;
  std::string caps, allowed;
  std::vector<model::CapsStructure> allowedStructures;
};

struct Readiness {
  bool endsHaveCaps = false;  // every temporary end that is not a dead end has
                              // seen a buffer's caps
  bool allLinkedPadsHaveCaps =
      false;  // and both sides of every link have negotiated caps
  bool allPlannedLinksConnected = false;  // every planned link exists, every
                                          // Sometimes-src element made a pad
};

class LivePipeline {
 public:
  struct CreateResult {
    std::unique_ptr<LivePipeline> pipeline;  // null when error is set
    std::optional<BuildError> error;
  };
  // Creates every element, writes values and parameters, links every pad that
  // exists now. Pads that appear later are linked as they come. A link
  // GStreamer refuses is reported in snapshot(), not here.
  static CreateResult create(const model::Plan& plan, const Options& options,
                             LogFn log = {});

  ~LivePipeline();  // stop()
  LivePipeline(const LivePipeline&) = delete;
  LivePipeline& operator=(const LivePipeline&) = delete;

  bool play();   // false when GStreamer refused at once; the bus tells why
  bool pause();  // the same
  void start();  // PAUSED, then PLAYING; a validation's start (see isLive)
  bool isLive() const;  // start() found a live pipeline (no preroll)
  std::optional<BusEvent> pollBus(
      int timeoutMs);  // nullopt when nothing came in time
  bool sendEos();  // false while the pipeline is still starting: ask again (the
                   // host's own ports have ended already, that is no harm)
  void checkMissing();        // planned pads still absent now count as missing
  Snapshot snapshot() const;  // safe from any thread
  Readiness readiness() const;  // safe from any thread
  std::vector<PadState> pads()
      const;  // every pad in plan order, src before sink; read it before stop()
  std::vector<model::MeterReading>
  readMeter();  // since the last call, plan order; empty without Options::meter

  std::optional<std::string> setParam(
      const std::string& name,
      const std::string& text);  // why not; at any time
  std::optional<std::string> param(
      const std::string& name) const;  // its value now; nullopt: unknown
  std::optional<std::string> push(
      const std::string& sinkPort,
      const Frame& frame);  // why not; from any thread
  void onFrame(const std::string& srcPort,
               FrameFn fn);  // called on a GStreamer thread, not after stop();
                             // empty: nobody

  void stop();  // NULL; afterwards no handler runs; idempotent

 private:
  friend class InBin;
  struct Impl;
  explicit LivePipeline(std::unique_ptr<Impl> impl);
  std::unique_ptr<Impl> impl_;
};

}  // namespace gps::gst

#endif  // GPS_V3_GST_PIPELINE_PIPELINE_H_
