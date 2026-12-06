// pipeline.cpp – see pipeline.h. Carried over from v2 gstreamer/build/builder.cpp and session.cpp.
#include "gst/pipeline/pipeline.h"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <mutex>
#include <set>

#include "gst/base/gst.h"
#include "gst/value/value.h"

namespace gps::gst {
namespace {

using model::SinkPadKey;
using model::SrcPadKey;

std::string capsText(const GstCaps* caps) { return caps ? take(gst_caps_to_string(caps)) : ""; }

std::string cut(const std::string& text, size_t length = 160) { return text.size() <= length ? text : text.substr(0, length) + "..."; }

// Why GStreamer refused a link, from the pads' own caps; GStreamer only answers yes or no.
std::string whyRefused(GstPad* src, GstPad* sink, const GstCaps* filter) {
    if (gst_pad_is_linked(sink)) return "the sink pad is already linked";
    GstCaps* a = gst_pad_query_caps(src, nullptr);
    GstCaps* b = gst_pad_query_caps(sink, nullptr);
    std::string why;
    if (!gst_caps_can_intersect(a, b)) {
        why = "caps do not match: [" + cut(capsText(a)) + "] and [" + cut(capsText(b)) + "]";
    } else if (filter) {
        GstCaps* both = gst_caps_intersect(a, b);
        if (!gst_caps_can_intersect(both, filter))
            why = "the chosen caps [" + cut(capsText(filter)) + "] do not fit, the pads accept [" + cut(capsText(both)) + "]";
        gst_caps_unref(both);
    }
    gst_caps_unref(a);
    gst_caps_unref(b);
    return why.empty() ? "GStreamer refused the link" : why;
}

// A Request pad by its template; elements that refuse the bare template (nvstreammux) get sink_0, sink_1, ...
GstPad* requestPadOrNumbered(GstElement* element, const std::string& templateName, const LogFn& say) {
    if (GstPad* pad = requestPad(element, templateName)) return pad;
    for (unsigned n = 0; n < 64; ++n) {
        const std::string numbered = model::expandSlot(templateName, n);
        if (numbered.empty()) return nullptr;
        if (GstPad* existing = gst_element_get_static_pad(element, numbered.c_str())) {
            gst_object_unref(existing);
            continue;
        }
        if (GstPad* pad = requestPad(element, numbered)) {
            if (say) say("request: '" + templateName + "' was not accepted, asked for '" + numbered + "'");
            return pad;
        }
    }
    return nullptr;
}

}  // namespace

struct LivePipeline::Impl {
    struct PadInfo {
        SrcPadKey key;
        GstPad* pad = nullptr;
        bool linked = false;
    };
    enum class Link { Done, Refused, Failed };

    model::Plan plan;
    LogFn log;
    gint64 started = g_get_monotonic_time();
    GstElement* pipeline = nullptr;
    GstBus* bus = nullptr;
    bool stopped = false;

    mutable std::recursive_mutex mutex;
    std::vector<std::pair<std::string, GstElement*>> nodes;  // plan order; each holds a reference
    std::deque<PadInfo> pads;                                // deque: a nested pad-added must not move a PadInfo in use
    std::set<GstPad*> handled;
    std::map<std::pair<std::string, std::string>, int> seen;  // (element, template) -> pads so far
    std::set<SrcPadKey> arrived;
    std::vector<SrcPadKey> missing, freePads;
    std::vector<LinkRefusal> refused;
    std::optional<BuildError> failure;

    void say(const std::string& line) const {
        if (!log) return;
        char stamp[32];
        std::snprintf(stamp, sizeof stamp, "%8.1f ms  ", (g_get_monotonic_time() - started) / 1000.0);
        log(stamp + line);
    }

    void fail(const std::string& element, const std::string& message) {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        say("problem " + element + ": " + message);
        if (!failure) failure = BuildError{element, message};  // the first one is the cause, later ones follow from it
    }

    GstElement* byName(const std::string& name) const {
        for (const auto& n : nodes) {
            if (n.first == name) return n.second;
        }
        return nullptr;
    }

