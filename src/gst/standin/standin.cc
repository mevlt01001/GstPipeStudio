// standin.cc – see standin.h.
// SPDX-License-Identifier: MIT
#include "gst/standin/standin.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <gst/base/gstbasesink.h>
#include <gst/gst.h>

#include "gst/base/gst.h"
#include "os/files/files.h"

namespace gps::gst {
namespace {

// ---- which elements, and where they write

// Whether an element's class has the word: "Sink/File", "Sink/Network".
bool IsKind(GstElement* e, const char* word) {
  const gchar* what = gst_element_class_get_metadata(
      GST_ELEMENT_GET_CLASS(e), GST_ELEMENT_METADATA_KLASS);
  return what != nullptr && std::strstr(what, word) != nullptr;
}
bool SaysItWrites(GstElement* e) {
  return IsKind(e, "Sink") && (IsKind(e, "File") || IsKind(e, "Network"));
}

bool HasText(GstElement* e, const char* property) {
  const GParamSpec* spec =
      g_object_class_find_property(G_OBJECT_GET_CLASS(e), property);
  return spec != nullptr && spec->value_type == G_TYPE_STRING;
}

std::string TextOf(GstElement* e, const char* property) {
  gchar* text = nullptr;
  g_object_get(e, property, &text, nullptr);
  return Take(text);
}

// The property that says where a sink writes or sends, and what that is.
struct Place {
  const char* property;
  const char* what;
};
std::optional<Place> PlaceOf(GstElement* sink) {
  if (HasText(sink, "location")) {
    return Place{"location", IsKind(sink, "Network") ? "address" : "file"};
  }
  if (HasText(sink, "socket-path")) return Place{"socket-path", "file"};
  if (!IsKind(sink, "Network") && HasText(sink, "address")) {  // cudaipcsink
    return Place{"address", "file"};
  }
  if (HasText(sink, "proto-lib")) {  // nvmsgbroker
    return Place{"proto-lib", "library for its server"};
  }
  return std::nullopt;
}

// Some that write say it only by such a property (shmsink, rtmp2sink).
bool Writes(GstElement* e) {
  return SaysItWrites(e) || (GST_IS_BASE_SINK(e) && PlaceOf(e));
}

// One that plays or shows on a device, not in a window: a loudspeaker, a
// v4l2 output, the screen without a desktop (kmssink), a DeckLink card.
bool PlaysOnADevice(GstElement* e) {
  if (!GST_IS_BASE_SINK(e)) return false;
  if (IsKind(e, "Audio")) return true;
  GObjectClass* klass = G_OBJECT_GET_CLASS(e);
  return IsKind(e, "Video") &&
         (g_object_class_find_property(klass, "device") != nullptr ||
          g_object_class_find_property(klass, "device-number") != nullptr ||
          g_object_class_find_property(klass, "connector-id") != nullptr);
}

// A camera's source (rtspsrc, rtpsrc) has a sender inside: without its answers
// the pictures may not come. Such a bin says that it is a source and no sink.
bool AnswersACamera(GstElement* e) {
  if (IsKind(e, "File")) return false;
  for (GstObject* o = GST_OBJECT_PARENT(e); o != nullptr;
       o = GST_OBJECT_PARENT(o)) {
    if (GST_OBJECT_FLAG_IS_SET(o, GST_ELEMENT_FLAG_SOURCE) &&
        !GST_OBJECT_FLAG_IS_SET(o, GST_ELEMENT_FLAG_SINK)) {
      return true;
    }
  }
  return false;
}

// What an element writes on the side, by the property that says so.
enum class Says {
  kFile,     // where the file goes
  kFolder,   // where the files go; unset, it is the one the program runs in
  kName,     // the file's name in that folder
  kSwitch,   // that it writes, somewhere of its own choice
  kOptions,  // an encoder's own options, "a=1:b=2"
};
struct Side {
  const char* property;
  Says says;
  bool needed = false;           // a run stops when it cannot be written
  bool read = false;             // what is there is read as well
  const char* beside = nullptr;  // only on an element that has this one too
};
constexpr Side kSides[] = {
    {"location", Says::kFile, true, false, "playlist-location"},  // hlssink
    {"playlist-location", Says::kFile, true},                     // the same
    {"mpd-root-path", Says::kFolder, true},                       // dashsink
    {"mpd-filename", Says::kName},                                // the same
    {"temp-template", Says::kFile, true},  // queue2, downloadbuffer
    {"download-dir", Says::kFolder},       // urisourcebin
    {"moov-recovery-file", Says::kFile},   // qtmux, mp4mux
    {"faststart-file", Says::kFile},       // the same
    {"fixed-output", Says::kFile},         // qtmoovrecover
    {"multipass-cache-file", Says::kFile, false, true},  // x264enc, avenc_*
    {"option-string", Says::kOptions},                   // x264enc, x265enc
    {"stats-file", Says::kFile},                         // avvideocompare
    {"datafile", Says::kFile},                           // motioncells
    {"smart-rec-dir-path", Says::kFolder},               // nvurisrcbin
    {"smart-rec-file-prefix", Says::kName},              // the same
    {"debug-payload-dir", Says::kFolder},                // nvmsgconv
    {"raw-output-file-write", Says::kSwitch},            // nvinfer
    {"dump-of-meta", Says::kSwitch}};                    // nvof

// The options that name a file x264 or x265 writes, or make it write one.
constexpr std::array<std::string_view, 12> kWritingOptions{
    "dump-yuv",
    "opencl",
    "opencl-clbin",
    "stats",
    "pass",
    "csv",
    "csv-log-level",
    "analysis-save",
    "analysis-save-reuse-level",
    "analysis-reuse-file",
    "multi-pass-opt-analysis",
    "multi-pass-opt-distortion"};

std::string WithoutWriting(const std::string& options) {
  std::string left;
  for (std::size_t at = 0; at <= options.size();) {
    const std::size_t end = std::min(options.find(':', at), options.size());
    const std::string option = options.substr(at, end - at);
    std::string name = option.substr(0, option.find('='));
    std::ranges::replace(name, '_', '-');  // to both they are the same
    name.erase(0, name.find_first_not_of("- "));
    if (std::ranges::find(kWritingOptions, name) == kWritingOptions.end()) {
      left += (left.empty() ? "" : ":") + option;
    }
    at = end + 1;
  }
  return left;
}

// ---- a sink that has started and does nothing

class Keeper;

// On an element: the Keeper that has looked at it.
GQuark Mark() {
  static const GQuark kMark = g_quark_from_static_string("gps-standin");
  return kMark;
}

gboolean SinkStarts(GstBaseSink* sink);  // where a run would open its file

GstBaseSinkClass* PlainSink() {
  static auto* const kPlain =
      static_cast<GstBaseSinkClass*>(g_type_class_ref(GST_TYPE_BASE_SINK));
  return kPlain;
}

// A muxer asks first whether it can come back to the start, to finish its
// header: in a file it can.
gboolean AnswerLikeAFile(GstBaseSink* sink, GstQuery* query) {
  if (GST_QUERY_TYPE(query) != GST_QUERY_SEEKING) {
    return PlainSink()->query(sink, query);
  }
  GstFormat format = GST_FORMAT_UNDEFINED;
  gst_query_parse_seeking(query, &format, nullptr, nullptr, nullptr);
  gst_query_set_seeking(query, format, format == GST_FORMAT_BYTES, 0, -1);
  return TRUE;
}

// The methods a class adds to GstElement's become those of plain, an ancestor.
template <class Class>
void TakeBack(Class* mine, const Class* plain) {
  const GstElementClass element = mine->parent_class;
  *mine = *plain;
  mine->parent_class = element;
}

void StandInClass(gpointer klass, gpointer) {
  auto* mine = GST_ELEMENT_CLASS(klass);
  const GType kind = GST_IS_BASE_SINK_CLASS(klass) ? GST_TYPE_BASE_SINK
                     : GST_IS_BIN_CLASS(klass)     ? GST_TYPE_BIN
                                                   : GST_TYPE_ELEMENT;
  const auto* plain = GST_ELEMENT_CLASS(g_type_class_ref(kind));
  mine->elementfactory =
      GST_ELEMENT_CLASS(g_type_class_peek_parent(klass))->elementfactory;
  mine->get_state = plain->get_state;
  mine->set_state = plain->set_state;
  mine->change_state = plain->change_state;
  mine->state_changed = plain->state_changed;
  mine->set_bus = plain->set_bus;
  mine->provide_clock = plain->provide_clock;
  mine->set_clock = plain->set_clock;
  mine->send_event = plain->send_event;
  mine->query = plain->query;
  mine->post_message = plain->post_message;
  mine->set_context = plain->set_context;
  if (kind == GST_TYPE_BIN) {
    TakeBack(GST_BIN_CLASS(klass), GST_BIN_CLASS(plain));
  }
  if (kind == GST_TYPE_BASE_SINK) {
    auto* sink = GST_BASE_SINK_CLASS(klass);
    const bool file =
        sink->query != PlainSink()->query &&
        g_object_class_find_property(G_OBJECT_CLASS(klass), "location");
    TakeBack(sink, PlainSink());
    sink->start = &SinkStarts;
    if (file) sink->query = &AnswerLikeAFile;
  }
}

// The device is opened and asked what it takes, as a run would. It is given
// nothing, and its clock, which goes only while it plays, is not used.
void QuietClass(gpointer klass, gpointer) {
  GST_ELEMENT_CLASS(klass)->provide_clock =
      GST_ELEMENT_CLASS(PlainSink())->provide_clock;
  auto* sink = GST_BASE_SINK_CLASS(klass);
  sink->prepare = PlainSink()->prepare;
  sink->prepare_list = PlainSink()->prepare_list;
  sink->preroll = PlainSink()->preroll;
  sink->render = PlainSink()->render;
  sink->render_list = PlainSink()->render_list;
  sink->wait_event = PlainSink()->wait_event;
}

// One type for each original, and like any type for the life of the process.
GType TypeFrom(GType original, const char* prefix, GClassInitFunc change) {
  static std::mutex mutex;
  const std::lock_guard<std::mutex> lock(mutex);
  const std::string name = std::string(prefix) + g_type_name(original);
  if (const GType known = g_type_from_name(name.c_str())) return known;
  GTypeQuery size;
  g_type_query(original, &size);
  GTypeInfo info{};
  info.class_size = static_cast<guint16>(size.class_size);
  info.class_init = change;
  info.instance_size = static_cast<guint16>(size.instance_size);
  return g_type_register_static(original, name.c_str(), &info,
                                static_cast<GTypeFlags>(0));
}

// The element stays the one that links, signals and the pipeline know; only
// its class changes, to one that adds nothing to an instance.
void Change(GstElement* e, const char* prefix, GClassInitFunc change) {
  auto* instance = reinterpret_cast<GTypeInstance*>(e);
  GTypeClass* original = instance->g_class;
  instance->g_class = static_cast<GTypeClass*>(
      g_type_class_ref(TypeFrom(G_TYPE_FROM_CLASS(original), prefix, change)));
  g_type_class_unref(original);
}

// ---- the pads of one that is no GstBaseSink

GstFlowReturn LetGo(GstPad*, GstObject*, GstBuffer* buffer) {
  gst_buffer_unref(buffer);
  return GST_FLOW_OK;
}
GstFlowReturn LetGoList(GstPad*, GstObject*, GstBufferList* buffers) {
  gst_buffer_list_unref(buffers);
  return GST_FLOW_OK;
}
gboolean LetGoEvent(GstPad*, GstObject*, GstEvent* event) {
  gst_event_unref(event);
  return TRUE;
}

// A bin that sends by itself (rtspclientsink) makes what is behind a pad once
// it is connected. Here the pad gets a sink, which takes what the pad accepts.
void GiveAnEnd(GstPad* pad, GstPad*, gpointer) {
  GstElement* bin = gst_pad_get_parent_element(pad);
  GstElement* filter = gst_element_factory_make("capsfilter", nullptr);
  GstElement* end = gst_element_factory_make("fakesink", nullptr);
  GstCaps* accepts = gst_pad_query_caps(pad, nullptr);
  g_object_set(filter, "caps", accepts, nullptr);
  gst_caps_unref(accepts);
  gst_bin_add_many(GST_BIN(bin), filter, end, nullptr);
  gst_element_link(filter, end);
  GstPad* in = gst_element_get_static_pad(filter, "sink");
  gst_ghost_pad_set_target(GST_GHOST_PAD(pad), in);
  gst_object_unref(in);
  gst_element_sync_state_with_parent(end);
  gst_element_sync_state_with_parent(filter);
  gst_object_unref(bin);
}

gboolean CutOff(GstElement*, GstPad* pad, gpointer) {
  if (!GST_PAD_IS_SINK(pad)) return TRUE;
  if (!GST_IS_GHOST_PAD(pad)) {
    gst_pad_set_chain_function(pad, &LetGo);
    gst_pad_set_chain_list_function(pad, &LetGoList);
    gst_pad_set_event_function(pad, &LetGoEvent);
  } else if (gst_pad_is_linked(pad)) {
    GiveAnEnd(pad, nullptr, nullptr);
  } else {
    g_signal_connect(pad, "linked", G_CALLBACK(&GiveAnEnd), nullptr);
  }
  return TRUE;
}

// ---- one pipeline

class Keeper {
 public:
  void Watch(GstElement* pipeline) {
    pipeline_ = GST_OBJECT(pipeline);
    Look(pipeline);
    if (!GST_IS_BIN(pipeline)) return;
    g_signal_connect(pipeline, "deep-element-added", G_CALLBACK(&Added), this);
    GstIterator* all = gst_bin_iterate_recurse(GST_BIN(pipeline));
    while (gst_iterator_foreach(all, &Each, this) == GST_ITERATOR_RESYNC) {
      gst_iterator_resync(all);
    }
    gst_iterator_free(all);
  }

