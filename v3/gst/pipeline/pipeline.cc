// pipeline.cpp – see pipeline.h. Carried over from v2 gstreamer/build/builder.cpp and session.cpp.
#include "gst/pipeline/pipeline.h"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <mutex>
#include <set>

#include "gst/base/gst.h"
#include "gst/pipeline/frames.h"
#include "gst/pipeline/inbin.h"
#include "gst/pipeline/meter.h"
#include "gst/value/value.h"

namespace gps::gst {
namespace {

using model::SinkPadKey;
using model::SrcPadKey;

// The temporary end of a free src pad names its three factories and two pads: core plumbing, the one exception to
// "the engine knows no element by name" (docs/v3/module-guide.md §3).
const char* const kQueueFactory = "queue";
const char* const kTypefindFactory = "typefind";
const char* const kFakesinkFactory = "fakesink";
const char* const kEndSinkPad = "sink";  // of the queue and of the fakesink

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

// The element's pads of one direction now; each is a reference of the caller's.
std::vector<GstPad*> padsOf(GstElement* element, GList* GstElement::*direction) {
    std::vector<GstPad*> out;
    GST_OBJECT_LOCK(element);
    for (GList* l = element->*direction; l; l = l->next) out.push_back(GST_PAD(gst_object_ref(l->data)));
    GST_OBJECT_UNLOCK(element);
    return out;
}

bool comes(GstPadPresence how, GstElement* element, const std::string& templateName) {
    GstPadTemplate* t = element ? gst_element_class_get_pad_template(GST_ELEMENT_GET_CLASS(element), templateName.c_str()) : nullptr;
    return t && GST_PAD_TEMPLATE_PRESENCE(t) == how;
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
        std::string templateName;
        model::PadPresence presence = model::PadPresence::Sometimes;
        bool linked = false, unknownData = false;
        int end = -1;  // index into ends
    };
    struct End {
        GstElement *bin = nullptr, *typefind = nullptr, *fakesink = nullptr;  // each holds a reference
    };
    enum class Link { Done, Refused, Failed };

    model::Plan plan;
    FreePadMode freePadMode = FreePadMode::Free;
    LogFn log;
    gint64 started = g_get_monotonic_time();
    GstElement* pipeline = nullptr;  // what the elements are built in: our own pipeline, or a bin someone else owns
    bool ownsPipeline = true;
    GstBus* bus = nullptr;
    bool stopped = false;
    bool live = false;
    std::unique_ptr<Meter> meter;    // only with Options::meter
    std::unique_ptr<Frames> frames;  // the host ports

    mutable std::recursive_mutex mutex;
    std::vector<std::pair<std::string, GstElement*>> nodes;  // plan order; each holds a reference
    std::deque<PadInfo> pads;                                // deque: a nested pad-added must not move a PadInfo in use
    std::vector<End> ends;
    std::set<GstPad*> handled;
    std::map<const model::Plan::Link*, GstPad*> reserved;     // Request sink pads whose link waits for its src pad; each holds a reference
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

    std::optional<BuildError> writeParam(const std::string& name, const std::string& text) const {
        const model::Plan::Param* p = plan.param(name);
        if (!p) return BuildError{"", "unknown parameter: " + name};
        GstElement* element = byName(p->element);
        if (!element) return BuildError{p->element, "parameter '" + name + "': the plan has no element " + p->element};
        if (auto bad = setProperty(G_OBJECT(element), p->property, text, p->element + "." + p->property)) return BuildError{p->element, *bad};
        say("parameter: " + name + " -> " + p->element + "." + p->property + " = " + text);
        return std::nullopt;
    }

    std::optional<BuildError> build(const Options& options) {
        frames = std::make_unique<Frames>(options.hostPorts, plan);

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
            if (auto error = writeParam(value.first, value.second)) return error;
        }

        // 3. One handler serves every kind of src pad.
        if (options.meter) meter = std::make_unique<Meter>(pipeline);
        for (auto& node : nodes) {
            if (meter && !frames->owns(node.first)) meter->watch(node.first, node.second);
            g_signal_connect(node.second, "pad-added", G_CALLBACK(onPadAdded), this);
            g_signal_connect(node.second, "no-more-pads", G_CALLBACK(onNoMorePads), this);
        }

