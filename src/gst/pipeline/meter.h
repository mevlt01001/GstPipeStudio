// meter.h – gst.pipeline's own part, not its face: counts what flows through
// each plan element. Probes on every pad see buffers and segments; they change
// nothing. No GStreamer header. Destroy it only when the pipeline is at NULL:
// removing a probe does not wait for one that is running.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_PIPELINE_METER_H_
#define GPS_GST_PIPELINE_METER_H_

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "model/meter/meter.h"

struct _GstElement;
struct _GstMessage;
struct _GstPad;

namespace gps::gst {

class Meter {
 public:
  explicit Meter(_GstElement* pipeline);  // its clock tells the age of a buffer
  Meter(const Meter&) = delete;
  Meter& operator=(const Meter&) = delete;
  ~Meter();

  void Watch(const std::string& name,
             _GstElement* element);  // an element and the pads it has now
  void WatchPad(
      const std::string& name,
      _GstPad* pad);  // a pad that came later; one it has already is ignored
  void Qos(const std::string& name,
           _GstMessage* message);  // a name it does not watch is ignored
  std::int64_t Passed(_GstPad* pad) const;  // buffers since the beginning
  std::vector<model::MeterReading>
  Read();  // since the last read, in the order watched

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace gps::gst

#endif  // GPS_GST_PIPELINE_METER_H_
