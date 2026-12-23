// unseen.h – keeps a pipeline's video sinks from opening a window on the
// screen.
// Secret (C74): how a sink asks for the window it draws in, and what it is
// given: an X window that is never shown. The sink works as it always does, so
// what it accepts is still what is checked. A sink that draws through Wayland
// itself (waylandsink; glimagesink there) is left to open its own.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_GST_UNSEEN_UNSEEN_H_
#define GPS_V3_GST_UNSEEN_UNSEEN_H_

#include <memory>

struct _GstBus;

namespace gps::gst {

// Lives longer than the pipeline: its windows go with it.
class Unseen {
 public:
  Unseen();
  ~Unseen();
  Unseen(const Unseen&) = delete;
  Unseen& operator=(const Unseen&) = delete;

  void Watch(_GstBus* bus);  // once; takes the bus's sync handler

  int Windows() const;  // given so far

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace gps::gst

#endif  // GPS_V3_GST_UNSEEN_UNSEEN_H_
