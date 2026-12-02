// graph.h – the user's decisions as data, and every rule that edits them (SPEC 3 and 4).
// No GStreamer and no Qt in here: the GUI links this library, the engine builds pipelines from it.
#pragma once

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "pads.h"

namespace gps {

// The single deliberate exception to "no element specific code" (SPEC 4.4).
inline constexpr const char* kQueueFactory = "queue";
inline constexpr const char* kQueueSinkPad = "sink";  // the queue's pad names belong to the same exception
inline constexpr const char* kQueueSrcPad = "src";

// What the rules need to know about a factory. The caller supplies it:
// the GUI from gps-inspect, the engine from the registry.
struct FactoryTraits {
    bool isSource = false;  // no sink pad template
};
using TraitsFn = std::function<FactoryTraits(const std::string& factory)>;

using Props = std::map<std::string, std::string>;  // property name -> text, only what the user changed

struct FactoryDefinition {
    bool isSource = false;  // no sink template
    std::vector<Pad> templates;
    bool isSink = false;    // no src template
};

struct Element {
    std::string name;     // unique, "<factory>_<N>" with non-alphanumerics turned into '_'
    std::string factory;
    std::string group;    // the innermost template instance it belongs to (TemplateInstance::id), "" when standalone
    Props props;
    std::vector<Pad> pads; // Derived from factory templates and the current run; not serialized.
    std::map<std::string, int> requestSrc;   // Request src template -> how many pads to ask for before the run
    std::map<std::string, int> requestSink;  // Request sink template -> how many sink pads requested
    double x = 0, y = 0;                     // canvas position: presentation only, never saved (nice alignment places it)
};

struct Connection {
    std::string srcElement;
    std::string srcPad;      // identity: pad name (Always) or "<template>#<k>" (Sometimes and Request)
    std::string sinkElement;
    std::string sinkPad;     // pad name (Always) or template name (Request: every link asks for its own pad)
    std::string caps;        // the user's caps choice for this link, "" = Otomatik
    Props sinkPadProps;      // properties of the sink pad this link creates, e.g. xpos
};

struct ExposedParam {
    std::string name;      // what gst-launch and gps-run call it
    std::string element;   // plan element
    std::string property;  // its property; "caps.<field>" / "<srcpad>.caps.<field>": a field of the caps on its src link
};

// A placed copy of a library template. Its members are ordinary elements whose Element::group names it; a nested
// instance names the one around it in parent. Everything a template instance knows is presentation: the engine never
// reads it, and a conf with instances runs like the same conf without them.
struct TemplateInstance {
    std::string id;            // "<Template>#<n>", unique in its Graph
    std::string templateName;  // the library template it is a copy of
    int revision = 0;          // the library revision it was copied from
    std::string parent;        // the instance around it, "" at the top
    std::vector<ExposedParam> params;          // its parameters: properties and caps fields of its members
    std::map<std::string, std::string> local;  // member element or nested instance -> its name inside the template
    std::string signature;     // content fingerprint at the last sync with the library (templates.h)
};

// What an edit deleted.
struct Removal {
    std::vector<std::string> elements;
    int links = 0;
};

struct Addition {
    std::string element;  // name of the new element, "" when the edit was refused
    Removal removed;
};

class Graph {
public:
    std::string name = "pipeline";
    bool complete = false;  // written by Save: the last update left no free src pad
    int nextId = 0;         // names are never reused
    int revision = 0;       // a template's library revision; 0 for a project
    std::vector<Element> elements;
    std::vector<Connection> links;
    std::vector<ExposedParam> exposed;
    std::vector<TemplateInstance> instances;

    // ---- lookup
    const Element* find(const std::string& name) const;
    Element* find(const std::string& name);
    const TemplateInstance* instance(const std::string& id) const;
    TemplateInstance* instance(const std::string& id);
    // Template containment, read from the graph alone: the instance an element or an instance sits in one level up
    // ("" at the top), and whether it is inside an instance at any depth.
    std::string groupOf(const std::string& elementOrInstance) const;
    bool isInside(const std::string& elementOrInstance, const std::string& instanceId) const;
    std::string sinkIdentity(size_t link) const;
    PadRef srcOf(size_t link) const;   // the pads at the two ends of a link
    PadRef sinkOf(size_t link) const;
    int linkFrom(const std::string& srcElement, const std::string& srcPad) const;  // index, or -1 for a free src pad
    int linkInto(const std::string& sinkElement, const std::string& sinkIdentity) const;  // index, or -1 for a free sink pad
    std::vector<int> linksFromElement(const std::string& srcElement) const;
    std::vector<int> linksInto(const std::string& sinkElement) const;
    bool sinkPadTaken(const std::string& sinkElement, const std::string& sinkPad) const;  // Always pads only
    bool wouldCycle(const std::string& srcElement, const std::string& sinkElement) const;
    // Column of every element: the longest chain of links that leads to it (sources are 0). Empty when links form a cycle.
    std::map<std::string, int> levels() const;
    static std::string ouroborosMessage(const std::string& srcElement, const std::string& sinkElement);
    // Elements reachable from a Source (SRC): an element with an empty sink has an empty src and is not tracked.
    std::vector<std::string> trackedElements(const TraitsFn& traits) const;
    bool isElementTracked(const std::string& name, const TraitsFn& traits) const;
    Graph trackedSubplan(const TraitsFn& traits) const;
    // The named elements with the links, exposed properties and whole template instances among them; a part of an
    // instance comes as plain elements.
    Graph subgraph(const std::vector<std::string>& names) const;
    bool empty() const { return elements.empty(); }
    std::vector<std::string> elementNames() const;  // every element's name, in order
    std::vector<std::string> factories() const;     // the factories its elements use, each once, in order
    // Linked pads of an element per Request (or Sometimes) template: src links by their "<template>#<k>" identity,
    // sink links by the template they name. The fewest pads a count may ask for.
    std::map<std::string, int> linkedRequestPads(const std::string& element, Pad::Direction direction) const;
    std::pair<double, double> topLeft() const;  // the top left corner of its elements' positions; (0, 0) when empty

