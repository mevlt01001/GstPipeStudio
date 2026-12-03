// nativeinfo.cpp – see nativeinfo.h.
#include "nativeinfo.h"
#include "gstcompat.h"

#include <cstdio>
#include <cstdlib>

namespace gps {
namespace {

// Shortest text that reads back as the same number ("0.1", not "0.10000000149011612").
std::string shortest(double value, bool isFloat) {
    char buf[40];
    for (int digits = 1; digits <= 17; ++digits) {
        std::snprintf(buf, sizeof buf, "%.*g", digits, value);
        double back = std::strtod(buf, nullptr);
        if (isFloat ? static_cast<float>(back) == static_cast<float>(value) : back == value) break;
    }
    return buf;
}

std::string signedText(long long v) { return std::to_string(v); }
std::string unsignedText(unsigned long long v) { return std::to_string(v); }

std::string valueText(const GValue* v) {
    if (G_VALUE_HOLDS_STRING(v)) return orEmpty(g_value_get_string(v));
    return take(gst_value_serialize(v));
}

std::string typeName(const GValue* v) { return g_type_name(G_VALUE_TYPE(v)); }

CapsFieldInfo fieldOf(const char* name, const GValue* v) {
    CapsFieldInfo f;
    f.name = name;
    if (GST_VALUE_HOLDS_LIST(v)) {
        f.kind = "list";
        guint n = gst_value_list_get_size(v);
        for (guint i = 0; i < n; ++i) {
            const GValue* item = gst_value_list_get_value(v, i);
            if (i == 0) f.type = typeName(item);
            f.values.push_back(valueText(item));
        }
    } else if (GST_VALUE_HOLDS_INT_RANGE(v)) {
        f.kind = "range";
        f.type = "gint";
        f.values = {signedText(gst_value_get_int_range_min(v)), signedText(gst_value_get_int_range_max(v))};
        if (gst_value_get_int_range_step(v) != 1) f.values.push_back(signedText(gst_value_get_int_range_step(v)));
    } else if (GST_VALUE_HOLDS_INT64_RANGE(v)) {
        f.kind = "range";
        f.type = "gint64";
        f.values = {signedText(gst_value_get_int64_range_min(v)), signedText(gst_value_get_int64_range_max(v))};
        if (gst_value_get_int64_range_step(v) != 1) f.values.push_back(signedText(gst_value_get_int64_range_step(v)));
    } else if (GST_VALUE_HOLDS_DOUBLE_RANGE(v)) {
        f.kind = "range";
        f.type = "gdouble";
        f.values = {shortest(gst_value_get_double_range_min(v), false), shortest(gst_value_get_double_range_max(v), false)};
    } else if (GST_VALUE_HOLDS_FRACTION_RANGE(v)) {
        f.kind = "range";
        f.type = "GstFraction";
        f.values = {valueText(gst_value_get_fraction_range_min(v)), valueText(gst_value_get_fraction_range_max(v))};
    } else {
        f.kind = "fixed";
        f.type = typeName(v);
        f.values = {valueText(v)};
    }
    return f;
}

}  // namespace

PropertyInfo describeProperty(GParamSpec* spec) {
    PropertyInfo p;
    p.name = g_param_spec_get_name(spec);
    p.nick = orEmpty(g_param_spec_get_nick(spec));
    p.blurb = orEmpty(g_param_spec_get_blurb(spec));
    p.typeName = g_type_name(spec->value_type);
    p.readable = spec->flags & G_PARAM_READABLE;
    p.writable = spec->flags & G_PARAM_WRITABLE;
    p.construct = spec->flags & G_PARAM_CONSTRUCT;
    p.constructOnly = spec->flags & G_PARAM_CONSTRUCT_ONLY;
    p.deprecated = spec->flags & G_PARAM_DEPRECATED;
    p.mutableReady = spec->flags & GST_PARAM_MUTABLE_READY;
    p.mutablePaused = spec->flags & GST_PARAM_MUTABLE_PAUSED;
    p.mutablePlaying = spec->flags & GST_PARAM_MUTABLE_PLAYING;

    if (G_IS_PARAM_SPEC_BOOLEAN(spec)) {
        p.kind = "boolean";
        p.defaultValue = G_PARAM_SPEC_BOOLEAN(spec)->default_value ? "true" : "false";
    } else if (G_IS_PARAM_SPEC_INT(spec)) {
        GParamSpecInt* s = G_PARAM_SPEC_INT(spec);
        p.kind = "int";
        p.min = signedText(s->minimum), p.max = signedText(s->maximum), p.defaultValue = signedText(s->default_value);
    } else if (G_IS_PARAM_SPEC_UINT(spec)) {
        GParamSpecUInt* s = G_PARAM_SPEC_UINT(spec);
        p.kind = "uint";
        p.min = unsignedText(s->minimum), p.max = unsignedText(s->maximum), p.defaultValue = unsignedText(s->default_value);
    } else if (G_IS_PARAM_SPEC_INT64(spec)) {
        GParamSpecInt64* s = G_PARAM_SPEC_INT64(spec);
        p.kind = "int64";
        p.min = signedText(s->minimum), p.max = signedText(s->maximum), p.defaultValue = signedText(s->default_value);
    } else if (G_IS_PARAM_SPEC_UINT64(spec)) {
        GParamSpecUInt64* s = G_PARAM_SPEC_UINT64(spec);
        p.kind = "uint64";
        p.min = unsignedText(s->minimum), p.max = unsignedText(s->maximum), p.defaultValue = unsignedText(s->default_value);
    } else if (G_IS_PARAM_SPEC_LONG(spec)) {
        GParamSpecLong* s = G_PARAM_SPEC_LONG(spec);
        p.kind = "int64";
        p.min = signedText(s->minimum), p.max = signedText(s->maximum), p.defaultValue = signedText(s->default_value);
    } else if (G_IS_PARAM_SPEC_ULONG(spec)) {
        GParamSpecULong* s = G_PARAM_SPEC_ULONG(spec);
        p.kind = "uint64";
        p.min = unsignedText(s->minimum), p.max = unsignedText(s->maximum), p.defaultValue = unsignedText(s->default_value);
    } else if (G_IS_PARAM_SPEC_CHAR(spec)) {
        GParamSpecChar* s = G_PARAM_SPEC_CHAR(spec);
        p.kind = "int";
        p.min = signedText(s->minimum), p.max = signedText(s->maximum), p.defaultValue = signedText(s->default_value);
    } else if (G_IS_PARAM_SPEC_UCHAR(spec)) {
        GParamSpecUChar* s = G_PARAM_SPEC_UCHAR(spec);
        p.kind = "uint";
        p.min = unsignedText(s->minimum), p.max = unsignedText(s->maximum), p.defaultValue = unsignedText(s->default_value);
    } else if (G_IS_PARAM_SPEC_FLOAT(spec)) {
        GParamSpecFloat* s = G_PARAM_SPEC_FLOAT(spec);
        p.kind = "float";
        p.min = shortest(s->minimum, true), p.max = shortest(s->maximum, true), p.defaultValue = shortest(s->default_value, true);
    } else if (G_IS_PARAM_SPEC_DOUBLE(spec)) {
        GParamSpecDouble* s = G_PARAM_SPEC_DOUBLE(spec);
        p.kind = "double";
        p.min = shortest(s->minimum, false), p.max = shortest(s->maximum, false), p.defaultValue = shortest(s->default_value, false);
    } else if (G_IS_PARAM_SPEC_STRING(spec)) {
        p.kind = "string";
        p.defaultValue = orEmpty(G_PARAM_SPEC_STRING(spec)->default_value);
    } else if (G_IS_PARAM_SPEC_ENUM(spec)) {
        GParamSpecEnum* s = G_PARAM_SPEC_ENUM(spec);
        p.kind = "enum";
        for (guint i = 0; i < s->enum_class->n_values; ++i) {
            const GEnumValue& v = s->enum_class->values[i];
            p.enumValues.push_back({v.value_nick, v.value_name, signedText(v.value)});
            if (v.value == s->default_value) p.defaultValue = v.value_nick;
        }
    } else if (G_IS_PARAM_SPEC_FLAGS(spec)) {
        GParamSpecFlags* s = G_PARAM_SPEC_FLAGS(spec);
        p.kind = "flags";
        for (guint i = 0; i < s->flags_class->n_values; ++i) {
            const GFlagsValue& v = s->flags_class->values[i];
            p.enumValues.push_back({v.value_nick, v.value_name, unsignedText(v.value)});
            if (v.value != 0 && (s->default_value & v.value) == v.value) {
                p.defaultValue += (p.defaultValue.empty() ? "" : "+") + std::string(v.value_nick);
            }
        }
        if (p.defaultValue.empty()) p.defaultValue = "0";
    } else if (GST_IS_PARAM_SPEC_FRACTION(spec)) {
        GstParamSpecFraction* s = GST_PARAM_SPEC_FRACTION(spec);
        p.kind = "fraction";
        p.min = std::to_string(s->min_num) + "/" + std::to_string(s->min_den);
        p.max = std::to_string(s->max_num) + "/" + std::to_string(s->max_den);
        p.defaultValue = std::to_string(s->def_num) + "/" + std::to_string(s->def_den);
    } else if (spec->value_type == GST_TYPE_CAPS) {
        p.kind = "caps";
    } else if (G_IS_PARAM_SPEC_OBJECT(spec)) {
        p.kind = "object";
    } else if (G_IS_PARAM_SPEC_BOXED(spec)) {
        p.kind = "boxed";
    } else if (G_IS_PARAM_SPEC_POINTER(spec)) {
        p.kind = "pointer";
    } else {
        p.kind = "other";
    }
    return p;
}

std::vector<StructureInfo> structuresOf(const GstCaps* caps) {
    std::vector<StructureInfo> out;
    if (!caps || gst_caps_is_any(caps) || gst_caps_is_empty(caps)) return out;
    for (guint i = 0; i < gst_caps_get_size(caps); ++i) {
        const GstStructure* s = gst_caps_get_structure(caps, i);
        StructureInfo info;
        info.media = gst_structure_get_name(s);
        GstCapsFeatures* features = gst_caps_get_features(caps, i);
        if (features && gst_caps_features_is_any(features)) {
            info.features.push_back("ANY");
        } else if (features && !gst_caps_features_is_equal(features, GST_CAPS_FEATURES_MEMORY_SYSTEM_MEMORY)) {
            for (guint k = 0; k < gst_caps_features_get_size(features); ++k) {
                info.features.push_back(gst_caps_features_get_nth(features, k));
            }
        }
        for (gint k = 0; k < gst_structure_n_fields(s); ++k) {
            const char* name = gst_structure_nth_field_name(s, k);
            info.fields.push_back(fieldOf(name, gst_structure_get_value(s, name)));
        }
        out.push_back(info);
    }
    return out;
}

}  // namespace gps