    std::optional<BuildError> build(const Options& options) {
        // 1. Every element first: a link target must exist before the first pad is handled.
        for (const model::Plan::Element& pe : plan.elements) {
            GstElementFactory* known = gst_element_factory_find(pe.factory.c_str());
            if (!known) return BuildError{pe.name, pe.name + ": element '" + pe.factory + "' was not found, its plugin may not be installed"};
            gst_object_unref(known);
            GstElement* element = gst_element_factory_make(pe.factory.c_str(), pe.name.c_str());
            if (!element) return BuildError{pe.name, pe.name + ": unable to create element '" + pe.factory + "'"};
            say("element: " + pe.name + " (" + pe.factory + ")");
            for (const auto& kv : pe.props) {
                if (auto bad = setProperty(G_OBJECT(element), kv.first, kv.second, pe.name + "." + kv.first)) {
                    gst_object_unref(element);
                    return BuildError{pe.name, *bad};
                }
                say("property: " + pe.name + "." + kv.first + " = " + kv.second);
            }
            if (!gst_bin_add(GST_BIN(pipeline), element)) return BuildError{pe.name, "unable to add " + pe.name + " to the pipeline"};
            nodes.emplace_back(pe.name, GST_ELEMENT(gst_object_ref(element)));
        }

        // 2. Run-time parameters are written over the plan's own values.
        for (const auto& value : options.paramValues) {
            const model::Plan::Param* p = plan.param(value.first);
            if (!p) return BuildError{"", "unknown parameter: " + value.first};
            GstElement* element = byName(p->element);
            if (!element) return BuildError{p->element, "parameter '" + value.first + "': the plan has no element " + p->element};
            if (auto bad = setProperty(G_OBJECT(element), p->property, value.second, p->element + "." + p->property)) return BuildError{p->element, *bad};
            say("parameter: " + value.first + " -> " + p->element + "." + p->property + " = " + value.second);
        }

        // 3. One handler serves every kind of src pad.
        for (auto& node : nodes) {
            g_signal_connect(node.second, "pad-added", G_CALLBACK(onPadAdded), this);
            g_signal_connect(node.second, "no-more-pads", G_CALLBACK(onNoMorePads), this);
        }

        // 4. The pads that exist now: Always ones in the element's own order (creation order, measured on 1.20),
        // then the Request ones the plan asks for.
        for (auto& node : nodes) {
            std::vector<GstPad*> existing;
            GST_OBJECT_LOCK(node.second);
            for (GList* l = GST_ELEMENT_CAST(node.second)->srcpads; l; l = l->next) existing.push_back(GST_PAD(gst_object_ref(l->data)));
            GST_OBJECT_UNLOCK(node.second);
            for (GstPad* pad : existing) {
                onSrcPad(node.second, pad);
                gst_object_unref(pad);
            }
        }
        for (const model::Plan::Element& pe : plan.elements) {
            for (const auto& request : pe.requestSrc) {
                for (int i = 0; i < request.second; ++i) {
                    GstElement* element = byName(pe.name);
                    GstPad* pad = requestPadOrNumbered(element, request.first, [this](const std::string& l) { say(l); });
                    if (!pad) return BuildError{pe.name, pe.name + ": unable to request pad '" + request.first + "'"};
                    say("request pad: " + pe.name + "." + GST_PAD_NAME(pad));
                    onSrcPad(element, pad);  // pad-added fired already; the handled set drops the repeat
                    gst_object_unref(pad);
                }
            }
        }
        checkNamed();
        std::lock_guard<std::recursive_mutex> lock(mutex);
        return failure;
    }

    static void onPadAdded(GstElement* element, GstPad* pad, gpointer self) { static_cast<Impl*>(self)->onSrcPad(element, pad); }

    static void onNoMorePads(GstElement* element, gpointer self) {
        Impl* impl = static_cast<Impl*>(self);
        impl->say(std::string("no-more-pads: ") + GST_OBJECT_NAME(element));
        impl->checkNumbered(GST_OBJECT_NAME(element));
    }

