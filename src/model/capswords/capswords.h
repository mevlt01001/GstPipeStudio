// capswords.h – says fixed caps in a person's words.
// Secret: which of the many fields matter at a glance (the size, the format,
// the rate, whose memory), and how each is written.
// SPDX-License-Identifier: MIT
#ifndef GPS_MODEL_CAPSWORDS_CAPSWORDS_H_
#define GPS_MODEL_CAPSWORDS_CAPSWORDS_H_

#include <string>
#include <utility>
#include <vector>

namespace gps::model {

struct CapsWords {
  // At a glance, at most four short lines: "1280×720", "NV12", "30 fps",
  // "NVMM memory".
  std::vector<std::string> brief;
  // Everything: {"Size", "1280×720"}, …; a field with no name of ours has its
  // own.
  std::vector<std::pair<std::string, std::string>> all;
};

// Of the caps' first structure, as GStreamer writes it
// ("video/x-raw(memory:NVMM), format=(string)NV12, …"). Nothing for "".
CapsWords WordsOf(const std::string& caps);

// What a media type is: "H.264" for video/x-h264; one with no name of ours is
// its own.
std::string MediaWords(const std::string& type);

}  // namespace gps::model

#endif  // GPS_MODEL_CAPSWORDS_CAPSWORDS_H_
