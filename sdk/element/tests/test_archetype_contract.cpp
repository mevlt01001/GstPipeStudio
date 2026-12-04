// test_archetype_contract.cpp – runs the SDK archetype contract against all 5 archetypes.
#include "archetypecontract.h"
#include "gps_elem/register.h"

#include <atomic>
#include <cstdint>
#include <cstring>

namespace {

class ContractSource final : public gps::elem::SourceElement {
public:
    explicit ContractSource(GstElement* raw) : SourceElement(raw) {}
    static void describe(gps::elem::ElementClassBuilder& b) {
        b.setMetadata("Contract Source", "Source/Test", "Produces N test buffers", "GstPipeStudio");
        addDefaultPorts(b, gps::elem::Caps::custom("application/x-contract"));
    }
    bool start() override {
        produced_ = 0;
        if (auto* p = srcPort("src")) p->setCaps(gps::elem::Caps::custom("application/x-contract"));
        return SourceElement::start();
    }
    GstFlowReturn produce(gps::elem::SrcPort& src) override {
        if (produced_ >= 3) return GST_FLOW_EOS;
        auto buf = gps::elem::Buffer::fromPod<int32_t>(produced_++);
        return src.push(std::move(buf));
    }

private:
    int produced_ = 0;
};

class ContractSink final : public gps::elem::SinkElement {
public:
    explicit ContractSink(GstElement* raw) : SinkElement(raw) { clockSync().setEnabled(false); }
    static void describe(gps::elem::ElementClassBuilder& b) {
        b.setMetadata("Contract Sink", "Sink/Test", "Consumes test buffers", "GstPipeStudio");
        addDefaultPorts(b, gps::elem::Caps::any());
    }
    GstFlowReturn consume(gps::elem::Buffer&) override {
        g_consumed.fetch_add(1);
        return GST_FLOW_OK;
    }
    static inline std::atomic<int> g_consumed{0};
};

class ContractTransform final : public gps::elem::TransformElement {
public:
    explicit ContractTransform(GstElement* raw) : TransformElement(raw) {}
    static void describe(gps::elem::ElementClassBuilder& b) {
        b.setMetadata("Contract Transform", "Filter/Test", "Doubles int32 payload", "GstPipeStudio");
        addDefaultPorts(b, gps::elem::Caps::custom("application/x-contract"),
                        gps::elem::Caps::custom("application/x-contract"));
    }
    GstFlowReturn transform(gps::elem::Buffer& in, gps::elem::SrcPort& out) override {
        auto r = in.read();
        if (!r.valid() || r.size() < sizeof(int32_t)) return GST_FLOW_ERROR;
        int32_t v = 0;
        std::memcpy(&v, r.data(), sizeof(v));
        return out.push(gps::elem::Buffer::fromPod<int32_t>(v * 2));
    }
};

class ContractVideoInPlace final : public gps::elem::VideoFilterElement {
public:
    explicit ContractVideoInPlace(GstElement* raw) : VideoFilterElement(raw) {}
    static void describe(gps::elem::ElementClassBuilder& b) {
        b.setMetadata("Contract Video InPlace", "Filter/Video", "Sets GRAY8 pixels to 42", "GstPipeStudio");
        gps::elem::VideoRawSpec spec;
        spec.formats = {"GRAY8"};
        addDefaultPorts(b, spec, spec);
    }
    GstFlowReturn filterInPlace(gps::elem::VideoFrame& frame) override {
        for (int y = 0; y < frame.height(); ++y) std::memset(frame.row(0, y), 42, static_cast<size_t>(frame.width()));
        return GST_FLOW_OK;
    }
};

class ContractVideoOutOfPlace final : public gps::elem::VideoFilterElement {
public:
    explicit ContractVideoOutOfPlace(GstElement* raw) : VideoFilterElement(raw) {}
    static void describe(gps::elem::ElementClassBuilder& b) {
        b.setMetadata("Contract Video OutOfPlace", "Filter/Video", "Copies GRAY8 with +1", "GstPipeStudio");
        gps::elem::VideoRawSpec spec;
        spec.formats = {"GRAY8"};
        addDefaultPorts(b, spec, spec);
    }
    bool isInPlace() const override { return false; }
    GstFlowReturn filterOutOfPlace(const gps::elem::VideoFrame& in, gps::elem::VideoFrame& out) override {
        for (int y = 0; y < in.height(); ++y) {
            const uint8_t* s = in.row(0, y);
            uint8_t* d = out.row(0, y);
            for (int x = 0; x < in.width(); ++x) d[x] = static_cast<uint8_t>(s[x] + 1);
        }
        return GST_FLOW_OK;
    }
};

class ContractVideoTrap final : public gps::elem::VideoFilterElement {
public:
    explicit ContractVideoTrap(GstElement* raw) : VideoFilterElement(raw) {}
    static void describe(gps::elem::ElementClassBuilder& b) {
        b.setMetadata("Contract Video Trap", "Filter/Video", "Missing filterOutOfPlace", "GstPipeStudio");
        gps::elem::VideoRawSpec spec;
        spec.formats = {"GRAY8"};
        addDefaultPorts(b, spec, spec);
    }
    bool isInPlace() const override { return false; }
};

class ContractAudioInPlace final : public gps::elem::AudioFilterElement {
public:
    explicit ContractAudioInPlace(GstElement* raw) : AudioFilterElement(raw) {}
    static void describe(gps::elem::ElementClassBuilder& b) {
        b.setMetadata("Contract Audio InPlace", "Filter/Audio", "Scales S16LE by 2", "GstPipeStudio");
        gps::elem::AudioRawSpec spec;
        spec.formats = {"S16LE"};
        addDefaultPorts(b, spec, spec);
    }
    GstFlowReturn filterInPlace(gps::elem::AudioFrame& frame) override {
        int16_t* data = frame.samplesAs<int16_t>(0);
        const int n = frame.samples() * frame.channels();
        for (int i = 0; i < n; ++i) data[i] = static_cast<int16_t>(data[i] * 2);
        return GST_FLOW_OK;
    }
};

class ContractAudioTrap final : public gps::elem::AudioFilterElement {
public:
    explicit ContractAudioTrap(GstElement* raw) : AudioFilterElement(raw) {}
    static void describe(gps::elem::ElementClassBuilder& b) {
        b.setMetadata("Contract Audio Trap", "Filter/Audio", "Missing filterOutOfPlace", "GstPipeStudio");
        gps::elem::AudioRawSpec spec;
        spec.formats = {"S16LE"};
        addDefaultPorts(b, spec, spec);
    }
    bool isInPlace() const override { return false; }
};

void pushAppSrcBytes(GstElement* src, int count, uint8_t fill, size_t bytes) {
    for (int i = 0; i < count; ++i) {
        GstBuffer* buf = gst_buffer_new_allocate(nullptr, bytes, nullptr);
        GstMapInfo map{};
        gst_buffer_map(buf, &map, GST_MAP_WRITE);
        std::memset(map.data, fill, map.size);
        gst_buffer_unmap(buf, &map);
        GstFlowReturn ret = GST_FLOW_OK;
        g_signal_emit_by_name(src, "push-buffer", buf, &ret);
        gst_buffer_unref(buf);
        TEST_EQ(ret, GST_FLOW_OK);
    }
    GstFlowReturn eosRet = GST_FLOW_OK;
    g_signal_emit_by_name(src, "end-of-stream", &eosRet);
}

GstElement* makeVideoAppSrc() {
    GstElement* src = gst_element_factory_make("appsrc", "src");
    auto caps = gps::elem::Caps::videoRaw({{"GRAY8"}, 8, 8, 30, 1, {}});
    g_object_set(src, "caps", caps.get(), "format", GST_FORMAT_TIME, nullptr);
    return src;
}

GstElement* makeAudioAppSrc() {
    GstElement* src = gst_element_factory_make("appsrc", "src");
    gps::elem::AudioRawSpec spec;
    spec.formats = {"S16LE"};
    spec.rate = 44100;
    spec.channels = 1;
    spec.layout = "interleaved";
    auto caps = gps::elem::Caps::audioRaw(spec);
    g_object_set(src, "caps", caps.get(), "format", GST_FORMAT_TIME, nullptr);
    return src;
}

}  // namespace

