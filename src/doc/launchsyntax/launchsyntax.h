// launchsyntax.h – a pipeline in the gst-launch language.
// Secret: its grammar (words, quotes, escapes, links, caps filters, names,
// brackets), how a value is written so that a shell and GStreamer read it back,
// and which pads a link means that names none. No GStreamer: a pipeline whose
// elements are not installed is read too. What surrounds a description in a
// pasted command is doc.launchtext's.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_LAUNCHSYNTAX_LAUNCHSYNTAX_H_
#define GPS_DOC_LAUNCHSYNTAX_LAUNCHSYNTAX_H_

#include <cstddef>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"

namespace gps::doc {

// ---- written

struct LaunchText {
  std::string text;  // "gst-launch-1.0 \", then one element a line
  std::vector<std::string> left_out;  // what the language cannot say, in words
};
LaunchText LaunchOf(const model::Plan& plan);

// ---- read

// What a description says, in its own order.
struct Described {
  struct Element {
    std::string name;  // "" when the text gives none
    std::string factory;
    // "sink_0::xpos" is a pad's.
    std::map<std::string, std::string> props;
  };
  struct End {
    std::size_t element = 0;  // which of elements
    std::string pad;          // "" when the text names none
  };
  struct Link {
    End src, sink;
    std::string caps;
  };
  std::vector<Element> elements;
  std::vector<Link> links;
};
struct LaunchMistake {
  std::size_t at = 0;  // the byte of the description it stands at
  std::string text;    // what is wrong and where, for a person
};
std::variant<Described, LaunchMistake> ReadLaunch(std::string_view description);

// An element's pads as the registry has them; none when it does not know it.
using TemplatesOf =
    std::function<std::vector<model::PadTemplateInfo>(const std::string&)>;

// The pads one link joins; the keys' elements are left empty.
struct Joined {
  model::SrcPadKey src;
  model::SinkPadKey sink;
  bool requested = false;  // src is a Request pad
  std::string sink_pad;    // its name: "sink_1" where sink is "sink_%u"
  // The text does not tell which of the pads that come later it is: only the
  // stream does.
  bool guess = false;
};
// The pads of every link, in the links' order. For an element that templates_of
// does not know they are the ones it usually has.
std::vector<Joined> PadsJoined(const Described& described,
                               const TemplatesOf& templates_of);

// As gst.parse reads it, but for the values: they are as the text has them.
model::Imported ImportedOf(const Described& described,
                           const TemplatesOf& templates_of = nullptr);

// ---- the same for whoever reads a description

// What it writes on one of an element's pads: "xpos" of "sink_0::xpos".
std::map<std::string, std::string> PadValues(const Described::Element& element,
                                             const std::string& pad);
// A sentence for each value it writes on a pad that no link goes to. linked:
// each element's sink pads that have one.
std::vector<std::string> LeftOut(
    const Described& described,
    const std::vector<std::set<std::string>>& linked);
// Which of count elements comes when, as the data flows through them; of
// several that could be next, the first. links: from and to, by their numbers.
std::vector<std::size_t> FlowOrder(
    std::size_t count,
    const std::vector<std::pair<std::size_t, std::size_t>>& links);
// The links' order in which those into one Request template come by their pads'
// numbers, which is how a plan says which is sink_0; the others keep their
// places.
struct SinkPad {
  model::SinkPadKey key;
  std::string name;  // "sink_1"
};
std::vector<std::size_t> PadOrder(const std::vector<SinkPad>& sinks);

}  // namespace gps::doc

#endif  // GPS_DOC_LAUNCHSYNTAX_LAUNCHSYNTAX_H_
