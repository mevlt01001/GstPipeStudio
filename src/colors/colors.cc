// colors.cc – see colors.h. A neutral graphite or paper, GStreamer's blue for
// designing, NVIDIA's green for running, GStreamer's red for errors.
// SPDX-License-Identifier: MIT
#include "colors/colors.h"

namespace gps::colors {

const Roles<const char*>& Dark() {
  static constexpr Roles<const char*> kDark{
      .background = "#111214",
      .panel = "#17191c",
      .raised = "#1f2226",
      .box = "#1f2226",
      .line = "#2a2e33",
      .outline = "#3a3f46",
      .line_strong = "#6b717a",
      .text = "#e7e9ec",
      .muted = "#9aa0a8",
      .disabled = "#5d636b",
      .accent = "#8c8cff",
      .accent_hover = "#a5a5ff",
      .accent_soft = "#25264a",
      .on_accent = "#0c0c2e",
      .run = "#76b900",
      .on_run = "#0b1400",
      .live = "#8fd400",
      .error = "#ff6b6b",
      .warning = "#f2b54a",
      .warning_soft = "#33290f",
      .grid = "#24272c",
      .element_header = "#17191c",
      .template_header = "#25264a",
      .link = "#6b717a",
      .selection = "#25264a",
      .nvidia = "#76b900",
      .sink = "#4fc3c7",
      .codec = "#d79bff",
      .code_keyword = "#c4a5ff",
      .code_text = "#9fd49a",
      .code_number = "#f2b54a",
      .code_name = "#ec9bf5",
      .note = "#2b2718",
      .note_ink = "#e6cf8a",
  };
  return kDark;
}

const Roles<const char*>& Light() {
  static constexpr Roles<const char*> kLight{
      .background = "#f4f5f7",
      .panel = "#ffffff",
      .raised = "#ffffff",
      .box = "#eceef2",
      .line = "#dee1e6",
      .outline = "#c4c9d1",
      .line_strong = "#868b94",
      .text = "#181a1f",
      .muted = "#575c66",
      .disabled = "#9ea3ab",
      .accent = "#3232cc",
      .accent_hover = "#2828a8",
      .accent_soft = "#e3e3fa",
      .on_accent = "#ffffff",
      .run = "#76b900",
      .on_run = "#0b1400",
      .live = "#4f7d00",
      .error = "#c81e1e",
      .warning = "#8a5a00",
      .warning_soft = "#fbf0d4",
      .grid = "#d9dce2",
      .element_header = "#ffffff",
      .template_header = "#e3e3fa",
      .link = "#868b94",
      .selection = "#e3e3fa",
      .nvidia = "#76b900",
      .sink = "#0e7a80",
      .codec = "#8c2fb8",
      .code_keyword = "#6a35c9",
      .code_text = "#2a6e2f",
      .code_number = "#8a5a00",
      .code_name = "#8c2f9b",
      .note = "#fbf5dd",
      .note_ink = "#6b5608",
  };
  return kLight;
}

}  // namespace gps::colors
