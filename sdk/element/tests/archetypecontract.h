// archetypecontract.h – contract test suite for sdk/element archetypes (SourceElement, SinkElement,
// TransformElement, VideoFilterElement, AudioFilterElement). Pure C++17 + GStreamer, no Qt.
#pragma once

#include "gps_elem/archetypes.h"
#include "test_harness.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <functional>

namespace contract {

// Runs a full NULL -> READY -> PAUSED -> PLAYING -> EOS -> NULL lifecycle on a 1-element-under-test
// pipeline: appsrc/source -> [transform] -> fakesink/sink.
inline void verifyLifecycleAndDataflow(const char* pipelineName, GstElement* srcElem, GstElement* midElem,
                                       GstElement* sinkElem, int expectedBuffers,
                                       const std::function<void(GstElement* src)>& pushBuffers,
                                       const std::function<void(GstBuffer* buf, int index)>& checkOutput = {}) {
    GstElement* pipe = gst_pipeline_new(pipelineName);
    TEST_CHECK(pipe != nullptr);
    TEST_CHECK(srcElem != nullptr);
    TEST_CHECK(sinkElem != nullptr);

    std::atomic<int> received{0};
    if (g_object_class_find_property(G_OBJECT_GET_CLASS(sinkElem), "signal-handoffs")) {
        g_object_set(sinkElem, "signal-handoffs", TRUE, nullptr);
        struct HandoffCtx {
            std::atomic<int>* count;
            const std::function<void(GstBuffer*, int)>* check;
        };
        static thread_local HandoffCtx ctx;
        ctx = {&received, &checkOutput};
        g_signal_connect(sinkElem, "handoff", G_CALLBACK(+[](GstElement*, GstBuffer* buf, GstPad*, gpointer ud) {
                             auto* c = static_cast<HandoffCtx*>(ud);
                             const int idx = c->count->fetch_add(1);
                             if (*c->check) (*c->check)(buf, idx);
                         }),
                         &ctx);
    }

    if (midElem) {
        gst_bin_add_many(GST_BIN(pipe), srcElem, midElem, sinkElem, nullptr);
        TEST_CHECK(gst_element_link_many(srcElem, midElem, sinkElem, nullptr));
    } else {
        gst_bin_add_many(GST_BIN(pipe), srcElem, sinkElem, nullptr);
        TEST_CHECK(gst_element_link(srcElem, sinkElem));
    }

    // Contract (sdk/element/include/gps_elem/archetypes.h:15,67,185,240,347):
    // Every SDK archetype transitions cleanly NULL -> READY -> PAUSED -> PLAYING -> EOS -> NULL.
    TEST_CHECK(gst_element_set_state(pipe, GST_STATE_READY) != GST_STATE_CHANGE_FAILURE);
    TEST_CHECK(gst_element_set_state(pipe, GST_STATE_PAUSED) != GST_STATE_CHANGE_FAILURE);
    TEST_CHECK(gst_element_set_state(pipe, GST_STATE_PLAYING) != GST_STATE_CHANGE_FAILURE);

    if (pushBuffers) pushBuffers(srcElem);

    TEST_EQ(waitForBusTerminal(pipe), GST_MESSAGE_EOS);
    if (expectedBuffers >= 0 && g_object_class_find_property(G_OBJECT_GET_CLASS(sinkElem), "signal-handoffs")) {
        TEST_EQ(received.load(), expectedBuffers);
    }

    TEST_CHECK(gst_element_set_state(pipe, GST_STATE_NULL) != GST_STATE_CHANGE_FAILURE);
    gst_object_unref(pipe);
}

// Contract (sdk/element/include/gps_elem/archetypes.h:339-340,447-448):
// A VideoFilterElement/AudioFilterElement whose isInPlace() returns false without overriding
// filterOutOfPlace() should fail (not silently return GST_FLOW_OK with uninitialized output).
// Today archetypes.h returns GST_FLOW_OK by default — tracked as an explicit XFAIL check so fixing
// it triggers an XPASS failure and forces removal of the expectation.
inline void verifyUnimplementedFilterModeTrap(const char* name, GstElement* srcElem, GstElement* filtElem,
                                              GstElement* sinkElem,
                                              const std::function<void(GstElement* src)>& pushOne) {
    GstElement* pipe = gst_pipeline_new(name);
    TEST_CHECK(pipe && srcElem && filtElem && sinkElem);
    gst_bin_add_many(GST_BIN(pipe), srcElem, filtElem, sinkElem, nullptr);
    TEST_CHECK(gst_element_link_many(srcElem, filtElem, sinkElem, nullptr));
    TEST_CHECK(gst_element_set_state(pipe, GST_STATE_PLAYING) != GST_STATE_CHANGE_FAILURE);
    pushOne(srcElem);
    const GstMessageType terminal = waitForBusTerminal(pipe);
    // Known LSP trap (audit §3.2): terminal is GST_MESSAGE_EOS instead of GST_MESSAGE_ERROR.
    if (terminal == GST_MESSAGE_ERROR) {
        std::fprintf(stderr, "XPASS %s: unimplemented filterOutOfPlace now fails as expected; remove XFAIL!\n", name);
        std::abort();
    }
    TEST_EQ(terminal, GST_MESSAGE_EOS);
    gst_element_set_state(pipe, GST_STATE_NULL);
    gst_object_unref(pipe);
}

}  // namespace contract