        // 4. The pads that exist now: Always ones in the element's own order (creation order, measured on 1.20),
        // then the Request ones the plan asks for.
        for (auto& node : nodes) {
            for (GstPad* pad : padsOf(node.second, &GstElement::srcpads)) {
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
        reserveSinks();
        if (freePadMode == FreePadMode::GhostFree) ghostFreeSinks();
        frames->attach([this](const std::string& name) { return byName(name); });
        checkNamed();
        std::lock_guard<std::recursive_mutex> lock(mutex);
        return failure;
    }

    // Sometimes pads come in another order each time, and a Request sink pad's number can matter (nvstreammux: the
    // stream's): the pads they will be linked to are asked for now, in the links' order.
    void reserveSinks() {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        for (const model::Plan::Link& l : plan.links) {
            GstElement* sink = byName(l.sink.element);
            if (arrived.count(l.src) || !comes(GST_PAD_SOMETIMES, byName(l.src.element), l.src.templateName) || !comes(GST_PAD_REQUEST, sink, l.sink.name)) continue;
            if (GstPad* pad = requestPadOrNumbered(sink, l.sink.name, [this](const std::string& s) { say(s); })) reserved[&l] = pad;
        }
    }

    static void onPadAdded(GstElement* element, GstPad* pad, gpointer self) {
        Impl* impl = static_cast<Impl*>(self);
        if (impl->meter) impl->meter->watchPad(GST_OBJECT_NAME(element), pad);  // before a link lets data through
        impl->onSrcPad(element, pad);
    }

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
        const auto [templateName, presence] = padOrigin(pad);
        const bool always = presence == model::PadPresence::Always;
        int& ordinal = seen[{elementName, templateName}];
        PadInfo info;
        info.key = model::srcKeyOf(elementName, padName, templateName, always, ordinal);
        info.pad = GST_PAD(gst_object_ref(pad));
        info.templateName = templateName;
        info.presence = presence;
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
            // refused: the pad stays free, so it is treated like any other free pad
        }
        if (freePadMode == FreePadMode::TemporaryEnd) {
            attachEnd(stored);
            return;
        }
        if (freePadMode == FreePadMode::GhostFree) {
            ghost(elementName, stored.pad);
            return;
        }
        freePads.push_back(info.key);
        say("free src pad: " + model::displayName(info.key));
    }

    // queue ! typefind ! fakesink in a bin of its own, behind a free src pad: it reads the pad's caps.
    void attachEnd(PadInfo& info) {
        const std::string name = "temp_" + info.key.element + "_" + GST_PAD_NAME(info.pad);
        GstElement* bin = gst_bin_new(name.c_str());
        GstElement* queue = gst_element_factory_make(kQueueFactory, nullptr);
        GstElement* typefind = gst_element_factory_make(kTypefindFactory, nullptr);
        GstElement* fakesink = gst_element_factory_make(kFakesinkFactory, nullptr);
        if (!queue || !typefind || !fakesink) {
            for (GstElement* e : {queue, typefind, fakesink}) {
                if (e) gst_object_unref(e);
            }
            gst_object_unref(bin);
            fail(info.key.element, "unable to build a temporary end: queue, typefind or fakesink is missing");
            return;
        }
        gst_bin_add_many(GST_BIN(bin), queue, typefind, fakesink, nullptr);
        gst_element_link_many(queue, typefind, fakesink, nullptr);
        GstPad* inner = gst_element_get_static_pad(queue, kEndSinkPad);
        GstPad* ghost = gst_ghost_pad_new(kEndSinkPad, inner);
        gst_element_add_pad(bin, ghost);
        gst_object_unref(inner);
        ends.push_back({GST_ELEMENT(gst_object_ref(bin)), GST_ELEMENT(gst_object_ref(typefind)), GST_ELEMENT(gst_object_ref(fakesink))});
        info.end = static_cast<int>(ends.size()) - 1;
        gst_bin_add(GST_BIN(pipeline), bin);
        if (GST_PAD_LINK_FAILED(gst_pad_link(info.pad, ghost))) {
            fail(info.key.element, "unable to link a temporary end to " + info.key.element + "." + GST_PAD_NAME(info.pad));
            return;
        }
        gst_element_sync_state_with_parent(bin);
        say("temporary end: " + name);
    }

