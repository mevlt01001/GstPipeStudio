// action_contract_test.cpp – runs the IAction contract against EditAction, MoveElementsAction, DisconnectAction, and InsertFragmentAction.
#include <QtTest>

#include "actioncontract.h"
#include "actions.h"

namespace {

std::unique_ptr<gps::Pipeline> twoElementPipeline() {
    gps::TraitsFn traits = [](const std::string& f) { return gps::FactoryTraits{f == "videotestsrc"}; };
    auto p = std::make_unique<gps::Pipeline>("pipeline", traits);
    auto& g = p->editor().begin();
    const std::string src = g.addElement("videotestsrc", {}, 10.0, 20.0);
    const std::string sink = g.addElement("fakesink", {}, 200.0, 20.0);
    g.addElement("identity", {}, 100.0, 120.0);
    g.linkExisting(src, "src", sink, "sink");
    p->editor().commit();
    return p;
}

}  // namespace

class ActionContractTest : public QObject {
    Q_OBJECT
private slots:
    void testActions_data() {
        QTest::addColumn<QString>("kind");
        QTest::newRow("EditAction") << QString("edit");
        QTest::newRow("MoveElementsAction") << QString("move");
        QTest::newRow("DisconnectAction") << QString("disconnect");
        QTest::newRow("InsertFragmentAction") << QString("insert");
    }

    void testActions() {
        QFETCH(QString, kind);
        contract::ActionCase c;
        c.name = kind;
        c.makePipeline = &twoElementPipeline;

        if (kind == "edit") {
            c.makeValid = [](const gps::Graph&) {
                return std::make_unique<gps::EditAction>([](gps::Graph& g, std::string*) {
                    return !g.addElement("queue").empty();
                });
            };
        } else if (kind == "move") {
            c.makeValid = [](const gps::Graph& g) {
                return std::make_unique<gps::MoveElementsAction>(
                    std::vector<gps::Placement>{{g.elements.front().name, 77.0, 88.0}});
            };
        } else if (kind == "disconnect") {
            c.makeValid = [](const gps::Graph& g) {
                return std::make_unique<gps::DisconnectAction>(g.links.front().srcElement, g.links.front().srcPad);
            };
            c.makeUnavailable = [](const gps::Graph&) {
                return std::make_unique<gps::DisconnectAction>("missing_elem", "src");
            };
        } else {
            c.makeValid = [](const gps::Graph& g) {
                const std::string mid = g.elements.at(2).name;
                return std::make_unique<gps::InsertFragmentAction>(
                    gps::GraphFragment({mid}),
                    gps::InsertFragmentAction::Port{g.links.front().srcElement, g.links.front().srcPad},
                    std::vector<gps::InsertFragmentAction::Port>{{mid, "sink"}},
                    std::vector<gps::InsertFragmentAction::Port>{{mid, "src"}});
            };
            c.makeUnavailable = [](const gps::Graph& g) {
                const std::string mid = g.elements.at(2).name;
                return std::make_unique<gps::InsertFragmentAction>(
                    gps::GraphFragment({mid}),
                    gps::InsertFragmentAction::Port{g.links.front().srcElement, "missing_pad"},
                    std::vector<gps::InsertFragmentAction::Port>{{mid, "sink"}},
                    std::vector<gps::InsertFragmentAction::Port>{{mid, "src"}});
            };
        }

        contract::runActionContract(c);
    }
};

QTEST_MAIN(ActionContractTest)
#include "action_contract_test.moc"