  // What a run would say about the place the sink writes or sends to.
  void CheckPlace(GstElement* sink) {
    const auto place = PlaceOf(sink);
    if (!place) return;
    const std::string value = TextOf(sink, place->property);
    if (!value.empty()) {
      CheckFile(sink, place->property, FileIn(*place, value));
    } else if (SaysItWrites(sink) ||
               std::strcmp(place->property, "location") != 0) {
      Tell(sink, place->property,
           std::string(" has no ") + place->what + ": set its " +
               place->property);
    }
  }

  std::vector<StandIns::Problem> Problems() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return problems_;
  }

 private:
  static void Added(GstBin*, GstBin*, GstElement* e, gpointer self) {
    static_cast<Keeper*>(self)->Look(e);
  }
  static void Each(const GValue* value, gpointer self) {
    static_cast<Keeper*>(self)->Look(GST_ELEMENT(g_value_get_object(value)));
  }

  void Look(GstElement* e) {
    if (g_object_get_qdata(G_OBJECT(e), Mark()) != nullptr) return;
    g_object_set_qdata(G_OBJECT(e), Mark(), this);
    if (!Writes(e)) {
      if (PlaysOnADevice(e)) Change(e, "GpsQuiet", &QuietClass);
      for (const Side& side : kSides) HoldBack(e, side);
      return;
    }
    if (AnswersACamera(e)) return;
    Change(e, "GpsStandIn", &StandInClass);
    if (GST_IS_BASE_SINK(e)) return;  // it says when it starts
    CheckPlace(e);
    g_signal_connect(e, "pad-added", G_CALLBACK(&CutOff), nullptr);
    gst_element_foreach_sink_pad(e, &CutOff, nullptr);
  }