    void ghost(const std::string& element, GstPad* pad) {
        const std::string name = model::openName(element, GST_PAD_NAME(pad));
        // The bin's class may have announced it (BinDefinition::pads).
        GstPadTemplate* announced = gst_element_class_get_pad_template(GST_ELEMENT_GET_CLASS(pipeline), name.c_str());
        GstPad* g = announced ? gst_ghost_pad_new_from_template(name.c_str(), pad, announced) : gst_ghost_pad_new(name.c_str(), pad);
        gst_pad_set_active(g, TRUE);
        if (!gst_element_add_pad(pipeline, g)) {
            fail(element, "unable to add the ghost pad " + name);
            return;
        }
        say("ghost pad: " + name);
    }

    // The Always sink pads no planned link goes to. One whose link waits for a Sometimes pad is not free.
    void ghostFreeSinks() {
        for (const auto& node : nodes) {
            for (GstPad* pad : padsOf(node.second, &GstElement::sinkpads)) {
                const SinkPadKey key{node.first, GST_PAD_NAME(pad)};
                const bool planned = std::any_of(plan.links.begin(), plan.links.end(), [&](const model::Plan::Link& l) { return l.sink == key; });
                if (!planned && padOrigin(pad).presence == model::PadPresence::Always) ghost(node.first, pad);
                gst_object_unref(pad);
            }
        }
    }

    // True when src is the typefind of a temporary end: that pad now carries unknown data.
    bool markUnknownData(GstObject* src) {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        for (PadInfo& p : pads) {
            if (p.end < 0 || GST_OBJECT(ends[p.end].typefind) != src) continue;
            p.unknownData = true;
            say("unknown data: " + model::displayName(p.key));
            return true;
        }
        return false;
    }

    static bool hasCaps(GstPad* pad) {
        GstCaps* caps = gst_pad_get_current_caps(pad);
        if (caps) gst_caps_unref(caps);
        return caps != nullptr;
    }

    bool endsHaveCaps() const {
        for (const PadInfo& p : pads) {
            if (p.end < 0 || p.unknownData) continue;
            GstPad* sink = gst_element_get_static_pad(ends[p.end].fakesink, kEndSinkPad);
            const bool has = hasCaps(sink);
            gst_object_unref(sink);
            if (!has) return false;
        }
        return true;
    }

    bool allPlannedLinksConnected() const {
        for (const model::Plan::Link& l : plan.links) {
            if (std::none_of(pads.begin(), pads.end(), [&](const PadInfo& p) { return p.key == l.src && p.linked; })) return false;
        }
        for (const auto& node : nodes) {  // an element with Sometimes src pads has made at least one
            GstElementFactory* factory = gst_element_get_factory(node.second);
            if (!factory) continue;
            bool sometimes = false;
            for (const GList* t = gst_element_factory_get_static_pad_templates(factory); t && !sometimes; t = t->next) {
                const auto* tmpl = static_cast<const GstStaticPadTemplate*>(t->data);
                sometimes = tmpl->direction == GST_PAD_SRC && tmpl->presence == GST_PAD_SOMETIMES;
            }
            if (sometimes && std::none_of(pads.begin(), pads.end(), [&](const PadInfo& p) { return p.key.element == node.first; })) return false;
        }
        return true;
    }

    bool allLinkedPadsHaveCaps() const {
        if (pads.empty() || !allPlannedLinksConnected() || !endsHaveCaps()) return false;
        for (const PadInfo& p : pads) {
            if (!p.linked) continue;
            if (!hasCaps(p.pad)) return false;
            if (GstPad* peer = gst_pad_get_peer(p.pad)) {
                const bool has = hasCaps(peer);
                gst_object_unref(peer);
                if (!has) return false;
            }
        }
        return true;
    }

