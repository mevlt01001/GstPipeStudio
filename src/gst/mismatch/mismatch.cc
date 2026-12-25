// mismatch.cc – see mismatch.h.
// SPDX-License-Identifier: MIT
#include "gst/mismatch/mismatch.h"

#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include <gst/base/gstbasetransform.h>
#include <gst/gst.h>

#include "gst/value/value.h"

namespace gps::gst {
namespace {

struct CapsUnref {
  void operator()(GstCaps* caps) const { gst_caps_unref(caps); }
};
struct ElementUnref {
  void operator()(GstElement* element) const { gst_object_unref(element); }
};
using Pad = std::unique_ptr<GstPad, PadUnref>;
using Caps = std::unique_ptr<GstCaps, CapsUnref>;
using Element = std::unique_ptr<GstElement, ElementUnref>;

std::vector<Pad> SrcPadsOf(GstElement* element) {
  std::vector<Pad> out;
  GST_OBJECT_LOCK(element);
  for (GList* l = element->srcpads; l; l = l->next) {
    out.emplace_back(GST_PAD(gst_object_ref(l->data)));
  }
  GST_OBJECT_UNLOCK(element);
  return out;
}

// What the element makes of these caps at its src pads; null: it is one that
// ends them (a decoder), and what comes out is of its own making.
Caps Through(GstElement* element, GstPad* sink, GstCaps* caps) {
  if (GST_IS_BASE_TRANSFORM(element)) {
    const auto* transform = GST_BASE_TRANSFORM_GET_CLASS(element);
    if (transform->transform_caps) {
      return Caps(transform->transform_caps(GST_BASE_TRANSFORM(element),
                                            GST_PAD_SINK, caps, nullptr));
    }
  }
  return Caps(GST_PAD_IS_PROXY_CAPS(sink) ? gst_caps_ref(caps) : nullptr);
}

BadLink Bad(GstPad* src, GstPad* sink, GstCaps* given) {
  const Caps asked(gst_pad_query_caps(sink, nullptr));
  return {Pad(GST_PAD(gst_object_ref(src))), Pad(GST_PAD(gst_object_ref(sink))),
          Structures(given), Structures(asked.get())};
}

// What an element that ends the format it is given can make at this pad.
Caps Makes(GstPad* src) {
  Caps now(gst_pad_query_caps(src, nullptr));
  if (!gst_caps_is_empty(now.get())) return now;
  return Caps(gst_pad_get_pad_template_caps(src));
}

// given left src and was not taken: the link that refuses it, here or further
// on. Links have no cycle, so this ends.
BadLink Follow(GstPad* src, GstPad* sink, GstCaps* given) {
  const Element element(gst_pad_get_parent_element(sink));
  const Caps on(element ? Through(element.get(), sink, given) : nullptr);
  const bool goes_on = on && !gst_caps_is_empty(on.get());
  const Caps here(gst_pad_query_caps(sink, nullptr));
  if (element && (goes_on || gst_caps_is_empty(here.get()))) {
    for (const Pad& next : SrcPadsOf(element.get())) {
      const Pad after(gst_pad_get_peer(next.get()));
      if (!after) continue;
      const Caps out =
          goes_on ? Caps(gst_caps_ref(on.get())) : Makes(next.get());
      const Caps asked(gst_pad_query_caps(after.get(), nullptr));
      if (!gst_caps_can_intersect(out.get(), asked.get())) {
        BadLink bad = Follow(next.get(), after.get(), out.get());
        if (!goes_on) bad.of_its_own = true;
        return bad;
      }
    }
  }
  return Bad(src, sink, given);
}

std::optional<BadLink> Look(GstElement* element, std::set<GstElement*>& seen) {
  if (!seen.insert(element).second) return std::nullopt;
  for (const Pad& src : SrcPadsOf(element)) {
    const Pad sink(gst_pad_get_peer(src.get()));
    if (!sink) continue;
    const Caps sent(gst_pad_get_current_caps(src.get()));
    const Caps taken(gst_pad_get_current_caps(sink.get()));
    if (sent && taken && gst_caps_is_equal(sent.get(), taken.get())) {
      const Element next(gst_pad_get_parent_element(sink.get()));
      if (auto bad = next ? Look(next.get(), seen) : std::nullopt) return bad;
      continue;
    }
    if (sent) return Follow(src.get(), sink.get(), sent.get());
    // Nothing was sent: could anything have been?
    const Caps possible(gst_pad_query_caps(src.get(), nullptr));
    const Caps asked(gst_pad_query_caps(sink.get(), nullptr));
    if (!gst_caps_can_intersect(possible.get(), asked.get())) {
      return Follow(src.get(), sink.get(), possible.get());
    }
  }
  return std::nullopt;
}

}  // namespace

bool SaysNotNegotiated(GstMessage* error) {
  const GstStructure* details = nullptr;
  gst_message_parse_error_details(error, &details);
  int flow = GST_FLOW_OK;
  if (details && gst_structure_get_int(details, "flow-return", &flow)) {
    return flow == GST_FLOW_NOT_NEGOTIATED;
  }
  GError* why = nullptr;
  gst_message_parse_error(error, &why, nullptr);
  const bool says =
      g_error_matches(why, GST_CORE_ERROR, GST_CORE_ERROR_NEGOTIATION) ||
      g_error_matches(why, GST_STREAM_ERROR, GST_STREAM_ERROR_FORMAT);
  g_clear_error(&why);
  return says;
}

BadLink WhoRefuses(GstPad* src, GstPad* sink, GstCaps* given) {
  return Follow(src, sink, given);
}

std::optional<BadLink> FindBadLink(GstElement* element) {
  std::set<GstElement*> seen;
  return Look(element, seen);
}

}  // namespace gps::gst
