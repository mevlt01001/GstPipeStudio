// general.cc – an element of any ports: queues, mailboxes, pads made on request
// or later; see archetype.h.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <string>

#include "forge/codegen/archetype.h"
#include "forge/codegen/literal.h"
#include "forge/spec/spec.h"

namespace gps::forge::codegen {
namespace {

bool QueuedInput(const Port& p) {
  return p.direction == Direction::kSink && p.input == Input::kBoundedQueue;
}

// Coordinated queues: one task takes a buffer from each of them.
std::string Barrier(const Spec& spec) {
  std::string ports;
  for (const Port& p : spec.ports) {
    if (QueuedInput(p)) {
      ports +=
          (ports.empty() ? "" : ", ") + ("sinkPort(" + Quoted(p.name) + ")");
    }
  }
  const std::string policy =
      spec.coordination == Coordination::kPtsWindow
          ? "PtsWindow{" + std::to_string(spec.tolerance_ms) + " * GST_MSECOND}"
          : "AllQueuesReady{}";
  return "    bool start() override {\n"
         "        barrier_.setPorts({" +
         ports +
         "});\n"
         "        barrier_.setPolicy(" +
         policy + ");\n" + R"cpp(        barrier_.resetUnblock();
        driver_.setUnblockCallback([this] { barrier_.unblock(); });
        return driver_.start(this, [this] {
            std::vector<std::optional<Buffer>> batch;
            const auto status = barrier_.acquire(batch);
            if (status == BarrierStatus::Timeout) return;
            if (status == BarrierStatus::Eos) endStream();
            if (status != BarrierStatus::Ready || processBatch(batch) != GST_FLOW_OK) driver_.pause();
        });
    }

    void unblock() override { driver_.unblock(); }

    bool stop() override {
        driver_.stop();
        barrier_.setPorts({});
        return true;
    }

    BarrierCoordinator barrier_;
    TaskDriver driver_;
)cpp";
}

// Queues on their own: a task for each.
const char* const kDrivers = R"cpp(    bool start() override {
        for (auto* input : allSinkPorts()) {
            if (input->inputMode() != InputMode::BoundedQueue) continue;
            auto driver = std::make_unique<TaskDriver>();
            auto* worker = driver.get();
            worker->setUnblockCallback([input] { input->unblock(); });
            drivers_.push_back(std::move(driver));
            if (!worker->start(this, [this, input, worker] {
                auto buffer = input->pop();
                if (!buffer) {
                    if (input->isEos() && input->name() == primaryInput()) endStream();
                    worker->pause();
                    return;
                }
                if (process(input->name(), std::move(*buffer)) != GST_FLOW_OK) worker->pause();
            })) {
                stop();
                return false;
            }
        }
        return true;
    }

    void unblock() override {
        for (const auto& driver : drivers_) driver->unblock();
    }

    bool stop() override {
        for (const auto& driver : drivers_) driver->stop();
        drivers_.clear();
        return true;
    }

    std::vector<std::unique_ptr<TaskDriver>> drivers_;
)cpp";

std::string MailboxDefault(const Port& port) {
  if (CapsText(port) != "application/x-float") {
    return "textBuffer(" + Quoted(port.mailbox_default) + ")";
  }
  return "Buffer::fromPod(static_cast<float>(" +
         Number(static_cast<float>(FloatOf(port.mailbox_default).value_or(0))) +
         "))";
}

// open(): the pads that are not templates alone, the mailboxes' defaults, who
// hears the Direct inputs, which input the outputs follow.
std::string Opened(const Spec& spec, const Port* primary) {
  std::string text = "    bool open() override {\n";
  for (const Port& port : spec.ports) {
    const std::string name = Quoted(port.name);
    if (port.direction == Direction::kSrc &&
        port.presence == Presence::kSometimes) {
      text += "        if (!srcPort(" + name + ")) addSometimesSrcPort(" +
              name + ", " + Caps(port) + ", " + name + ");\n";
    }
    if (port.direction == Direction::kSink &&
        port.presence == Presence::kAlways && port.input == Input::kMailbox &&
        !port.mailbox_default.empty()) {
      text += "        sinkPort(" + name + ")->setDefault(" +
              MailboxDefault(port) + ");\n";
    }
  }
  text += R"cpp(        for (auto* input : allSinkPorts()) {
            if (input->inputMode() != InputMode::Direct) continue;
            input->setDirectCallback([this, input](Buffer buffer) {
                return process(input->name(), std::move(buffer));
            });
        }
)cpp";
  if (primary) {
    text += "        for (auto* src : allSrcPorts()) linkInternal(*sinkPort(" +
            Quoted(primary->name) + "), *src);\n";
  }
  return text + "        noMorePads();\n        return true;\n    }\n";
}