    std::vector<PadState> padStates() const {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        std::vector<PadState> out;
        for (const auto& node : nodes) {
            for (const PadInfo& info : pads) {
                if (info.key.element != node.first) continue;
                PadState r;
                r.element = info.key.element;
                r.pad = GST_PAD_NAME(info.pad);
                r.identity = model::padText(info.key);
                r.templateName = info.templateName;
                r.presence = info.presence;
                r.isSrc = true;
                r.linked = info.linked;
                r.temporaryEnd = info.end >= 0;
                r.unknownData = info.unknownData;
                GstPad* readFrom = info.end >= 0 ? gst_element_get_static_pad(ends[info.end].fakesink, kEndSinkPad) : info.pad;
                GstCaps* caps = gst_pad_get_current_caps(readFrom);  // a free pad has no caps of its own, its end has
                r.caps = capsText(caps);
                if (caps) gst_caps_unref(caps);
                if (readFrom != info.pad) gst_object_unref(readFrom);
                GstCaps* allowed = gst_pad_get_allowed_caps(info.pad);
                r.allowed = capsText(allowed);
                r.allowedStructures = structures(allowed);
                if (allowed) gst_caps_unref(allowed);
                out.push_back(std::move(r));
            }
            for (GstPad* pad : padsOf(node.second, &GstElement::sinkpads)) {
                PadState r;
                r.element = node.first;
                r.pad = GST_PAD_NAME(pad);
                const PadOrigin origin = padOrigin(pad);
                r.templateName = origin.templateName;
                r.presence = origin.presence;
                r.identity = model::sinkKeyOf(r.element, r.pad, r.templateName, r.presence).name;
                r.linked = gst_pad_is_linked(pad);
                GstCaps* caps = gst_pad_get_current_caps(pad);
                r.caps = capsText(caps);
                if (caps) gst_caps_unref(caps);
                out.push_back(std::move(r));
                gst_object_unref(pad);
            }
        }
        return out;
    }

    Link link(PadInfo& info, const model::Plan::Link& l) {
        const std::string label = model::displayName(info.key) + " -> " + model::displayName(l.sink);
        GstElement* sinkElement = byName(l.sink.element);
        if (!sinkElement) {
            fail(info.key.element, label + ": the target element does not exist");
            return Link::Failed;
        }
        auto refuse = [&](const std::string& reason, bool atSink = false) {
            refused.push_back({info.key, l.sink, reason, atSink});
            say("refused: " + label + ": " + reason);
            return Link::Refused;
        };

        // A Request template asks for a new pad now; every other name must exist already.
        const bool requested = comes(GST_PAD_REQUEST, sinkElement, l.sink.name);
        GstPad* sinkPad = nullptr;
        if (auto r = reserved.extract(&l)) sinkPad = r.mapped();
        else sinkPad = requested ? requestPadOrNumbered(sinkElement, l.sink.name, [this](const std::string& s) { say(s); })
                                 : gst_element_get_static_pad(sinkElement, l.sink.name.c_str());
        if (!sinkPad) return refuse(requested ? "unable to request the sink pad" : "the sink pad does not exist", true);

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
        if (ownsPipeline) gst_element_set_state(pipeline, GST_STATE_NULL);
        std::lock_guard<std::recursive_mutex> lock(mutex);
        for (auto& node : nodes) g_signal_handlers_disconnect_by_data(node.second, this);
    }

    ~Impl() {
        if (pipeline) stop();
        meter.reset();  // after NULL: no streaming thread is inside a probe or a frame callback any more
        frames.reset();
        for (auto& node : nodes) gst_object_unref(node.second);
        for (PadInfo& p : pads) gst_object_unref(p.pad);
        for (auto& r : reserved) gst_object_unref(r.second);
        for (End& e : ends) {
            gst_object_unref(e.fakesink);
            gst_object_unref(e.typefind);
            gst_object_unref(e.bin);
        }
        if (bus) gst_object_unref(bus);
        if (pipeline && ownsPipeline) gst_object_unref(pipeline);
    }
};

LivePipeline::CreateResult LivePipeline::create(const model::Plan& plan, const Options& options, LogFn log) {
    auto impl = std::make_unique<Impl>();
    impl->plan = plan;
    impl->freePadMode = options.freePads;
    impl->log = std::move(log);
    impl->pipeline = gst_pipeline_new("gps-pipeline");
    impl->bus = gst_element_get_bus(impl->pipeline);
    if (auto error = impl->build(options)) return {nullptr, error};
    return {std::unique_ptr<LivePipeline>(new LivePipeline(std::move(impl))), std::nullopt};
}