    // The one function every src pad goes through, Always, Sometimes and Request alike.
    void onSrcPad(GstElement* element, GstPad* pad) {
        if (GST_PAD_DIRECTION(pad) != GST_PAD_SRC) return;
        std::lock_guard<std::recursive_mutex> lock(mutex);
        if (stopped || !handled.insert(pad).second) return;

        const std::string elementName = GST_OBJECT_NAME(element);
        const std::string padName = GST_PAD_NAME(pad);
        std::string templateName = padName;
        bool always = false;  // a pad without a template counts as a Sometimes pad named after itself
        if (GstPadTemplate* tmpl = gst_pad_get_pad_template(pad)) {
            templateName = GST_PAD_TEMPLATE_NAME_TEMPLATE(tmpl);
            always = GST_PAD_TEMPLATE_PRESENCE(tmpl) == GST_PAD_ALWAYS;
            gst_object_unref(tmpl);
        }
        int& ordinal = seen[{elementName, templateName}];
        PadInfo info{model::srcKeyOf(elementName, padName, templateName, always, ordinal), GST_PAD(gst_object_ref(pad)), false};
        if (!always) ++ordinal;
        arrived.insert(info.key);
        pads.push_back(info);
        PadInfo& stored = pads.back();
        say("src pad: " + elementName + "." + padName + " [" + model::padText(info.key) + "]");

        const model::Plan::Link* wanted = nullptr;
        for (const model::Plan::Link& l : plan.links) {
            if (l.src == info.key) wanted = &l;
        }
        if (wanted) {
            const Link result = link(stored, *wanted);
            if (result == Link::Done) {
                stored.linked = true;
                gst_bin_sync_children_states(GST_BIN(pipeline));  // else a capsfilter made by the link stays in NULL
                return;
            }
            if (result == Link::Failed) return;  // fail() told why
        }
        freePads.push_back(info.key);
        say("free src pad: " + model::displayName(info.key));
    }

    Link link(PadInfo& info, const model::Plan::Link& l) {
        const std::string label = model::displayName(info.key) + " -> " + model::displayName(l.sink);
        GstElement* sinkElement = byName(l.sink.element);
        if (!sinkElement) {
            fail(info.key.element, label + ": the target element does not exist");
            return Link::Failed;
        }
        auto refuse = [&](const std::string& reason) {
            refused.push_back({info.key, l.sink, reason});
            say("refused: " + label + ": " + reason);
            return Link::Refused;
        };

        // A Request template asks for a new pad now; every other name must exist already.
        GstPadTemplate* tmpl = gst_element_class_get_pad_template(GST_ELEMENT_GET_CLASS(sinkElement), l.sink.name.c_str());
        const bool requested = tmpl && GST_PAD_TEMPLATE_PRESENCE(tmpl) == GST_PAD_REQUEST;
        GstPad* sinkPad = requested ? requestPadOrNumbered(sinkElement, l.sink.name, [this](const std::string& s) { say(s); })
                                    : gst_element_get_static_pad(sinkElement, l.sink.name.c_str());
        if (!sinkPad) return refuse(requested ? "unable to request the sink pad" : "the sink pad does not exist");

        for (const auto& kv : l.sinkPadProps) {  // before linking: the pad's values can matter for negotiation
            if (auto bad = setProperty(G_OBJECT(sinkPad), kv.first, kv.second, model::displayName(l.sink) + "::" + kv.first)) {
                fail(l.sink.element, *bad);
                if (requested) gst_element_release_request_pad(sinkElement, sinkPad);
                gst_object_unref(sinkPad);
                return Link::Failed;
            }
            say("pad property: " + l.sink.element + "." + GST_PAD_NAME(sinkPad) + "::" + kv.first + " = " + kv.second);
        }

        GstCaps* filter = l.caps.empty() ? nullptr : gst_caps_from_string(l.caps.c_str());
        Link result = Link::Done;
        if (!l.caps.empty() && !filter) {
            result = refuse("the caps text cannot be read: " + cut(l.caps));
        } else if (!gst_element_link_pads_filtered(byName(info.key.element), GST_PAD_NAME(info.pad), sinkElement, GST_PAD_NAME(sinkPad), filter)) {
            result = refuse(whyRefused(info.pad, sinkPad, filter));
        }
        if (result == Link::Refused && requested) gst_element_release_request_pad(sinkElement, sinkPad);
        if (result == Link::Done) say("link: " + label + (l.caps.empty() ? "" : " [" + cut(l.caps) + "]"));
        if (filter) gst_caps_unref(filter);
        gst_object_unref(sinkPad);
        return result;
    }

    void markMissing(const SrcPadKey& key, const char* how) {
        if (arrived.count(key) || std::find(missing.begin(), missing.end(), key) != missing.end()) return;
        missing.push_back(key);
        say(std::string(how) + model::displayName(key));
    }

    // Always pads exist from the start: a planned one that is not there is missing at once.
    void checkNamed() {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        for (const model::Plan::Link& l : plan.links) {
            if (l.src.ordinal < 0) markMissing(l.src, "pad does not exist: ");
        }
    }

    // At no-more-pads only numbered pads can still be on their way.
    void checkNumbered(const std::string& element) {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        for (const model::Plan::Link& l : plan.links) {
            if (l.src.element == element && l.src.ordinal >= 0) markMissing(l.src, "pad did not appear: ");
        }
    }