std::string Options(const Spec& spec) {
  const bool coordinated = spec.coordination != Coordination::kIndependent;
  const auto found =
      std::find_if(spec.ports.begin(), spec.ports.end(), [&](const Port& p) {
        return p.direction == Direction::kSink &&
               p.presence == Presence::kAlways &&
               (coordinated ? p.input == Input::kBoundedQueue
                            : p.input != Input::kMailbox);
      });
  const Port* primary = found == spec.ports.end() ? nullptr : &*found;
  std::string text = "    void configure() { setSinkRole(" +
                     std::string(Boolean(!Has(spec, Direction::kSrc))) +
                     "); }\n" + Opened(spec, primary);
  if (coordinated) {
    text += Barrier(spec);
  } else if (std::any_of(spec.ports.begin(), spec.ports.end(), QueuedInput)) {
    text += kDrivers;
  }
  return text + "    static constexpr const char* primaryInput() { return " +
         Quoted(primary ? primary->name : "") + "; }\n";
}

std::string Machinery(const Spec& spec) {
  std::string text =
      R"cpp(    bool onSinkCaps(SinkPort& port, const Caps& input) override {
        if (port.name() != primaryInput()) return true;
        for (auto* src : allSrcPorts()) {
            const auto output = input.intersect(src->templateCaps());
            if (!output.isFixed()) return false;
            src->setCaps(output);
        }
        return true;
    }

    bool onSinkEvent(SinkPort& port, GstEvent* event) override {
        switch (GST_EVENT_TYPE(event)) {
        case GST_EVENT_EOS:
            if (port.name() == primaryInput() && port.inputMode() == InputMode::Direct) endStream();
            gst_event_unref(event);
            return true;
        case GST_EVENT_SEGMENT:
            if (port.name() == primaryInput()) {
                GstSegment segment;
                gst_event_copy_segment(event, &segment);
                for (auto* src : allSrcPorts()) src->setSegment(segment);
            }
            gst_event_unref(event);
            return true;
        case GST_EVENT_STREAM_START:
            if (port.name() == primaryInput()) {  // the stream keeps its id
                const gchar* id = nullptr;
                gst_event_parse_stream_start(event, &id);
                const auto outputs = allSrcPorts();
                for (auto* src : outputs) {
                    src->setStreamId(std::string(id ? id : "") +
                                     (outputs.size() > 1 ? "/" + src->name() : ""));
                }
            }
            gst_event_unref(event);
            return true;
        case GST_EVENT_CAPS:  // onSinkCaps has it; the outputs send their own
            gst_event_unref(event);
            return true;
        default:
            return Element::onSinkEvent(port, event);
        }
    }

    void endStream() {
        if (isSinkRole()) postOrDeferEos();
        for (auto* src : allSrcPorts()) src->pushEos();
    }
)cpp";
  if (spec.coordination != Coordination::kIndependent) {
    text += R"cpp(
    GstFlowReturn processBatch(std::vector<std::optional<Buffer>>& batch) {
        // One buffer from each coordinated input, in the pads' order; the
        // first goes to the work.
        if (batch.empty() || !batch.front()) return GST_FLOW_OK;
        return process(primaryInput(), std::move(*batch.front()));
    }
)cpp";
  }
  return text;
}

std::string Work(const Spec& spec) {
  std::string text =
      "        // A mailbox input's newest buffer: "
      "sinkPort(\"name\")->latest().\n"
      "        if (input != primaryInput()) return GST_FLOW_OK;\n";
  if (!Has(spec, Direction::kSrc)) text += "        commitPreroll();\n";
  return text + R"cpp(        GstFlowReturn result = GST_FLOW_OK;
        for (auto* src : allSrcPorts()) {
            if (gst_pad_is_linked(src->pad())) result = src->push(buffer);
            if (result != GST_FLOW_OK) return result;
        }
        return result;
)cpp";
}

}  // namespace

const ArchetypeCode kGeneral{
    "Element",
    Options,
    Machinery,
    "    GstFlowReturn process(const std::string& input, Buffer buffer) {\n",
    Work,
};

}  // namespace gps::forge::codegen
