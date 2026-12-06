// value_test.cpp – v2's 16 refused and 8 accepted values (gstreamer/tests/property_test.cpp), on bare elements.
#include "gst/value/value.h"
#include "testing/check.h"

using gps::testing::contains;

namespace {

std::optional<std::string> write(const char* factory, const std::string& property, const std::string& text) {
    GstElement* e = gst_element_factory_make(factory, "e");
    auto r = gps::gst::setProperty(G_OBJECT(e), property, text, "e." + property);
    gst_object_unref(e);
    return r;
}

void refused(const char* factory, const std::string& property, const std::string& text, const std::string& part) {
    const auto r = write(factory, property, text);
    const std::string prefix = "e." + property + ": '" + text + "' is not valid, ";
    CHECK(r && r->rfind(prefix, 0) == 0 && contains(*r, part));
    if (!r || !contains(*r, part)) std::printf("   %s.%s=%s -> %s\n", factory, property.c_str(), text.c_str(), r ? r->c_str() : "(written)");
}

void accepted(const char* factory, const std::string& property, const std::string& text) {
    const auto r = write(factory, property, text);
    CHECK(!r);
    if (r) std::printf("   %s\n", r->c_str());
}

}  // namespace

int main(int argc, char** argv) {
    gst_init(&argc, &argv);
    refused("audiotestsrc", "volume", "5", "allowed range is 0 to 1");
    refused("audiotestsrc", "volume", "-1", "0 to 1");
    refused("queue", "max-size-buffers", "-5", "negative number");
    refused("queue", "max-size-time", "-1", "negative number");
    refused("videotestsrc", "num-buffers", "", "empty text");
    refused("videotestsrc", "num-buffers", "   ", "empty text");
    refused("audiotestsrc", "volume", "", "empty text");
    refused("videotestsrc", "is-live", "", "empty text");
    refused("videotestsrc", "pattern", "", "empty text");
    refused("videotestsrc", "pattern", "nonsense", "cannot be read as");
    refused("videotestsrc", "num-buffers", "abc", "cannot be read as");
    refused("videotestsrc", "num-buffers", "99999999999", "");
    refused("videotestsrc", "is-live", "maybe", "cannot be read as");
    refused("videotestsrc", "no-such-property", "1", "no such property");
    refused("videotestsrc", "name", "other", "GstObject");
    refused("queue", "current-level-buffers", "3", "read-only");

    accepted("audiotestsrc", "volume", "0.5");
    accepted("audiotestsrc", "volume", "1");
    accepted("queue", "max-size-buffers", "0");
    accepted("videotestsrc", "pattern", "ball");
    accepted("videotestsrc", "pattern", "18");
    accepted("videotestsrc", "pattern", "Moving ball");
    accepted("videotestsrc", "is-live", "false");
    accepted("videotestsrc", "num-buffers", "-1");
    accepted("filesrc", "location", "");  // a string may be empty; filesrc fails at run time, not here

    // A refused value leaves the object as it was.
    GstElement* e = gst_element_factory_make("videotestsrc", "e");
    CHECK(gps::gst::setProperty(G_OBJECT(e), "num-buffers", "abc", "e.num-buffers"));
    gint n = 0;
    g_object_get(e, "num-buffers", &n, nullptr);
    CHECK_EQ(n, -1);
    CHECK(!gps::gst::setProperty(G_OBJECT(e), "num-buffers", "7", "e.num-buffers"));
    g_object_get(e, "num-buffers", &n, nullptr);
    CHECK_EQ(n, 7);
    gst_object_unref(e);
    return gps::testing::finish("value_test");
}
