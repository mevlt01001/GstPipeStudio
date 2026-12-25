// ending.h – gst.pipeline's own part: brings a playing pipeline to its end, so
// that what it writes is whole.
// Secret: who has to hear of the end and how (each source by itself, what would
// repeat one picture for ever, who is held up by a waiting sink or mixer), and
// what tells that it still gets on.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_PIPELINE_ENDING_H_
#define GPS_GST_PIPELINE_ENDING_H_

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "gst/pipeline/pipeline.h"

struct _GstElement;

namespace gps::gst {

class Ender {
 public:
  using Nodes = std::vector<std::pair<std::string, _GstElement*>>;
  // Both outlive it, and are looked at from the first call on.
  Ender(_GstElement* const& pipeline, const Nodes& nodes);
  Ender(const Ender&) = delete;
  Ender& operator=(const Ender&) = delete;
  ~Ender();

  void Open();     // the pipeline is asked to play: an end gets through
  void Refused();  // and it does not play
  // Before a pause; false: a source has yet to take its end, and never would.
  bool Close();
  // true: the end is sent, now or before.
  bool Send(const std::function<void(const std::string&)>& say);
  // The sources that had given nothing when it was sent.
  std::set<std::string> Silent() const;
  // Those that had given nothing when Send() was last asked. Empty when the
  // pipeline does not play: what failed says why.
  std::set<std::string> NotBegun() const;
  // Before the pipeline is stopped: every source has given on the end it took,
  // and none is held up any more.
  void Finish();
  Ending Progress() const;

  struct State;

 private:
  _GstElement* const& pipeline_;
  const Nodes& nodes_;
  std::shared_ptr<State> state_;  // the sources' threads hold it too
};

}  // namespace gps::gst

#endif  // GPS_GST_PIPELINE_ENDING_H_
