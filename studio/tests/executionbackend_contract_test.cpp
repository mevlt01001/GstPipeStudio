// executionbackend_contract_test.cpp – runs the IExecutionBackend contract against all implementations.
#include <QtTest>
#include <gst/gst.h>

#include "executionbackend.h"
#include "executionbackendcontract.h"
#include "gst_element_creator.h"
#include "gst_engine.h"
#include "helperclient.h"

namespace {

class DeferredContractBackend final : public gps::IExecutionBackend {
public:
    void execute(const gps::ExecutionPlan& plan, Completion done) override {
        plans_.push_back(plan);
        callbacks_.push_back(std::move(done));
    }
    void cancel() override { ++cancellations_; }

    void finishLatest() {
        if (callbacks_.empty()) return;
        const size_t i = callbacks_.size() - 1;
        gps::UpdateResult res;
        res.status = "ok";
        callbacks_[i]({plans_[i].ticket(), res});
    }

    std::vector<gps::ExecutionPlan> plans_;
    std::vector<Completion> callbacks_;
    int cancellations_ = 0;
};

}  // namespace

class ExecutionBackendContractTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { gst_init(nullptr, nullptr); }

    void testBackends_data() {
        QTest::addColumn<QString>("kind");
        QTest::newRow("GstEngine") << QString("gst");
        QTest::newRow("HelperExecutionBackend") << QString("helper");
        QTest::newRow("DeferredBackend") << QString("deferred");
    }

    void testBackends() {
        QFETCH(QString, kind);
        contract::ExecutionBackendCase c;
        c.name = kind;
        if (kind == "gst") {
            c.expectSyncExecute = true;
            c.expectCancelSilent = false;
            c.make = [] {
                return std::make_unique<gps::GstEngine>(gps::UpdateOptions{3000, {}}, gps::LogFn{});
            };
            c.makePlan = [](int ticket) {
                return contract::defaultExecutionPlan(ticket, &gps::GstElementCreator::queryFactoryTraits);
            };
        } else if (kind == "helper") {
            c.make = [] {
                static HelperPaths helpers = [] {
                    HelperPaths h;
                    h.binDir = qEnvironmentVariable("GPS_BIN_DIR");
                    return h;
                }();
                return std::make_unique<HelperExecutionBackend>(helpers, 5000);
            };
            c.makePlan = [](int ticket) {
                return contract::defaultExecutionPlan(
                    ticket, [](const std::string& f) { return gps::FactoryTraits{f == "videotestsrc"}; });
            };
        } else {
            c.expectCancelSilent = true;
            c.make = [] { return std::make_unique<DeferredContractBackend>(); };
            c.makePlan = [](int ticket) {
                return contract::defaultExecutionPlan(
                    ticket, [](const std::string& f) { return gps::FactoryTraits{f == "videotestsrc"}; });
            };
            c.drive = [](gps::IExecutionBackend& b) {
                auto& d = static_cast<DeferredContractBackend&>(b);
                QTimer::singleShot(0, [&d] { d.finishLatest(); });
            };
        }
        contract::runExecutionBackendContract(c);
    }
};

QTEST_MAIN(ExecutionBackendContractTest)
#include "executionbackend_contract_test.moc"