  // What the element would write on the side goes to a folder of our own, or is
  // not written; also when the property is set later (a splitmuxsink gives its
  // muxers theirs when they are in it).
  void HoldBack(GstElement* e, const Side& side) {
    GObjectClass* klass = G_OBJECT_GET_CLASS(e);
    const GParamSpec* spec = g_object_class_find_property(klass, side.property);
    const GType type =
        side.says == Says::kSwitch ? G_TYPE_BOOLEAN : G_TYPE_STRING;
    if (spec == nullptr || spec->value_type != type ||
        (side.beside != nullptr && !HasText(e, side.beside))) {
      return;
    }
    Set(e, side);
    g_signal_connect(e, (std::string("notify::") + side.property).c_str(),
                     G_CALLBACK(&SetAgain), this);
  }
  static void SetAgain(GObject* e, GParamSpec* spec, gpointer self) {
    for (const Side& side : kSides) {
      if (std::strcmp(side.property, spec->name) == 0) {
        static_cast<Keeper*>(self)->Set(GST_ELEMENT(e), side);
      }
    }
  }

  // Nothing when it is held back already.
  void Set(GstElement* e, const Side& side) {
    if (side.says == Says::kSwitch) {
      gboolean on = FALSE;
      g_object_get(e, side.property, &on, nullptr);
      if (on) g_object_set(e, side.property, FALSE, nullptr);
      return;
    }
    const std::string was = TextOf(e, side.property);
    std::string now = was;
    switch (side.says) {
      case Says::kFile:
        if (!was.empty() && !IsOurs(was)) now = Moved(e, side, was);
        break;
      case Says::kFolder:
        if (!IsOurs(was)) now = Moved(e, side, was);
        break;
      case Says::kName:
        now = was.substr(was.find_last_of('/') + 1);
        break;
      default:
        now = WithoutWriting(was);
    }
    if (now != was) g_object_set(e, side.property, now.c_str(), nullptr);
  }

