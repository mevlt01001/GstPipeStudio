// pipeline.h – a live GStreamer pipeline built from a Plan; no GStreamer
// header, so engine code stays GStreamer-free.
// Secret: building elements, Request and Sometimes pads, linking them as they
// appear (pad-added), caps filters, state changes, bus messages and whom they
// belong to, EOS, teardown, the pad probes that count what flows. Free src pads
// stay free (a run), get a temporary end (a validation) or become ghost pads of
// the bin (BinHost); a host program gives and takes frames at the free pads it
// names (frames.h).
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_PIPELINE_PIPELINE_H_
#define GPS_GST_PIPELINE_PIPELINE_H_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "gst/base/log.h"
#include "model/caps/caps.h"
#include "model/meter/meter.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/packages/packages.h"

struct _GstElement;

namespace gps::gst {

enum class FreePadMode {
  kFree,  // a free src pad stays free and is listed in Snapshot::free_src_pads
          // (a run refuses it)
  kTemporaryEnd,  // a free or refused src pad gets queue ! typefind ! fakesink,
                  // which reads its caps (a validation)
  kGhostFree,  // a free or refused src pad, and a free Always sink pad, becomes
               // the bin's ghost pad model::OpenName (BinHost)
};

// A free Always pad the host program uses itself: it gives frames to a sink pad
// and takes them from a src pad.
struct HostPort {
  std::string name, element, pad;
  bool is_src = false;
  std::string caps;  // a sink pad's, used when they are one exact format;
                     // otherwise the first frame must tell
};

struct Frame {  // the data is valid during the call only
  const std::uint8_t* data = nullptr;
  std::size_t size = 0;
  std::uint64_t pts_ns = 0, duration_ns = 0;  // duration_ns 0: not known
  std::string caps;                           // to push: "" = as before
};
using FrameFn = std::function<void(const Frame&)>;

struct Options {
  model::ParamValues param_values;  // run-time parameter -> text, written over
                                    // the plan's own values
  FreePadMode free_pads = FreePadMode::kFree;
  std::vector<HostPort> host_ports{};
  // Given the pipeline while it is still empty: what must see every element
  // come (gst.standin) or every message (gst.unseen) begins there.
  std::function<void(_GstElement*)> with_pipeline{};
  bool meter =
      false;  // count what flows through every plan element, for ReadMeter()
};

struct BuildError {
  std::string element;  // the plan element it belongs to, "" when none
  std::string message;
  std::vector<os::Absent> absent{};  // what the plan needs and is not installed
};

// The link at which the formats did not meet.
struct Disagreement {
  model::SrcPadKey src;
  std::string
      message;  // "scale gives I420, but the link behind it asks for RGB"
  std::vector<std::string> between;  // installed factories that turn one into
                                     // the other, the usual one first
  bool before_caps = false;          // the caps on the link ask, not an element
};

struct LinkRefusal {
  model::SrcPadKey src;
  model::SinkPadKey sink;
  std::string reason;
  bool at_sink = false;  // the sink pad could not be had at all; otherwise
                         // GStreamer refused the pair
  std::vector<std::string> between{};  // see Disagreement
  bool before_caps = false;
  // Nothing is wrong at this link: it was refused for one further on.
  std::optional<Disagreement> further_on{};
};

struct Snapshot {
  std::optional<BuildError>
      failure;  // the first problem a pad handler met after Create()
  std::vector<model::SrcPadKey>
      missing_pads;  // planned src pads that never appeared (see CheckMissing)
  std::vector<model::SrcPadKey>
      free_src_pads;  // src pads left without a link, but for spare ones
  std::vector<LinkRefusal> refused_links;
};

struct BusEvent {
  enum class Kind {
    kEos,
    kWarning,
    kError,
    kAsyncDone,
    kUnknownData
  };  // kAsyncDone: the pipeline's own, prerolled
  Kind kind;            // kUnknownData: a temporary end could not type its data
  std::string element;  // the plan element the message came from, even when a
                        // child inside it spoke
  std::string text;     // GStreamer's words
  std::string message;  // "<element>: <text>"
  std::optional<Disagreement> disagreement{};  // what is behind an error that
                                               // says "not-negotiated"
  bool window_closed = false;  // the error is only that the user closed the
                               // window the video was shown in
};

struct PadState {
  std::string element, pad, identity,
      template_name;  // identity: PadText() of a src pad; a sink's name, or its
                      // template if Request
  model::PadPresence presence = model::PadPresence::kAlways;
  bool is_src = false, linked = false, temporary_end = false,
       unknown_data = false;
  // It came by itself beside an output that is linked, and the plan does not
  // name it: a camera's sound, a film's second language. GStreamer goes on
  // without it.
  bool spare = false;
  std::int64_t passed = -1;  // buffers since the start; negative: not counted
                             // (Options::meter)
  std::string caps, allowed;
  std::vector<model::CapsStructure> allowed_structures;
};

struct Readiness {
  bool ends_have_caps = false;  // every temporary end that is not a dead end
                                // has seen a buffer's caps
  bool all_linked_pads_have_caps =
      false;  // and both sides of every link have negotiated caps
  bool all_planned_links_connected = false;  // every planned link exists, every
                                             // Sometimes-src element made a pad
  int negotiated = 0;  // linked pads that have caps: it grows while the
                       // pipeline still gets somewhere
};

// How an end sent with SendEos() gets on.
struct Ending {
  std::uint64_t arrived = 0;  // grows while anything still moves towards a
                              // sink that writes a file or takes what comes at
                              // once
  bool sources_ended = true;  // each has sent its last one
  std::string writes;  // the first element that is still writing a file, ""
                       // none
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
  static CreateResult Create(const model::Plan& plan, const Options& options,
                             LogFn log = {});

