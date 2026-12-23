// objects.h – what detectors found in a buffer's picture, read the same way whoever wrote it: NVIDIA DeepStream's batch
// metadata (nvinfer, nvtracker) where its headers are when the element is compiled, and GStreamer's regions of interest.
// Header only, and nothing to link: an element built with it loads where DeepStream is not.
#pragma once

#include <gst/gst.h>
#include <gst/video/gstvideometa.h>

#if __has_include(<gstnvdsmeta.h>)
#define GPS_ELEM_READS_NVDS 1
#include <gstnvdsmeta.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace gps::elem {

struct FoundObject {
    std::string label;        // "person"; its class's number when the detector has no labels
    double confidence = -1;   // 0 to 1; -1: not said
    int64_t id = -1;          // the same from frame to frame when a tracker gave one; -1: none did
    int64_t source = 0;       // the camera it is from, in a batch of several
    int64_t left = 0, top = 0, width = 0, height = 0;
};

namespace detail {

#ifdef GPS_ELEM_READS_NVDS
// The picture its boxes are measured in: the muxer's, which older versions of DeepStream do not say.
template <class Frame>
auto boxedWidth(const Frame& f, int) -> decltype(static_cast<double>(f.pipeline_width)) { return f.pipeline_width; }
template <class Frame>
double boxedWidth(const Frame& f, long) { return f.source_frame_width; }
template <class Frame>
auto boxedHeight(const Frame& f, int) -> decltype(static_cast<double>(f.pipeline_height)) { return f.pipeline_height; }
template <class Frame>
double boxedHeight(const Frame& f, long) { return f.source_frame_height; }

inline void readNvds(GstBuffer* buffer, int width, int height, std::vector<FoundObject>& out) {
    static const GQuark tag = g_quark_from_static_string(NVDS_META_STRING);
    gpointer state = nullptr;
    while (GstMeta* meta = gst_buffer_iterate_meta(buffer, &state)) {
        if (!gst_meta_api_type_has_tag(meta->info->api, tag)) continue;
        const auto* nvds = reinterpret_cast<const NvDsMeta*>(meta);
        if (nvds->meta_type != NVDS_BATCH_GST_META || nvds->meta_data == nullptr) continue;
        const auto* batch = static_cast<const NvDsBatchMeta*>(nvds->meta_data);
        for (const GList* f = batch->frame_meta_list; f != nullptr; f = f->next) {
            const auto& frame = *static_cast<const NvDsFrameMeta*>(f->data);
            const double wide = boxedWidth(frame, 0), high = boxedHeight(frame, 0);
            const double sx = width > 0 && wide > 0 ? width / wide : 1;
            const double sy = height > 0 && high > 0 ? height / high : 1;
            for (const GList* o = frame.obj_meta_list; o != nullptr; o = o->next) {
                const auto& found = *static_cast<const NvDsObjectMeta*>(o->data);
                FoundObject object;
                object.label = found.obj_label[0] != '\0' ? found.obj_label : std::to_string(found.class_id);
                object.confidence = found.confidence < 0 ? -1 : static_cast<double>(found.confidence);
                object.id = static_cast<int64_t>(found.object_id);
                object.source = frame.source_id;
                object.left = std::llround(found.rect_params.left * sx);
                object.top = std::llround(found.rect_params.top * sy);
                object.width = std::llround(found.rect_params.width * sx);
                object.height = std::llround(found.rect_params.height * sy);
                out.push_back(std::move(object));
            }
        }
    }
}
#endif

inline void readRegions(GstBuffer* buffer, std::vector<FoundObject>& out) {
    gpointer state = nullptr;
    while (GstMeta* meta =
               gst_buffer_iterate_meta_filtered(buffer, &state, GST_VIDEO_REGION_OF_INTEREST_META_API_TYPE)) {
        const auto* region = reinterpret_cast<const GstVideoRegionOfInterestMeta*>(meta);
        FoundObject object;
        const char* label = g_quark_to_string(region->roi_type);
        object.label = label != nullptr ? label : "";
        for (const GList* p = region->params; p != nullptr; p = p->next) {
            const auto* said = static_cast<const GstStructure*>(p->data);
            gst_structure_get_double(said, "confidence", &object.confidence);
            gint id = 0;
            if (gst_structure_get_int(said, "object_id", &id)) object.id = id;
        }
        object.left = region->x;
        object.top = region->y;
        object.width = region->w;
        object.height = region->h;
        out.push_back(std::move(object));
    }
}

}  // namespace detail

// width, height: the picture the places are wanted in; 0: as the detector measured them.
inline std::vector<FoundObject> foundObjects(GstBuffer* buffer, int width = 0, int height = 0) {
    std::vector<FoundObject> out;
    if (buffer == nullptr) return out;
#ifdef GPS_ELEM_READS_NVDS
    detail::readNvds(buffer, width, height, out);
#else
    (void)width;
    (void)height;
#endif
    detail::readRegions(buffer, out);
    return out;
}

}  // namespace gps::elem