    // ---- additions
    std::string addElement(const std::string& factory, const Props& props = {}, double x = 0, double y = 0);
    std::string addSource(const std::string& factory, const Props& props = {}, double x = 0, double y = 0);
    // New element behind a free src pad, stored at (x, y). Refused ("" ) when the pad is taken.
    std::string addAfter(const std::string& srcElement, const std::string& srcPad, const std::string& factory,
                         const std::string& sinkPad, const Props& props = {}, double x = 0, double y = 0);
    // Free src pad to a free Always sink pad or a new Request pad of an element already in the plan.
    bool linkExisting(const std::string& srcElement, const std::string& srcPad, const std::string& sinkElement,
                      const std::string& sinkPad, const std::string& caps = "", const Props& sinkPadProps = {});

    // ---- edits
    bool setProps(const std::string& element, const Props& props);  // replaces the element's changed properties
    bool setCaps(const std::string& srcElement, const std::string& srcPad, const std::string& caps);
    bool setSinkPadProps(const std::string& srcElement, const std::string& srcPad, const Props& props);
    // Fewer pads than are linked is refused. Linked pads are renumbered #0.., the free ones come after them.
    bool setRequestSrc(const std::string& element, const std::string& templateName, int count);
    bool setRequestSink(const std::string& element, const std::string& templateName, int count);
    void setExposed(const std::vector<ExposedParam>& params);

    // ---- free-form edits (no automatic pruning of downstream elements)
    // Disconnects a single link without deleting downstream elements.
    bool disconnectLink(const std::string& srcElement, const std::string& srcPad);
    // Removes every link whose both ends are among the elements; false when there was none. Nothing else is deleted.
    bool disconnectBetween(const std::set<std::string>& elements);
    // Deletes one or more elements (subgraph). If autoHeal is true and the subgraph had unambiguously 1 external incoming link
    // and 1 external outgoing link, those two external neighbours are automatically linked together.
    bool deleteElements(const std::vector<std::string>& names, bool autoHeal = true, int exitTotalSrcPads = 1);
    bool deleteElement(const std::string& name, bool autoHeal = true, int totalSrcPads = 1);
    // Adapts a dragged element onto an existing link (srcElement.srcPad -> oldSink) without changing any existing links of elementName:
    // - 1 free sink & 1 free src -> E1.src -> E3.sink and E3.src -> E2.sink
    // - 1 free sink & 0 free src -> E1.src -> E3.sink (E2.sink becomes free)
    // - 0 free sink & 1 free src -> E3.src -> E2.sink (E1.src becomes free)
    bool spliceElement(const std::string& elementName, const std::string& linkSrcElement, const std::string& linkSrcPad,
                       const std::vector<std::string>& freeSinkPads, const std::vector<std::string>& freeSrcPads);
    // Adapts a multi-element custom group/chain onto an existing link using its external entry sink pad and exit src pad.
    bool spliceChain(const std::string& linkSrcElement, const std::string& linkSrcPad,
                     const std::vector<std::pair<std::string, std::string>>& freeSinkPads,
                     const std::vector<std::pair<std::string, std::string>>& freeSrcPads);

    // ---- removals. The free canvas keeps what is downstream: only the link, or the element behind it, goes.
    Removal cut(const std::string& srcElement, const std::string& srcPad, const TraitsFn& traits);
    Addition replace(const std::string& srcElement, const std::string& srcPad, const std::string& factory,
                     const std::string& sinkPad, const Props& props, const TraitsFn& traits);

    // ---- the queue shortcut
    std::string insertQueue(const std::string& srcElement, const std::string& srcPad);  // "" if the pad is free
    bool removeQueue(const std::string& queueName);

    // Checks authored topology and references, independently of the installed factories.
    bool validate(std::string* error = nullptr) const;

    // ---- text form: the graph written as it is. Reading, the project form and files are conf.h's.
    // Inline: every element, template members too (temporary files, the clipboard, the library's own files).
    // Reference: a project's conf. An unchanged top-level template copy is written like an element, by its template's
    // name, revision and parameter values (as props); a link across its border names the copy and "<member>.<pad>",
    // the member's name inside the template. Like an import: the content comes from the template's own file.
    enum class Form { Inline, Reference };
    std::string toConf() const;  // inline
    // The copies the reference form writes by their template, as conf.h works them out: the copy around each of their
    // members and nested instances, and each copy with its parameter values.
    struct ReferencedCopies {
        std::map<std::string, std::string> owner;
        std::vector<std::pair<std::string, std::vector<std::pair<std::string, std::string>>>> copies;  // id, (param, value)
    };
    std::string writeConf(Form form, const ReferencedCopies& referenced = {}) const;

private:
    std::string newName(const std::string& factory);
    void dropElement(const std::string& name, Removal* removed);
    void dropEmptyInstances();
};

}  // namespace gps