    void checkAll() {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        for (const model::Plan::Link& l : plan.links) markMissing(l.src, "pad did not appear: ");
    }

    // The plan element a bus message belongs to, even when a child deep inside it spoke.
    std::string planElementOf(GstObject* src) const {
        std::string name = src ? GST_OBJECT_NAME(src) : "";
        GstObject* current = src ? GST_OBJECT(gst_object_ref(src)) : nullptr;
        while (current) {
            GstObject* parent = gst_object_get_parent(current);
            if (parent == GST_OBJECT(pipeline)) {
                name = GST_OBJECT_NAME(current);
                gst_object_unref(parent);
                gst_object_unref(current);
                break;
            }
            gst_object_unref(current);
            current = parent;
        }
        return name;
    }

    void stop() {
        {
            std::lock_guard<std::recursive_mutex> lock(mutex);
            if (stopped) return;
            stopped = true;
        }
        gst_element_set_state(pipeline, GST_STATE_NULL);
        std::lock_guard<std::recursive_mutex> lock(mutex);
        for (auto& node : nodes) g_signal_handlers_disconnect_by_data(node.second, this);
    }

    ~Impl() {
        if (pipeline) stop();
        for (auto& node : nodes) gst_object_unref(node.second);
        for (PadInfo& p : pads) gst_object_unref(p.pad);
        if (bus) gst_object_unref(bus);
        if (pipeline) gst_object_unref(pipeline);
    }
};

LivePipeline::CreateResult LivePipeline::create(const model::Plan& plan, const Options& options, LogFn log) {
    auto impl = std::make_unique<Impl>();
    impl->plan = plan;
    impl->log = std::move(log);
    impl->pipeline = gst_pipeline_new("gps-pipeline");
    impl->bus = gst_element_get_bus(impl->pipeline);
    if (auto error = impl->build(options)) return {nullptr, error};
    return {std::unique_ptr<LivePipeline>(new LivePipeline(std::move(impl))), std::nullopt};
}

LivePipeline::LivePipeline(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

LivePipeline::~LivePipeline() = default;

bool LivePipeline::play() {
    impl_->say("PLAYING");
    return gst_element_set_state(impl_->pipeline, GST_STATE_PLAYING) != GST_STATE_CHANGE_FAILURE;
}

std::optional<BusEvent> LivePipeline::pollBus(int timeoutMs) {
    const auto types = static_cast<GstMessageType>(GST_MESSAGE_ERROR | GST_MESSAGE_WARNING | GST_MESSAGE_EOS);
    GstMessage* msg = gst_bus_timed_pop_filtered(impl_->bus, static_cast<GstClockTime>(timeoutMs) * GST_MSECOND, types);
    if (!msg) return std::nullopt;
    BusEvent event{BusEvent::Kind::Eos, "", ""};
    if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_EOS) {
        impl_->say("bus: EOS");
    } else {
        GError* error = nullptr;
        gchar* debug = nullptr;
        const bool isError = GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR;
        if (isError) gst_message_parse_error(msg, &error, &debug);
        else gst_message_parse_warning(msg, &error, &debug);
        event.kind = isError ? BusEvent::Kind::Error : BusEvent::Kind::Warning;
        event.element = impl_->planElementOf(GST_MESSAGE_SRC(msg));
        event.message = event.element + ": " + errorText(error, debug);
        impl_->say(std::string("bus: ") + (isError ? "ERROR " : "WARNING ") + event.message);
        g_clear_error(&error);
        g_free(debug);
    }
    gst_message_unref(msg);
    return event;
}

bool LivePipeline::sendEos() {
    // Still waiting for the first buffer: there is nothing to finish, and EOS into a stalled pipeline can block.
    if (gst_element_get_state(impl_->pipeline, nullptr, nullptr, 0) == GST_STATE_CHANGE_ASYNC) {
        impl_->say("not sending EOS: the pipeline has not started");
        return false;
    }
    impl_->say("sending EOS");
    return gst_element_send_event(impl_->pipeline, gst_event_new_eos());
}

void LivePipeline::checkMissing() { impl_->checkAll(); }

Snapshot LivePipeline::snapshot() const {
    std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
    return Snapshot{impl_->failure, impl_->missing, impl_->freePads, impl_->refused};
}

void LivePipeline::stop() { impl_->stop(); }

}  // namespace gps::gst