int main(int argc, char** argv) {
    initGst(&argc, &argv);
    TEST_CHECK(gps::elem::registerElementStatic<ContractSource>("gpscontractsrc"));
    TEST_CHECK(gps::elem::registerElementStatic<ContractSink>("gpscontractsink"));
    TEST_CHECK(gps::elem::registerElementStatic<ContractTransform>("gpscontractxform"));
    TEST_CHECK(gps::elem::registerElementStatic<ContractVideoInPlace>("gpscontractvidin"));
    TEST_CHECK(gps::elem::registerElementStatic<ContractVideoOutOfPlace>("gpscontractvidout"));
    TEST_CHECK(gps::elem::registerElementStatic<ContractVideoTrap>("gpscontractvidtrap"));
    TEST_CHECK(gps::elem::registerElementStatic<ContractAudioInPlace>("gpscontractaudin"));
    TEST_CHECK(gps::elem::registerElementStatic<ContractAudioTrap>("gpscontractaudtrap"));

    // 1. SourceElement produces exact N buffers and EOS.
    // Contract (sdk/element/include/gps_elem/archetypes.h:39,55):
    contract::verifyLifecycleAndDataflow(
        "source_contract", gst_element_factory_make("gpscontractsrc", "src"), nullptr,
        gst_element_factory_make("fakesink", "sink"), 3, nullptr);

    // 2. SinkElement consumes all N pushed buffers.
    // Contract (sdk/element/include/gps_elem/archetypes.h:106,158):
    ContractSink::g_consumed.store(0);
    contract::verifyLifecycleAndDataflow(
        "sink_contract", gst_element_factory_make("appsrc", "src"), nullptr,
        gst_element_factory_make("gpscontractsink", "sink"), -1,
        [](GstElement* src) { pushAppSrcBytes(src, 4, 1, 16); });
    TEST_EQ(ContractSink::g_consumed.load(), 4);

    // 3. TransformElement forwards transformed buffers 1:1.
    // Contract (sdk/element/include/gps_elem/archetypes.h:204,225):
    contract::verifyLifecycleAndDataflow(
        "transform_contract", gst_element_factory_make("appsrc", "src"),
        gst_element_factory_make("gpscontractxform", "mid"), gst_element_factory_make("fakesink", "sink"), 2,
        [](GstElement* src) {
            auto caps = gps::elem::Caps::custom("application/x-contract");
            g_object_set(src, "caps", caps.get(), nullptr);
            for (int i = 0; i < 2; ++i) {
                GstBuffer* b = gst_buffer_new_allocate(nullptr, sizeof(int32_t), nullptr);
                GstMapInfo m{};
                gst_buffer_map(b, &m, GST_MAP_WRITE);
                int32_t v = 7;
                std::memcpy(m.data, &v, sizeof(v));
                gst_buffer_unmap(b, &m);
                GstFlowReturn r = GST_FLOW_OK;
                g_signal_emit_by_name(src, "push-buffer", b, &r);
                gst_buffer_unref(b);
                TEST_EQ(r, GST_FLOW_OK);
            }
            GstFlowReturn eos = GST_FLOW_OK;
            g_signal_emit_by_name(src, "end-of-stream", &eos);
        },
        [](GstBuffer* buf, int) {
            GstMapInfo m{};
            gst_buffer_map(buf, &m, GST_MAP_READ);
            int32_t v = 0;
            std::memcpy(&v, m.data, sizeof(v));
            gst_buffer_unmap(buf, &m);
            TEST_EQ(v, 14);
        });

    // 4. VideoFilterElement in-place and out-of-place.
    // Contract (sdk/element/include/gps_elem/archetypes.h:240,339-340):
    contract::verifyLifecycleAndDataflow(
        "video_inplace", makeVideoAppSrc(), gst_element_factory_make("gpscontractvidin", "mid"),
        gst_element_factory_make("fakesink", "sink"), 1,
        [](GstElement* src) { pushAppSrcBytes(src, 1, 10, 8 * 8); },
        [](GstBuffer* buf, int) {
            GstMapInfo m{};
            gst_buffer_map(buf, &m, GST_MAP_READ);
            TEST_EQ(m.data[0], uint8_t(42));
            gst_buffer_unmap(buf, &m);
        });
    contract::verifyLifecycleAndDataflow(
        "video_outofplace", makeVideoAppSrc(), gst_element_factory_make("gpscontractvidout", "mid"),
        gst_element_factory_make("fakesink", "sink"), 1,
        [](GstElement* src) { pushAppSrcBytes(src, 1, 10, 8 * 8); },
        [](GstBuffer* buf, int) {
            GstMapInfo m{};
            gst_buffer_map(buf, &m, GST_MAP_READ);
            TEST_EQ(m.data[0], uint8_t(11));
            gst_buffer_unmap(buf, &m);
        });
    contract::verifyUnimplementedFilterModeTrap(
        "video_trap", makeVideoAppSrc(), gst_element_factory_make("gpscontractvidtrap", "mid"),
        gst_element_factory_make("fakesink", "sink"),
        [](GstElement* src) { pushAppSrcBytes(src, 1, 10, 8 * 8); });

    // 5. AudioFilterElement in-place and silent no-op trap.
    // Contract (sdk/element/include/gps_elem/archetypes.h:347,447-448):
    contract::verifyLifecycleAndDataflow(
        "audio_inplace", makeAudioAppSrc(), gst_element_factory_make("gpscontractaudin", "mid"),
        gst_element_factory_make("fakesink", "sink"), 1,
        [](GstElement* src) {
            GstBuffer* b = gst_buffer_new_allocate(nullptr, 16 * sizeof(int16_t), nullptr);
            GstMapInfo m{};
            gst_buffer_map(b, &m, GST_MAP_WRITE);
            auto* s = reinterpret_cast<int16_t*>(m.data);
            for (int i = 0; i < 16; ++i) s[i] = 100;
            gst_buffer_unmap(b, &m);
            GstFlowReturn r = GST_FLOW_OK;
            g_signal_emit_by_name(src, "push-buffer", b, &r);
            gst_buffer_unref(b);
            TEST_EQ(r, GST_FLOW_OK);
            g_signal_emit_by_name(src, "end-of-stream", &r);
        },
        [](GstBuffer* buf, int) {
            GstMapInfo m{};
            gst_buffer_map(buf, &m, GST_MAP_READ);
            const auto* s = reinterpret_cast<const int16_t*>(m.data);
            TEST_EQ(s[0], int16_t(200));
            gst_buffer_unmap(buf, &m);
        });
    contract::verifyUnimplementedFilterModeTrap(
        "audio_trap", makeAudioAppSrc(), gst_element_factory_make("gpscontractaudtrap", "mid"),
        gst_element_factory_make("fakesink", "sink"),
        [](GstElement* src) { pushAppSrcBytes(src, 1, 0, 16 * sizeof(int16_t)); });

    std::printf("sdk_archetype_contract_test: ALL PASSED\n");
    return 0;
}
