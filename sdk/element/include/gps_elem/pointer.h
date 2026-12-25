// pointer.h – the mouse and the keys over the window the video is shown in, as they come back up the pipeline.
// Every screen of GStreamer tells them its own way (a wheel is a button to one, a scroll to another); here they are one.
// SPDX-License-Identifier: MIT
#pragma once

#include <gst/gst.h>
#include <gst/video/navigation.h>

#include <optional>
#include <string>

namespace gps::elem {

struct Pointer {
    enum class Kind { Move, Press, Release, Wheel, Key };
    Kind kind = Kind::Move;
    double x = 0, y = 0;  // in the picture as it is where the element stands
    int button = 0;       // Press, Release: 1 left, 2 middle, 3 right
    double steps = 0;     // Wheel: above 0 away from the user (up), below 0 towards them
    std::string key;      // Key: "space", "plus", "a"; when it goes down
};

// nullopt: the event is about something else.
inline std::optional<Pointer> pointerOf(GstEvent* event) {
    constexpr int kWheelUp = 4, kWheelDown = 5, kWheelLeft = 6, kWheelRight = 7;
    Pointer p;
    const gchar* key = nullptr;
    gdouble sideways = 0;
    switch (gst_navigation_event_get_type(event)) {
        case GST_NAVIGATION_EVENT_MOUSE_MOVE:
            if (!gst_navigation_event_parse_mouse_move_event(event, &p.x, &p.y)) return std::nullopt;
            return p;
        case GST_NAVIGATION_EVENT_MOUSE_SCROLL:
            p.kind = Pointer::Kind::Wheel;
            if (!gst_navigation_event_parse_mouse_scroll_event(event, &p.x, &p.y, &sideways, &p.steps) || p.steps == 0) {
                return std::nullopt;
            }
            return p;
        case GST_NAVIGATION_EVENT_MOUSE_BUTTON_PRESS:
        case GST_NAVIGATION_EVENT_MOUSE_BUTTON_RELEASE: {
            if (!gst_navigation_event_parse_mouse_button_event(event, &p.button, &p.x, &p.y)) return std::nullopt;
            const bool down = gst_navigation_event_get_type(event) == GST_NAVIGATION_EVENT_MOUSE_BUTTON_PRESS;
            p.kind = down ? Pointer::Kind::Press : Pointer::Kind::Release;
            if (p.button < kWheelUp || p.button > kWheelRight) return p;
            if (!down || p.button == kWheelLeft || p.button == kWheelRight) return std::nullopt;
            p.kind = Pointer::Kind::Wheel;
            p.steps = p.button == kWheelDown ? -1 : 1;
            p.button = 0;
            return p;
        }
        case GST_NAVIGATION_EVENT_KEY_PRESS:
            p.kind = Pointer::Kind::Key;
            if (!gst_navigation_event_parse_key_event(event, &key) || !key) return std::nullopt;
            p.key = key;
            return p;
        default:
            return std::nullopt;
    }
}

}  // namespace gps::elem