  ~LivePipeline();  // Stop()
  LivePipeline(const LivePipeline&) = delete;
  LivePipeline& operator=(const LivePipeline&) = delete;

  // These are false when GStreamer refused at once; the bus tells why, unless
  // the element said nothing.
  bool Play();
  bool Pause();  // false too when a source does not take the end it was sent
  bool Start();  // PAUSED, then PLAYING; a validation's start (see IsLive)
  // After a refusal nobody explained: each is asked again, alone, and the one
  // that refuses is named; "" none. Then there is only Stop().
  std::string Refusing();
  bool IsLive() const;  // Start() found a live pipeline (no preroll)
  std::optional<BusEvent> PollBus(
      int timeout_ms);  // nullopt when nothing came in time
  // Its sources send no more, what is under way is finished: ending() tells,
  // then the bus. false: it is paused, or nothing has come out of a source yet
  // (the host's own ports have ended already, that is no harm); ask again.
  bool SendEos();
  Ending ending() const;  // how far that has come
  // Planned pads still absent now count as missing. nothing_came: it is given
  // up before any source gave anything (SendEos() false); what would have come
  // out of those behind it nobody can know.
  void CheckMissing(bool nothing_came = false);
  Snapshot snapshot() const;    // safe from any thread
  Readiness readiness() const;  // safe from any thread
  std::vector<PadState> pads()
      const;  // every pad in plan order, src before sink; read it before Stop()
  std::vector<model::MeterReading>
  ReadMeter();  // since the last call, plan order; empty without Options::meter

  std::optional<std::string> SetParam(
      const std::string& name,
      const std::string& text);  // why not; at any time
  std::optional<std::string> param(
      const std::string& name) const;  // its value now; nullopt: unknown
  std::optional<std::string> Push(
      const std::string& sink_port,
      const Frame& frame);  // why not; from any thread
  void OnFrame(const std::string& src_port,
               FrameFn fn);  // called on a GStreamer thread, not after Stop();
                             // empty: nobody

  void Stop();  // NULL; afterwards no handler runs; idempotent

 private:
  friend class InBin;
  struct Impl;
  explicit LivePipeline(std::unique_ptr<Impl> impl);
  std::unique_ptr<Impl> impl_;
};

}  // namespace gps::gst

#endif  // GPS_GST_PIPELINE_PIPELINE_H_
