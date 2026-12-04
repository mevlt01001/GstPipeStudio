// mcptoolcontract.h – contract test suite for IMcpTool implementations.
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QTest>
#include <functional>
#include <memory>
#include <vector>

#include "imcptool.h"

namespace contract {

inline void runMcpToolCollectionContract(const std::vector<const IMcpTool*>& tools,
                                         const std::function<McpToolContext()>& makeNullDocCtx,
                                         const QSet<QString>& expectMissingArgAccepts = {}) {
    QVERIFY(!tools.empty());
    QSet<QString> seenNames;

    for (const IMcpTool* tool : tools) {
        QVERIFY(tool != nullptr);

        // 1. name() is non-empty and unique across all tools; description() is non-empty.
        // Contract (studio/mcptool/imcptool.h:59-60, studio/agents/tools/builtin_tools.cpp:16-17):
        // Every registered IMcpTool has a unique non-empty name and non-empty description.
        const QString name = tool->name();
        const QString desc = tool->description();
        QVERIFY2(!name.isEmpty(), "IMcpTool::name() must not be empty");
        QVERIFY2(!seenNames.contains(name), qPrintable("Duplicate IMcpTool name: " + name));
        seenNames.insert(name);
        QVERIFY2(!desc.isEmpty(), qPrintable("Empty description on tool: " + name));

        // 2. inputSchema() is a valid JSON object schema ("type": "object", "properties": {...}).
        // Contract (studio/mcptool/imcptool.h:61, studio/agents/mcphelpers/mcp_tool_helpers.h:35-45):
        // inputSchema() returns a JSON object with type == "object" and a properties object.
        const QJsonObject schema = tool->inputSchema();
        QCOMPARE(schema.value("type").toString(), QString("object"));
        QVERIFY2(schema.value("properties").isObject(), qPrintable("Missing properties object on " + name));

        // 3. Metadata calls (name, description, inputSchema) are pure/idempotent.
        // Contract (studio/mcptool/imcptool.h:59-61):
        // Repeated metadata queries return identical values with no side effects.
        QCOMPARE(tool->name(), name);
        QCOMPARE(tool->description(), desc);
        QCOMPARE(tool->inputSchema(), schema);

        // 4. execute() with ctx.document == nullptr does not crash.
        // Contract (studio/mcptool/imcptool.h:51):
        // McpToolContext::document may be null; tools must handle null safely without crashing.
        {
            McpToolContext ctx = makeNullDocCtx();
            ctx.document = nullptr;
            bool isError = false;
            const QJsonObject res = tool->execute(ctx, QJsonObject{}, &isError);
            QVERIFY(res.contains("content") || res.contains("isError"));

            // 5. Tools declaring non-empty "required" fields report error on empty args.
            // Contract (studio/mcptool/imcptool.h:62):
            // Calling execute() with missing required arguments sets *isError = true and res["isError"] == true.
            const QJsonArray required = schema.value("required").toArray();
            if (!required.isEmpty()) {
                if (expectMissingArgAccepts.contains(name)) {
                    QEXPECT_FAIL("", qPrintable("new LSP: tool accepts empty required args: " + name), Continue);
                }
                QVERIFY2(isError && res.value("isError").toBool(),
                         qPrintable("Expected error on missing required args for " + name));
            }
        }
    }
}

}  // namespace contract
