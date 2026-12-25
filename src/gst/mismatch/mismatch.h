// mismatch.h – finds the link at which a pipeline's formats did not meet.
// Secret: how it is traced. GStreamer only says "not-negotiated", in the name
// of the element whose thread it was, often far before the place: the caps that
// were sent and not taken are followed on, through what cannot change them, to
// the link that refuses them. A decoder that takes nothing at all only says
// that nothing behind it takes what it makes.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_MISMATCH_MISMATCH_H_
#define GPS_GST_MISMATCH_MISMATCH_H_

#include <memory>
#include <optional>
#include <vector>

#include "gst/base/gst.h"
#include "model/caps/caps.h"

namespace gps::gst {

struct PadUnref {
  void operator()(GstPad* pad) const { gst_object_unref(pad); }
};

struct BadLink {
  std::unique_ptr<GstPad, PadUnref> src, sink;
  std::vector<model::CapsStructure> given, asked;
  // An element on the way (a decoder) made this format itself: the place is
  // behind that one, and a converter in front of it would not help.
  bool of_its_own = false;
};

// Whether the message says that formats did not meet.
bool SaysNotNegotiated(GstMessage* error);

// The pads need not be linked yet: who it is, behind sink, that does not take
// what src gives.
BadLink WhoRefuses(GstPad* src, GstPad* sink, GstCaps* given);

// Follows what flows out of the element. nullopt: every link after it agreed,
// or nothing was sent yet. The pipeline is not stopped yet: its pads lose their
// caps then.
std::optional<BadLink> FindBadLink(GstElement* element);

}  // namespace gps::gst

#endif  // GPS_GST_MISMATCH_MISMATCH_H_
