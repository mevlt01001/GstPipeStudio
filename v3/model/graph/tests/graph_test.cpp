// graph_test.cpp – the names new elements get.
#include "model/graph/graph.h"
#include "testing/check.h"

using namespace gps::model;

int main() {
    ElementNames fresh;
    CHECK_EQ(fresh.fresh("videotestsrc"), std::string("videotestsrc_0"));
    CHECK_EQ(fresh.fresh("nv.odd-name"), std::string("nv_odd_name_1"));
    CHECK_EQ(fresh.next(), 2);

    Graph doc;
    doc.setHeader({"p", false, 4, 0});
    doc.add(Graph::Element{"tee_5", "tee", "", {}, {}, {}});
    ElementNames more(doc);  // from the document's number on, never one of its names
    CHECK_EQ(more.fresh("tee"), std::string("tee_4"));
    CHECK_EQ(more.fresh("tee"), std::string("tee_6"));

    CHECK_EQ(suffixOf("avidemux_12"), 12);
    for (const char* none : {"avidemux", "a_", "a_1x", "a_123456789"}) CHECK_EQ(suffixOf(none), -1);
    return gps::testing::finish("graph_test");
}