  // Another place for it, in a folder of our own.
  std::string Moved(GstElement* e, const Side& side, const std::string& was) {
    const bool folder = side.says == Says::kFolder;
    if (side.needed) {
      CheckFile(e, side.property,
                !folder       ? was
                : was.empty() ? "./"
                              : was + "/");
    }
    std::string here = NewFolder();
    if (!folder) here += was.substr(was.find_last_of('/') + 1);
    if (side.read) {
      for (const char* part : {"", ".mbtree"}) {  // x264 keeps two
        if (os::Exists(was + part)) os::CopyFile(was + part, here + part);
      }
    }
    return here;
  }

  bool IsOurs(const std::string& path) const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return folder_ && path.starts_with(folder_->path() + "/");
  }

  std::string NewFolder() {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!folder_) folder_ = std::make_unique<os::TempFolder>("gps-check");
    const std::string made =
        folder_->path() + "/" + std::to_string(++folders_) + "/";
    os::MakeFolder(made);
    return made;
  }

  // The file a sink's place names; "" when it is somewhere else.
  static std::string FileIn(const Place& place, const std::string& value) {
    if (value.rfind("file://", 0) == 0) {
      return Take(g_filename_from_uri(value.c_str(), nullptr, nullptr));
    }
    const bool is_file = std::strcmp(place.what, "file") == 0 &&
                         value.find("://") == std::string::npos;
    return is_file ? value : "";
  }

  void CheckFile(GstElement* e, const char* property, const std::string& file) {
    // A pattern (frame%05d.jpg) is no file, but the folder it is in is one.
    if (file.empty() || os::FolderOf(file).find('%') != std::string::npos) {
      return;
    }
    if (auto why = os::WhyNotWritable(file)) Tell(e, property, ": " + *why);
  }

  // Names the element a user can change: the outermost one that has the
  // property, and before it the one of the pipeline it is in.
  void Tell(GstElement* e, const char* property, const std::string& what) {
    GstObject *owner = GST_OBJECT(e), *named = owner;
    for (GstObject* o = owner; o != nullptr && o != pipeline_;
         o = GST_OBJECT_PARENT(o)) {
      owner = o;
      if (HasText(GST_ELEMENT(o), property)) named = o;
    }
    const std::string name = GST_OBJECT_NAME(owner);
    std::string message = name;
    if (named != owner) message += std::string(": ") + GST_OBJECT_NAME(named);
    message += what;
    const std::lock_guard<std::mutex> lock(mutex_);
    if (std::none_of(problems_.begin(), problems_.end(),
                     [&](const auto& p) { return p.message == message; })) {
      problems_.push_back({name, message});
    }
  }

  GstObject* pipeline_ = nullptr;
  mutable std::mutex mutex_;  // elements come and start on any thread
  std::unique_ptr<os::TempFolder> folder_;  // made when something goes there
  int folders_ = 0;
  std::vector<StandIns::Problem> problems_;
};

gboolean SinkStarts(GstBaseSink* sink) {
  static_cast<Keeper*>(g_object_get_qdata(G_OBJECT(sink), Mark()))
      ->CheckPlace(GST_ELEMENT(sink));
  return TRUE;
}

}  // namespace

struct StandIns::Impl {
  Keeper keeper;
};

StandIns::StandIns() : impl_(std::make_unique<Impl>()) {}
StandIns::~StandIns() = default;

void StandIns::Watch(_GstElement* pipeline) { impl_->keeper.Watch(pipeline); }

std::vector<StandIns::Problem> StandIns::Problems() const {
  return impl_->keeper.Problems();
}

}  // namespace gps::gst
