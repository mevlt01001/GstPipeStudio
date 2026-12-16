// frames.h – gst.pipeline's own part: the frames a host program gives to and
// takes from a live pipeline. Secret (C51): each host port is an appsrc or a
// fakesink in the plan, driven by its signals and properties; how a buffer is
// made and read. No GStreamer header. Destroy it only when the pipeline is at
// NULL.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_GST_PIPELINE_FRAMES_H_
#define GPS_V3_GST_PIPELINE_FRAMES_H_

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "gst/pipeline/pipeline.h"
#include "model/plan/plan.h"

struct _GstElement;

namespace gps::gst {

class Frames {
 public:
  // Adds the ports' elements and links to plan, which is built next.
  Frames(const std::vector<HostPort>& ports, model::Plan& plan);
  Frames(const Frames&) = delete;
  Frames& operator=(const Frames&) = delete;
  ~Frames();

  bool owns(const std::string& element)
      const;  // a plan element that is one of the ports' ends
  void attach(const std::function<_GstElement*(const std::string&)>&
                  by_name);  // the plan is built: the ends are live now

  std::optional<std::string> push(const std::string& port, const Frame& frame);
  void OnFrame(const std::string& port, FrameFn fn);
  void end();  // no more frames come in

 private:
  struct Port;
  std::map<std::string, std::unique_ptr<Port>> ports_;
};

}  // namespace gps::gst

#endif  // GPS_V3_GST_PIPELINE_FRAMES_H_
