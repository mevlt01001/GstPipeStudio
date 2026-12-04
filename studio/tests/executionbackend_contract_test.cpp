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
        pending_ = callbacks_.size() - 1;
    }
    // Like HelperExecutionBackend: cancel() completes the pending run once, as "cancelled".
    void cancel() override {
        ++cancellations_;
        finish(pending_, "cancelled");
    }

    void finishLatest() { finish(callbacks_.size() - 1, "ok"); }

private:
    void finish(size_t i, const char* status) {
        if (i >= callbacks_.size() || !callbacks_[i]) return;
        Completion done = std::move(callbacks_[i]);
        callbacks_[i] = nullptr;
        gps::UpdateResult res;
        res.status = status;
        done({plans_[i].ticket(), res});
    }

public:

    std::vector<gps::ExecutionPlan> plans_;
    std::vector<Completion> callbacks_;
    size_t pending_ = 0;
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
