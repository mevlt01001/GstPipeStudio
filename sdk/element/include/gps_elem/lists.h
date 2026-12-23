// lists.h – the lists of an element's script: read, changed and written out without ever leaving their bounds. A place is
// counted from 0, and from the end below it: -1 is the last. What is not there reads as nothing (0, "", false) and is said
// once on the terminal, instead of stopping the pipeline. Header only.
#pragma once

#include <gst/gst.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

namespace gps::elem {

inline constexpr size_t kMostInList = 1000000;  // one that is only added to must not eat the memory

namespace detail {
inline void sayPlace(int64_t place, size_t size) {
    static const bool said = [&] {
        g_printerr("a list was asked for its value %" G_GINT64_FORMAT " and holds %" G_GSIZE_FORMAT
                   " (the first is 0): said once\n",
                   static_cast<gint64>(place), size);
        return true;
    }();
    (void)said;
}
inline void sayFull() {
    static const bool said = [] {
        g_printerr("a list holds a million values: no more are added. Take the oldest out, or empty it\n");
        return true;
    }();
    (void)said;
}
// Where it is in the list; its size when it is not in it.
inline size_t placeIn(int64_t place, size_t size) {
    const auto n = static_cast<int64_t>(size);
    const int64_t at = place < 0 ? place + n : place;
    if (at >= 0 && at < n) return static_cast<size_t>(at);
    sayPlace(place, size);
    return size;
}
inline std::string asText(const std::string& value) { return "\"" + value + "\""; }
inline std::string asText(bool value) { return value ? "True" : "False"; }
inline std::string asText(int64_t value) { return std::to_string(value); }
inline std::string asText(double value) { return std::to_string(value); }
}  // namespace detail

template <class T>
T listAt(const std::vector<T>& list, int64_t place) {
    const size_t at = detail::placeIn(place, list.size());
    return at < list.size() ? T(list[at]) : T{};
}

template <class T>
void listPut(std::vector<T>& list, int64_t place, const std::common_type_t<T>& value) {
    const size_t at = detail::placeIn(place, list.size());
    if (at < list.size()) list[at] = value;
}

template <class T>
void listAdd(std::vector<T>& list, const std::common_type_t<T>& value) {
    if (list.size() < kMostInList) {
        list.push_back(value);
    } else {
        detail::sayFull();
    }
}

// Takes a value out, and gives it.
template <class T>
T listTake(std::vector<T>& list, int64_t place) {
    const size_t at = detail::placeIn(place, list.size());
    if (at >= list.size()) return T{};
    const T value = list[at];
    list.erase(list.begin() + static_cast<std::ptrdiff_t>(at));
    return value;
}

template <class T, class V>
bool listHas(const std::vector<T>& list, const V& value) {
    return std::any_of(list.begin(), list.end(), [&](const T& v) { return v == value; });
}

template <class T>
T listSum(const std::vector<T>& list) {
    T sum{};
    for (const T& v : list) sum += v;
    return sum;
}

template <class T>
T listLeast(const std::vector<T>& list) {
    return list.empty() ? T{} : T(*std::min_element(list.begin(), list.end()));
}

template <class T>
T listMost(const std::vector<T>& list) {
    return list.empty() ? T{} : T(*std::max_element(list.begin(), list.end()));
}

// "[1, 2, 3]"
template <class T>
std::string listText(const std::vector<T>& list) {
    std::string text;
    for (size_t i = 0; i < list.size(); ++i) text += (i == 0 ? "" : ", ") + detail::asText(T(list[i]));
    return "[" + text + "]";
}

}  // namespace gps::elem
