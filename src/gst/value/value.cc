// value.cc – see value.h.
// SPDX-License-Identifier: MIT
#include "gst/value/value.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "gst/base/gst.h"
#include "gst/value/caps.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"

namespace gps::gst {
namespace {

std::string Trim(const std::string& text) {
  const size_t a = text.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  return text.substr(a, text.find_last_not_of(" \t\r\n") - a + 1);
}

// The shortest text that reads back as the same float or double.
std::string Shortest(double value, bool is_float) {
  char buf[40];
  for (int digits = 1; digits <= 17; ++digits) {
    std::snprintf(buf, sizeof buf, "%.*g", digits, value);
    const double back = std::strtod(buf, nullptr);
    if (is_float ? static_cast<float>(back) == static_cast<float>(value)
                 : back == value) {
      break;
    }
  }
  return buf;
}

// "allowed range is 0 to 1" for numbers, "" for other kinds.
std::string RangeOf(GParamSpec* spec) {
  std::string lo, hi;
#define GPS_RANGE(TEST, CAST, CONV) \
  if (TEST(spec)) {                 \
    lo = CONV(CAST(spec)->minimum); \
    hi = CONV(CAST(spec)->maximum); \
  }
  auto s = [](std::int64_t v) { return std::to_string(v); };
  auto u = [](std::uint64_t v) { return std::to_string(v); };
  auto f = [](double v) { return Shortest(v, true); };
  auto d = [](double v) { return Shortest(v, false); };
  GPS_RANGE(G_IS_PARAM_SPEC_INT, G_PARAM_SPEC_INT, s)
  GPS_RANGE(G_IS_PARAM_SPEC_UINT, G_PARAM_SPEC_UINT, u)
  GPS_RANGE(G_IS_PARAM_SPEC_INT64, G_PARAM_SPEC_INT64, s)
  GPS_RANGE(G_IS_PARAM_SPEC_UINT64, G_PARAM_SPEC_UINT64, u)
  GPS_RANGE(G_IS_PARAM_SPEC_LONG, G_PARAM_SPEC_LONG, s)
  GPS_RANGE(G_IS_PARAM_SPEC_ULONG, G_PARAM_SPEC_ULONG, u)
  GPS_RANGE(G_IS_PARAM_SPEC_CHAR, G_PARAM_SPEC_CHAR, s)
  GPS_RANGE(G_IS_PARAM_SPEC_UCHAR, G_PARAM_SPEC_UCHAR, u)
  GPS_RANGE(G_IS_PARAM_SPEC_FLOAT, G_PARAM_SPEC_FLOAT, f)
  GPS_RANGE(G_IS_PARAM_SPEC_DOUBLE, G_PARAM_SPEC_DOUBLE, d)
#undef GPS_RANGE
  return lo.empty() ? "" : "allowed range is " + lo + " to " + hi;
}

std::optional<std::string> why(GObject* object, const std::string& property,
                               const std::string& text) {
  GParamSpec* spec = g_object_class_find_property(G_OBJECT_GET_CLASS(object),
                                                  property.c_str());
  if (!spec) return "there is no such property";
  if (!(spec->flags & G_PARAM_WRITABLE)) return "the property is read-only";
  if (spec->flags & G_PARAM_CONSTRUCT_ONLY) {
    return "it can only be set when the element is created";
  }
  if (spec->owner_type == GST_TYPE_OBJECT) {
    return "GStreamer keeps it for itself, a pipeline cannot change it";
  }

  const GType kind = G_TYPE_FUNDAMENTAL(spec->value_type);
  const bool unsigned_number = kind == G_TYPE_UINT || kind == G_TYPE_UINT64 ||
                               kind == G_TYPE_ULONG || kind == G_TYPE_UCHAR;
  const bool needs_value =
      unsigned_number || kind == G_TYPE_INT || kind == G_TYPE_INT64 ||
      kind == G_TYPE_LONG || kind == G_TYPE_CHAR || kind == G_TYPE_FLOAT ||
      kind == G_TYPE_DOUBLE || kind == G_TYPE_ENUM || kind == G_TYPE_BOOLEAN;
  const std::string trimmed = Trim(text);
  if (needs_value && trimmed.empty()) return "an empty text is not a value";
  if (unsigned_number && trimmed[0] == '-') {
    return "a negative number is not allowed, expected an unsigned number";
  }

  GValue value = G_VALUE_INIT;
  g_value_init(&value, spec->value_type);
  std::optional<std::string> reason;
  if (!Deserialize(&value, text, spec)) {
    reason =
        std::string("it cannot be read as ") + g_type_name(spec->value_type);
  } else if (g_param_value_validate(spec, &value)) {
    const std::string range = RangeOf(spec);
    reason = range.empty() ? "it is outside the allowed range" : range;
  }
  g_value_unset(&value);
  return reason;
}

}  // namespace

std::optional<std::string> SetProperty(GObject* object,
                                       const std::string& property,
                                       const std::string& text,
                                       const std::string& label) {
  if (auto reason = why(object, property, text)) {
    return label + ": '" + text + "' is not valid, " + *reason;
  }
  gst_util_set_object_arg(object, property.c_str(), text.c_str());
  return std::nullopt;
}

namespace {

// "zerolatency+fastdecode", the words gst-inspect-1.0 shows; nothing when a bit
// has none.
std::optional<std::string> Nicks(const GValue* v) {
  auto* flags = static_cast<GFlagsClass*>(g_type_class_ref(G_VALUE_TYPE(v)));
  guint left = g_value_get_flags(v);
  std::string out;
  while (const GFlagsValue* one = g_flags_get_first_value(flags, left)) {
    out += (out.empty() ? "" : "+") + std::string(one->value_nick);
    left &= ~one->value;
    if (left == 0) break;  // else the name of no flag at all comes next
  }
  g_type_class_unref(flags);
  return out.empty() || left != 0 ? std::nullopt : std::optional(out);
}

// A value as text a reader of that type takes back, "" when there is none (an
// object, a null); strings and caps without GStreamer's quoting.
std::string ValueText(const GValue* v) {
  if (G_VALUE_HOLDS_STRING(v)) {
    const char* text = g_value_get_string(v);
    return text ? text : "";
  }
  if (G_VALUE_HOLDS_OBJECT(v) ||
      (G_VALUE_HOLDS_BOXED(v) && !g_value_get_boxed(v))) {
    return "";
  }
  if (GST_VALUE_HOLDS_CAPS(v)) {
    return Take(gst_caps_to_string(gst_value_get_caps(v)));
  }
  if (G_VALUE_HOLDS_FLAGS(v)) {
    if (auto nicks = Nicks(v)) return *nicks;
  }
  return Take(gst_value_serialize(v));
}

std::string TypeName(const GValue* v) { return g_type_name(G_VALUE_TYPE(v)); }

// One caps field: a fixed value, a list or a range.
model::CapsField FieldOf(const char* name, const GValue* v) {
  model::CapsField f;
  f.name = name;
  auto range = [&](const char* type, std::vector<std::string> values) {
    f.kind = "range";
    f.type = type;
    f.values = std::move(values);
  };
  if (GST_VALUE_HOLDS_LIST(v)) {
    f.kind = "list";
    for (guint i = 0; i < gst_value_list_get_size(v); ++i) {
      const GValue* item = gst_value_list_get_value(v, i);
      if (i == 0) f.type = TypeName(item);
      f.values.push_back(ValueText(item));
    }
  } else if (GST_VALUE_HOLDS_INT_RANGE(v)) {
    range("gint", {std::to_string(gst_value_get_int_range_min(v)),
                   std::to_string(gst_value_get_int_range_max(v))});
    if (gst_value_get_int_range_step(v) != 1) {
      f.values.push_back(std::to_string(gst_value_get_int_range_step(v)));
    }
  } else if (GST_VALUE_HOLDS_INT64_RANGE(v)) {
    range("gint64", {std::to_string(gst_value_get_int64_range_min(v)),
                     std::to_string(gst_value_get_int64_range_max(v))});
    if (gst_value_get_int64_range_step(v) != 1) {
      f.values.push_back(std::to_string(gst_value_get_int64_range_step(v)));
    }
  } else if (GST_VALUE_HOLDS_DOUBLE_RANGE(v)) {
    range("gdouble", {Shortest(gst_value_get_double_range_min(v), false),
                      Shortest(gst_value_get_double_range_max(v), false)});
  } else if (GST_VALUE_HOLDS_FRACTION_RANGE(v)) {
    range("GstFraction", {ValueText(gst_value_get_fraction_range_min(v)),
                          ValueText(gst_value_get_fraction_range_max(v))});
  } else {
    f.kind = "fixed";
    f.type = TypeName(v);
    f.values = {ValueText(v)};
  }
  return f;
}

}  // namespace

model::PadPresence PresenceOf(GstPadPresence p) {
  return p == GST_PAD_ALWAYS    ? model::PadPresence::kAlways
         : p == GST_PAD_REQUEST ? model::PadPresence::kRequest
                                : model::PadPresence::kSometimes;
}

namespace {

// A template of pads that come later, which gives such a name; or nullptr.
const GstPadTemplate* LateTemplate(GstElement* element, GstPad* pad) {
  const GList* all =
      gst_element_class_get_pad_template_list(GST_ELEMENT_GET_CLASS(element));
  for (; all; all = all->next) {
    const auto* tmpl = static_cast<const GstPadTemplate*>(all->data);
    if (GST_PAD_TEMPLATE_PRESENCE(tmpl) == GST_PAD_SOMETIMES &&
        GST_PAD_TEMPLATE_DIRECTION(tmpl) == GST_PAD_DIRECTION(pad) &&
        model::FitsTemplate(GST_PAD_NAME(pad),
                            GST_PAD_TEMPLATE_NAME_TEMPLATE(tmpl))) {
      return tmpl;
    }
  }
  return nullptr;
}

}  // namespace

PadOrigin pad_origin(GstPad* pad) {
  PadOrigin origin{GST_PAD_NAME(pad), model::PadPresence::kSometimes};
  if (GstPadTemplate* tmpl = gst_pad_get_pad_template(pad)) {
    origin = {GST_PAD_TEMPLATE_NAME_TEMPLATE(tmpl),
              PresenceOf(GST_PAD_TEMPLATE_PRESENCE(tmpl))};
    gst_object_unref(tmpl);
  } else if (GstElement* element = gst_pad_get_parent_element(pad)) {
    if (GstPadTemplate* named = gst_element_class_get_pad_template(
            GST_ELEMENT_GET_CLASS(element), GST_PAD_NAME(pad))) {
      origin.presence = PresenceOf(GST_PAD_TEMPLATE_PRESENCE(named));
    } else if (const GstPadTemplate* late = LateTemplate(element, pad)) {
      origin.template_name = GST_PAD_TEMPLATE_NAME_TEMPLATE(late);
    }
    gst_object_unref(element);
  }
  return origin;
}

namespace {

// The property's value now, "" when it has no text.
std::string TextNow(GObject* object, GParamSpec* spec) {
  GValue value = G_VALUE_INIT;
  g_value_init(&value, spec->value_type);
  g_object_get_property(object, spec->name, &value);
  const std::string text = ValueText(&value);
  g_value_unset(&value);
  return text;
}

}  // namespace

std::optional<std::string> PropertyText(GObject* object,
                                        const std::string& property) {
  GParamSpec* spec = g_object_class_find_property(G_OBJECT_GET_CLASS(object),
                                                  property.c_str());
  if (!spec || !(spec->flags & G_PARAM_READABLE)) return std::nullopt;
  return TextNow(object, spec);
}

std::map<std::string, std::string> WrittenProperties(
    GObject* object, const std::map<std::string, std::string>& written,
    std::vector<std::string>& warnings) {
  std::map<std::string, std::string> out;
  for (const auto& [name, text] : written) {
    GParamSpec* spec =
        g_object_class_find_property(G_OBJECT_GET_CLASS(object), name.c_str());
    if (!spec || spec->owner_type == GST_TYPE_OBJECT) continue;
    if (G_TYPE_IS_OBJECT(spec->value_type)) {
      warnings.push_back(name + "=" + text +
                         " is left out: it makes an element inside another");
      continue;
    }
    std::string now;
    if (spec->flags & G_PARAM_READABLE) now = TextNow(object, spec);
    const bool no_text = now.empty() && spec->value_type != G_TYPE_STRING;
    out[name] = no_text ? text : now;
  }
  return out;
}

std::map<std::string, std::string> ChangedProperties(GstPad* pad,
                                                     GstPad* fresh) {
  std::map<std::string, std::string> out;
  guint count = 0;
  GParamSpec** specs =
      g_object_class_list_properties(G_OBJECT_GET_CLASS(pad), &count);
  for (guint i = 0; i < count; ++i) {
    GParamSpec* spec = specs[i];
    if ((spec->flags & G_PARAM_READWRITE) != G_PARAM_READWRITE ||
        (spec->flags & G_PARAM_CONSTRUCT_ONLY) ||
        spec->owner_type == GST_TYPE_OBJECT ||
        G_TYPE_IS_OBJECT(spec->value_type)) {  // its template
      continue;
    }
    const std::string now = TextNow(G_OBJECT(pad), spec);
    if (now != TextNow(G_OBJECT(fresh), spec)) out[spec->name] = now;
  }
  g_free(specs);
  return out;
}

std::vector<model::CapsStructure> Structures(const GstCaps* caps) {
  std::vector<model::CapsStructure> out;
  if (!caps || gst_caps_is_any(caps) || gst_caps_is_empty(caps)) return out;
  for (guint i = 0; i < gst_caps_get_size(caps); ++i) {
    const GstStructure* s = gst_caps_get_structure(caps, i);
    model::CapsStructure info;
    info.media = gst_structure_get_name(s);
    GstCapsFeatures* features = gst_caps_get_features(caps, i);
    if (features && gst_caps_features_is_any(features)) {
      info.features.push_back("ANY");
    } else if (features &&
               !gst_caps_features_is_equal(
                   features, GST_CAPS_FEATURES_MEMORY_SYSTEM_MEMORY)) {
      for (guint k = 0; k < gst_caps_features_get_size(features); ++k) {
        info.features.push_back(gst_caps_features_get_nth(features, k));
      }
    }
    for (gint k = 0; k < gst_structure_n_fields(s); ++k) {
      const char* name = gst_structure_nth_field_name(s, k);
      info.fields.push_back(FieldOf(name, gst_structure_get_value(s, name)));
    }
    out.push_back(std::move(info));
  }
  return out;
}

model::PropertyInfo Describe(GParamSpec* spec) {
  model::PropertyInfo p;
  auto text = [](const char* t) { return std::string(t ? t : ""); };
  auto s = [](std::int64_t v) { return std::to_string(v); };
  auto u = [](std::uint64_t v) { return std::to_string(v); };
  p.name = g_param_spec_get_name(spec);
  p.nick = text(g_param_spec_get_nick(spec));
  p.blurb = text(g_param_spec_get_blurb(spec));
  p.type_name = g_type_name(spec->value_type);
  p.readable = spec->flags & G_PARAM_READABLE;
  p.writable = spec->flags & G_PARAM_WRITABLE;
  p.construct = spec->flags & G_PARAM_CONSTRUCT;
  p.construct_only = spec->flags & G_PARAM_CONSTRUCT_ONLY;
  p.deprecated = spec->flags & G_PARAM_DEPRECATED;
  p.mutable_ready = spec->flags & GST_PARAM_MUTABLE_READY;
  p.mutable_paused = spec->flags & GST_PARAM_MUTABLE_PAUSED;
  p.mutable_playing = spec->flags & GST_PARAM_MUTABLE_PLAYING;
  auto number = [&](const char* kind, std::string min, std::string max,
                    std::string def) {
    p.kind = kind;
    p.min = std::move(min);
    p.max = std::move(max);
    p.default_value = std::move(def);
  };
#define GPS_NUMBER(TEST, CAST, KIND, CONV)                               \
  else if (TEST(spec))                                                   \
      number(KIND, CONV(CAST(spec)->minimum), CONV(CAST(spec)->maximum), \
             CONV(CAST(spec)->default_value));
  if (G_IS_PARAM_SPEC_BOOLEAN(spec)) {
    p.kind = "boolean";
    p.default_value =
        G_PARAM_SPEC_BOOLEAN(spec)->default_value ? "true" : "false";
  }
  GPS_NUMBER(G_IS_PARAM_SPEC_INT, G_PARAM_SPEC_INT, "int", s)
  GPS_NUMBER(G_IS_PARAM_SPEC_UINT, G_PARAM_SPEC_UINT, "uint", u)
  GPS_NUMBER(G_IS_PARAM_SPEC_INT64, G_PARAM_SPEC_INT64, "int64", s)
  GPS_NUMBER(G_IS_PARAM_SPEC_UINT64, G_PARAM_SPEC_UINT64, "uint64", u)
  GPS_NUMBER(G_IS_PARAM_SPEC_LONG, G_PARAM_SPEC_LONG, "int64", s)
  GPS_NUMBER(G_IS_PARAM_SPEC_ULONG, G_PARAM_SPEC_ULONG, "uint64", u)
  GPS_NUMBER(G_IS_PARAM_SPEC_CHAR, G_PARAM_SPEC_CHAR, "int", s)
  GPS_NUMBER(G_IS_PARAM_SPEC_UCHAR, G_PARAM_SPEC_UCHAR, "uint", u)
  else if (G_IS_PARAM_SPEC_FLOAT(spec)) {
    GParamSpecFloat* f = G_PARAM_SPEC_FLOAT(spec);
    number("float", Shortest(f->minimum, true), Shortest(f->maximum, true),
           Shortest(f->default_value, true));
  }
  else if (G_IS_PARAM_SPEC_DOUBLE(spec)) {
    GParamSpecDouble* d = G_PARAM_SPEC_DOUBLE(spec);
    number("double", Shortest(d->minimum, false), Shortest(d->maximum, false),
           Shortest(d->default_value, false));
  }
  else if (G_IS_PARAM_SPEC_STRING(spec)) {
    p.kind = "string";
    p.default_value = text(G_PARAM_SPEC_STRING(spec)->default_value);
  }
  else if (G_IS_PARAM_SPEC_ENUM(spec)) {
    GParamSpecEnum* e = G_PARAM_SPEC_ENUM(spec);
    p.kind = "enum";
    for (guint i = 0; i < e->enum_class->n_values; ++i) {
      const GEnumValue& v = e->enum_class->values[i];
      p.enum_values.push_back({v.value_nick, v.value_name, s(v.value)});
      if (v.value == e->default_value) p.default_value = v.value_nick;
    }
  }
  else if (G_IS_PARAM_SPEC_FLAGS(spec)) {
    GParamSpecFlags* f = G_PARAM_SPEC_FLAGS(spec);
    p.kind = "flags";
    for (guint i = 0; i < f->flags_class->n_values; ++i) {
      const GFlagsValue& v = f->flags_class->values[i];
      p.enum_values.push_back({v.value_nick, v.value_name, u(v.value)});
      if (v.value != 0 && (f->default_value & v.value) == v.value) {
        p.default_value +=
            (p.default_value.empty() ? "" : "+") + std::string(v.value_nick);
      }
    }
    if (p.default_value.empty()) p.default_value = "0";
  }
  else if (GST_IS_PARAM_SPEC_FRACTION(spec)) {
    GstParamSpecFraction* f = GST_PARAM_SPEC_FRACTION(spec);
    number("fraction", s(f->min_num) + "/" + s(f->min_den),
           s(f->max_num) + "/" + s(f->max_den),
           s(f->def_num) + "/" + s(f->def_den));
  }
  else if (spec->value_type == GST_TYPE_CAPS) {
    p.kind = "caps";
  }
  else if (G_IS_PARAM_SPEC_OBJECT(spec)) {
    p.kind = "object";
  }
  else if (G_IS_PARAM_SPEC_BOXED(spec)) {
    p.kind = "boxed";
  }
  else if (G_IS_PARAM_SPEC_POINTER(spec)) {
    p.kind = "pointer";
  }
  else {
    p.kind = "other";
  }
#undef GPS_NUMBER
  return p;
}

std::variant<model::ParsedCaps, std::string> ParseCaps(
    const std::string& text) {
  GstCaps* caps = text.empty() ? nullptr : gst_caps_from_string(text.c_str());
  if (!caps) return "the caps text cannot be read: '" + text + "'";
  model::ParsedCaps out{Take(gst_caps_to_string(caps)), Structures(caps)};
  gst_caps_unref(caps);
  return out;
}

std::optional<std::string> SetCapsField(std::string& text,
                                        const std::string& field,
                                        const std::string& value) {
  GstCaps* caps = text.empty() ? nullptr : gst_caps_from_string(text.c_str());
  if (!caps || gst_caps_get_size(caps) == 0) {
    if (caps) gst_caps_unref(caps);
    return "the caps '" + text + "' have no structure to hold field " + field;
  }
  caps = gst_caps_make_writable(caps);
  GstStructure* s = gst_caps_get_structure(caps, 0);
  std::optional<std::string> why;
  if (value.empty()) {
    gst_structure_remove_field(s, field.c_str());
  } else {
    const GValue* old = gst_structure_get_value(s, field.c_str());
    const GType type =
        old && !GST_VALUE_HOLDS_LIST(old) && !GST_VALUE_HOLDS_INT_RANGE(old)
            ? G_VALUE_TYPE(old)
            : G_TYPE_STRING;
    GValue v = G_VALUE_INIT;
    g_value_init(&v, type);
    if (type == G_TYPE_STRING) {
      g_value_set_string(&v, value.c_str());
    } else if (!gst_value_deserialize(&v, value.c_str())) {
      why = "caps field " + field + ": '" + value + "' is not a " +
            g_type_name(type);
    }
    if (!why) {
      gst_structure_take_value(s, field.c_str(), &v);
    } else {
      g_value_unset(&v);
    }
  }
  if (!why) text = Take(gst_caps_to_string(caps));
  gst_caps_unref(caps);
  return why;
}

GParamSpec* CloneSpec(const std::string& name, const std::string& blurb_prefix,
                      GParamSpec* t) {
  const std::string blurb =
      blurb_prefix +
      (t && g_param_spec_get_blurb(t) ? g_param_spec_get_blurb(t) : "");
  const char *n = name.c_str(), *b = blurb.c_str();
  const char* nick = t ? g_param_spec_get_nick(t) : n;
  auto flags = static_cast<GParamFlags>(
      G_PARAM_READWRITE | G_PARAM_STATIC_NAME | G_PARAM_STATIC_NICK);
  if (!t || !(t->flags & G_PARAM_WRITABLE)) {
    return g_param_spec_string(n, n, b, nullptr, flags);
  }
  flags = static_cast<GParamFlags>(
      flags | (t->flags & (GST_PARAM_MUTABLE_READY | GST_PARAM_MUTABLE_PAUSED |
                           GST_PARAM_MUTABLE_PLAYING)));
  switch (G_TYPE_FUNDAMENTAL(t->value_type)) {
    case G_TYPE_BOOLEAN:
      return g_param_spec_boolean(
          n, nick, b, G_PARAM_SPEC_BOOLEAN(t)->default_value, flags);
    case G_TYPE_INT: {
      auto* s = G_PARAM_SPEC_INT(t);
      return g_param_spec_int(n, nick, b, s->minimum, s->maximum,
                              s->default_value, flags);
    }
    case G_TYPE_UINT: {
      auto* s = G_PARAM_SPEC_UINT(t);
      return g_param_spec_uint(n, nick, b, s->minimum, s->maximum,
                               s->default_value, flags);
    }
    case G_TYPE_INT64: {
      auto* s = G_PARAM_SPEC_INT64(t);
      return g_param_spec_int64(n, nick, b, s->minimum, s->maximum,
                                s->default_value, flags);
    }
    case G_TYPE_UINT64: {
      auto* s = G_PARAM_SPEC_UINT64(t);
      return g_param_spec_uint64(n, nick, b, s->minimum, s->maximum,
                                 s->default_value, flags);
    }
    case G_TYPE_FLOAT: {
      auto* s = G_PARAM_SPEC_FLOAT(t);
      return g_param_spec_float(n, nick, b, s->minimum, s->maximum,
                                s->default_value, flags);
    }
    case G_TYPE_DOUBLE: {
      auto* s = G_PARAM_SPEC_DOUBLE(t);
      return g_param_spec_double(n, nick, b, s->minimum, s->maximum,
                                 s->default_value, flags);
    }
    case G_TYPE_STRING:
      return g_param_spec_string(n, nick, b,
                                 G_PARAM_SPEC_STRING(t)->default_value, flags);
    case G_TYPE_ENUM:
      return g_param_spec_enum(n, nick, b, t->value_type,
                               G_PARAM_SPEC_ENUM(t)->default_value, flags);
    case G_TYPE_FLAGS:
      return g_param_spec_flags(n, nick, b, t->value_type,
                                G_PARAM_SPEC_FLAGS(t)->default_value, flags);
    default:
      return g_param_spec_string(
          n, nick, b, nullptr, flags);  // caps, fractions, objects ...: as text
  }
}

}  // namespace gps::gst
