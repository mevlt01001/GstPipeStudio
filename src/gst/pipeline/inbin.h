// inbin.h – gst.pipeline's own part for BinHost: a plan built into a bin that
// someone else owns. Free pads become the bin's ghost pads; state, bus and
// teardown stay the bin's. No GStreamer header.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_GST_PIPELINE_INBIN_H_
#define GPS_V3_GST_PIPELINE_INBIN_H_

#include <memory>
#include <variant>

#include "gst/base/log.h"
#include "gst/pipeline/pipeline.h"
#include "model/plan/plan.h"

struct _GstBin;

namespace gps::gst {

class InBin {
 public:
  // The plan's elements in bin, their values written, the pads that exist now
  // linked; later pads as they come.
  static std::variant<std::unique_ptr<InBin>, BuildError> Build(
      _GstBin* bin, const model::Plan& plan, LogFn log);
  InBin(const InBin&) = delete;
  InBin& operator=(const InBin&) = delete;
  ~InBin();  // disconnects its pad handlers; the elements stay the bin's

 private:
  explicit InBin(std::unique_ptr<LivePipeline::Impl> impl);
  std::unique_ptr<LivePipeline::Impl> impl_;
};

}  // namespace gps::gst

#endif  // GPS_V3_GST_PIPELINE_INBIN_H_
