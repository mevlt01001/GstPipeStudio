#include "check.h"
#include "extension_registry.h"

#include <memory>
#include <string>
#include <string_view>

namespace {

class TestExtension {
public:
    virtual ~TestExtension() = default;
    virtual std::string_view id() const = 0;
    virtual std::string_view name() const = 0;
};

class StubExtension final : public TestExtension {
public:
    StubExtension(std::string id, std::string name)
        : id_(std::move(id)), name_(std::move(name)) {}

    std::string_view id() const override { return id_; }
    std::string_view name() const override { return name_; }

private:
    std::string id_;
    std::string name_;
};

}  // namespace

int main() {
    gps::core::ExtensionRegistry<TestExtension> registry;
    CHECK_EQ(registry.size(), size_t{0});
    CHECK(!registry.contains("alpha"));
    CHECK(registry.find("alpha") == nullptr);

    // Reject null item or empty id
    CHECK(!registry.registerItem("null", nullptr));
    CHECK(!registry.registerItem("", std::make_unique<StubExtension>("empty", "Empty")));
    CHECK_EQ(registry.size(), size_t{0});

    // Register items and verify lookup + order
    CHECK(registry.registerItem("alpha", std::make_unique<StubExtension>("alpha", "Alpha Module")));
    CHECK(registry.registerItem("beta", std::make_unique<StubExtension>("beta", "Beta Module")));
    CHECK(registry.registerItem("gamma", std::make_unique<StubExtension>("gamma", "Gamma Module")));
    CHECK_EQ(registry.size(), size_t{3});

    // Duplicate rejection
    CHECK(!registry.registerItem("beta", std::make_unique<StubExtension>("beta", "Duplicate Beta")));
    CHECK_EQ(registry.size(), size_t{3});

    // contains() and find()
    CHECK(registry.contains("alpha"));
    CHECK(registry.contains("beta"));
    CHECK(registry.contains("gamma"));
    CHECK(!registry.contains("delta"));

    TestExtension* beta = registry.find("beta");
    CHECK(beta != nullptr);
    if (beta) {
        CHECK_EQ(beta->id(), std::string_view("beta"));
        CHECK_EQ(beta->name(), std::string_view("Beta Module"));
    }
    CHECK(registry.find("delta") == nullptr);

    // Insertion order preserved in items()
    const auto& items = registry.items();
    CHECK_EQ(items.size(), size_t{3});
    CHECK_EQ(items[0]->id(), std::string_view("alpha"));
    CHECK_EQ(items[1]->id(), std::string_view("beta"));
    CHECK_EQ(items[2]->id(), std::string_view("gamma"));

    return finish("core_test");
}