LivePipeline::LivePipeline(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

std::variant<std::unique_ptr<InBin>, BuildError> InBin::build(_GstBin* bin, const model::Plan& plan, LogFn log) {
    auto impl = std::make_unique<LivePipeline::Impl>();
    impl->plan = plan;
    impl->freePadMode = FreePadMode::GhostFree;
    impl->log = std::move(log);
    impl->pipeline = GST_ELEMENT(bin);
    impl->ownsPipeline = false;
    if (auto error = impl->build(Options{})) return *error;
    return std::unique_ptr<InBin>(new InBin(std::move(impl)));
}

InBin::InBin(std::unique_ptr<LivePipeline::Impl> impl) : impl_(std::move(impl)) {}
InBin::~InBin() = default;

LivePipeline::~LivePipeline() = default;

bool LivePipeline::play() {
    impl_->say("PLAYING");
    const GstStateChangeReturn change = gst_element_set_state(impl_->pipeline, GST_STATE_PLAYING);
    if (impl_->meter && change == GST_STATE_CHANGE_NO_PREROLL) impl_->meter->live();
    return change != GST_STATE_CHANGE_FAILURE;
}

bool LivePipeline::pause() {
    impl_->say("PAUSED");
    return gst_element_set_state(impl_->pipeline, GST_STATE_PAUSED) != GST_STATE_CHANGE_FAILURE;
}

void LivePipeline::start() {
    const GstStateChangeReturn paused = gst_element_set_state(impl_->pipeline, GST_STATE_PAUSED);
    impl_->live = paused == GST_STATE_CHANGE_NO_PREROLL;
    if (paused == GST_STATE_CHANGE_FAILURE) {
        impl_->say("PAUSED was refused, waiting for the bus message");
        return;
    }
    impl_->say(impl_->live ? "PLAYING (live)" : "PLAYING");
    if (gst_element_set_state(impl_->pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE)
        impl_->say("PLAYING was refused, waiting for the bus message");
}

bool LivePipeline::isLive() const { return impl_->live; }

std::optional<BusEvent> LivePipeline::pollBus(int timeoutMs) {
    const auto types = static_cast<GstMessageType>(GST_MESSAGE_ERROR | GST_MESSAGE_WARNING | GST_MESSAGE_EOS | GST_MESSAGE_ASYNC_DONE |
                                                   (impl_->meter ? GST_MESSAGE_QOS : 0));
    GstMessage* msg = gst_bus_timed_pop_filtered(impl_->bus, static_cast<GstClockTime>(timeoutMs) * GST_MSECOND, types);
    if (!msg) return std::nullopt;
    if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_QOS) {  // back at once: a stream of these must not hold the caller up
        impl_->meter->qos(impl_->planElementOf(GST_MESSAGE_SRC(msg)), msg);
        gst_message_unref(msg);
        return std::nullopt;
    }
    BusEvent event{BusEvent::Kind::Eos, "", "", ""};
    if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ASYNC_DONE) {
        const bool own = GST_MESSAGE_SRC(msg) == GST_OBJECT(impl_->pipeline);  // a child's preroll says nothing yet
        gst_message_unref(msg);
        if (!own) return std::nullopt;
        impl_->say("bus: ASYNC_DONE");
        event.kind = BusEvent::Kind::AsyncDone;
        return event;
    }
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
        event.text = errorText(error, debug);
        event.message = event.element + ": " + event.text;
        impl_->say(std::string("bus: ") + (isError ? "ERROR " : "WARNING ") + event.message);
        if (isError && impl_->markUnknownData(GST_MESSAGE_SRC(msg))) event.kind = BusEvent::Kind::UnknownData;
        g_clear_error(&error);
        g_free(debug);
    }
    gst_message_unref(msg);
    return event;
}

bool LivePipeline::sendEos() {
    impl_->frames->end();  // in any state: an end is only one more thing in their queue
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

Readiness LivePipeline::readiness() const {
    std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
    return Readiness{impl_->endsHaveCaps(), impl_->allLinkedPadsHaveCaps(), impl_->allPlannedLinksConnected()};
}

std::vector<PadState> LivePipeline::pads() const { return impl_->padStates(); }

std::vector<model::MeterReading> LivePipeline::readMeter() { return impl_->meter ? impl_->meter->read() : std::vector<model::MeterReading>{}; }

std::optional<std::string> LivePipeline::setParam(const std::string& name, const std::string& text) {
    if (auto error = impl_->writeParam(name, text)) return error->message;
    return std::nullopt;
}

std::optional<std::string> LivePipeline::param(const std::string& name) const {
    const model::Plan::Param* p = impl_->plan.param(name);
    GstElement* element = p ? impl_->byName(p->element) : nullptr;
    return element ? propertyText(G_OBJECT(element), p->property) : std::nullopt;
}

std::optional<std::string> LivePipeline::push(const std::string& sinkPort, const Frame& frame) { return impl_->frames->push(sinkPort, frame); }

void LivePipeline::onFrame(const std::string& srcPort, FrameFn fn) { impl_->frames->onFrame(srcPort, std::move(fn)); }

void LivePipeline::stop() { impl_->stop(); }

}  // namespace gps::gst
