// standin.h – keeps a pipeline that is only looked at from writing a file or
// sending anything.
// Secret: which elements write or send, and what is left of one meanwhile. It
// stays in its place with its name, pads and values, but of its own work
// nothing is done: only what every sink does for the clock and the first
// picture. What it accepts is still what is checked. What another element
// writes on the side (a playlist, the notes of a first pass, a copy of the raw
// pictures) goes to a folder that is deleted, or is not written. A loudspeaker
// or another device is opened, as a run would stop where it cannot be, and is
// given nothing.
// Let through is what a camera's source sends back to the camera, for it asks
// for the pictures, and the model nvinfer makes and keeps: the first check
// makes it. An element that writes or sends, and says so neither in its class
// nor by a property, is not known here: an add-on does in its own code what it
// wants.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_STANDIN_STANDIN_H_
#define GPS_GST_STANDIN_STANDIN_H_

#include <memory>
#include <string>
#include <vector>

struct _GstElement;

namespace gps::gst {

// Lives longer than the pipeline.
class StandIns {
 public:
  struct Problem {
    std::string element;  // of the pipeline itself: it is there or in it
    std::string message;  // "filesink_1 has no file: set its location"
  };

  StandIns();
  ~StandIns();
  StandIns(const StandIns&) = delete;
  StandIns& operator=(const StandIns&) = delete;

  // Once, before it plays: what is in it, at any depth, and what comes later.
  void Watch(_GstElement* pipeline);

  // Where a run would stop: no place to write to is named, its folder is not
  // there, it cannot be written. Known once the elements have started.
  std::vector<Problem> Problems() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace gps::gst

#endif  // GPS_GST_STANDIN_STANDIN_H_
