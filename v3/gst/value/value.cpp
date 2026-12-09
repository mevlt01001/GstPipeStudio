// value.cpp – see value.h.
#include "gst/value/value.h"

#include <cstdio>
#include <cstdlib>

#include "gst/base/gst.h"

namespace gps::gst {
namespace {

std::string trim(const std::string& text) {
    const size_t a = text.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    return text.substr(a, text.find_last_not_of(" \t\r\n") - a + 1);
}

// The shortest text that reads back as the same float or double.
std::string shortest(double value, bool isFloat) {
    char buf[40];
    for (int digits = 1; digits <= 17; ++digits) {
        std::snprintf(buf, sizeof buf, "%.*g", digits, value);
        const double back = std::strtod(buf, nullptr);
        if (isFloat ? static_cast<float>(back) == static_cast<float>(value) : back == value) break;
    }
    return buf;
}

// "allowed range is 0 to 1" for numbers, "" for other kinds.
std::string rangeOf(GParamSpec* spec) {
    std::string lo, hi;
#define GPS_RANGE(TEST, CAST, CONV) \
    if (TEST(spec)) { lo = CONV(CAST(spec)->minimum); hi = CONV(CAST(spec)->maximum); }
    auto s = [](long long v) { return std::to_string(v); };
    auto u = [](unsigned long long v) { return std::to_string(v); };
    auto f = [](double v) { return shortest(v, true); };
    auto d = [](double v) { return shortest(v, false); };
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

std::optional<std::string> why(GObject* object, const std::string& property, const std::string& text) {
    GParamSpec* spec = g_object_class_find_property(G_OBJECT_GET_CLASS(object), property.c_str());
    if (!spec) return "there is no such property";
    if (!(spec->flags & G_PARAM_WRITABLE)) return "the property is read-only";
    if (spec->flags & G_PARAM_CONSTRUCT_ONLY) return "it can only be set when the element is created";
    if (spec->owner_type == GST_TYPE_OBJECT) return "it is a GstObject property that a plan cannot change";

    const GType kind = G_TYPE_FUNDAMENTAL(spec->value_type);
    const bool unsignedNumber = kind == G_TYPE_UINT || kind == G_TYPE_UINT64 || kind == G_TYPE_ULONG || kind == G_TYPE_UCHAR;
    const bool needsValue = unsignedNumber || kind == G_TYPE_INT || kind == G_TYPE_INT64 || kind == G_TYPE_LONG || kind == G_TYPE_CHAR ||
                            kind == G_TYPE_FLOAT || kind == G_TYPE_DOUBLE || kind == G_TYPE_ENUM || kind == G_TYPE_BOOLEAN;
    const std::string trimmed = trim(text);
    if (needsValue && trimmed.empty()) return "an empty text is not a value";
    if (unsignedNumber && trimmed[0] == '-') return "a negative number is not allowed, expected an unsigned number";

    GValue value = G_VALUE_INIT;
    g_value_init(&value, spec->value_type);
    std::optional<std::string> reason;
    if (!deserialize(&value, text, spec)) {
        reason = std::string("it cannot be read as ") + g_type_name(spec->value_type);
    } else if (g_param_value_validate(spec, &value)) {
        const std::string range = rangeOf(spec);
        reason = range.empty() ? "it is outside the allowed range" : range;
    }
    g_value_unset(&value);
    return reason;
}

}  // namespace

std::optional<std::string> setProperty(GObject* object, const std::string& property, const std::string& text,
                                       const std::string& label) {
    if (auto reason = why(object, property, text)) return label + ": '" + text + "' is not valid, " + *reason;
    gst_util_set_object_arg(object, property.c_str(), text.c_str());
    return std::nullopt;
}

namespace {

std::string valueText(const GValue* v) {
    if (G_VALUE_HOLDS_STRING(v)) {
        const char* text = g_value_get_string(v);
        return text ? text : "";
    }
    return take(gst_value_serialize(v));
}

std::string typeName(const GValue* v) { return g_type_name(G_VALUE_TYPE(v)); }

// One caps field: a fixed value, a list or a range (v2 gstreamer/terms/nativeinfo.cpp fieldOf).
model::CapsField fieldOf(const char* name, const GValue* v) {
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
            if (i == 0) f.type = typeName(item);
            f.values.push_back(valueText(item));
        }
    } else if (GST_VALUE_HOLDS_INT_RANGE(v)) {
        range("gint", {std::to_string(gst_value_get_int_range_min(v)), std::to_string(gst_value_get_int_range_max(v))});
        if (gst_value_get_int_range_step(v) != 1) f.values.push_back(std::to_string(gst_value_get_int_range_step(v)));
    } else if (GST_VALUE_HOLDS_INT64_RANGE(v)) {
        range("gint64", {std::to_string(gst_value_get_int64_range_min(v)), std::to_string(gst_value_get_int64_range_max(v))});
        if (gst_value_get_int64_range_step(v) != 1) f.values.push_back(std::to_string(gst_value_get_int64_range_step(v)));
    } else if (GST_VALUE_HOLDS_DOUBLE_RANGE(v)) {
        range("gdouble", {shortest(gst_value_get_double_range_min(v), false), shortest(gst_value_get_double_range_max(v), false)});
    } else if (GST_VALUE_HOLDS_FRACTION_RANGE(v)) {
        range("GstFraction", {valueText(gst_value_get_fraction_range_min(v)), valueText(gst_value_get_fraction_range_max(v))});
    } else {
        f.kind = "fixed";
        f.type = typeName(v);
        f.values = {valueText(v)};
    }
    return f;
}

}  // namespace

std::vector<model::CapsStructure> structures(const GstCaps* caps) {
    std::vector<model::CapsStructure> out;
    if (!caps || gst_caps_is_any(caps) || gst_caps_is_empty(caps)) return out;
    for (guint i = 0; i < gst_caps_get_size(caps); ++i) {
        const GstStructure* s = gst_caps_get_structure(caps, i);
        model::CapsStructure info;
        info.media = gst_structure_get_name(s);
        GstCapsFeatures* features = gst_caps_get_features(caps, i);
        if (features && gst_caps_features_is_any(features)) {
            info.features.push_back("ANY");
        } else if (features && !gst_caps_features_is_equal(features, GST_CAPS_FEATURES_MEMORY_SYSTEM_MEMORY)) {
            for (guint k = 0; k < gst_caps_features_get_size(features); ++k) info.features.push_back(gst_caps_features_get_nth(features, k));
        }
        for (gint k = 0; k < gst_structure_n_fields(s); ++k) {
            const char* name = gst_structure_nth_field_name(s, k);
            info.fields.push_back(fieldOf(name, gst_structure_get_value(s, name)));
        }
        out.push_back(std::move(info));
    }
    return out;
}

}  // namespace gps::gst
