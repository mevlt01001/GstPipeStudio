// mcp_tool_helpers.h – Shared inline JSON/serialization helpers for IMcpTool implementations.
#pragma once

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include "contract.h"
#include "graph.h"
#include "wire.h"

inline QJsonObject toolTextResult(const QString& text, bool isError = false) {
    return {
        {"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", text}}}},
        {"isError", isError},
    };
}

inline QJsonObject toolJsonResult(const QJsonObject& obj, bool isError = false) {
    return toolTextResult(QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented)), isError);
}

inline QJsonObject serializeUpdateResult(const gps::UpdateResult& r) {
    QJsonArray pads;
    for (const auto& p : r.pads) {
        pads.append(QJsonObject{
            {"element", fromStd(p.element)},
            {"pad", fromStd(p.pad)},
            {"identity", fromStd(p.identity)},
            {"templateName", fromStd(p.templateName)},
            {"presence", fromStd(p.presence)},
            {"isSrc", p.isSrc},
            {"linked", p.linked},
            {"temporaryEnd", p.temporaryEnd},
            {"unknownData", p.unknownData},
            {"caps", fromStd(p.caps)},
            {"allowed", fromStd(p.allowed)},
        });
    }
    QJsonArray diagnostics;
    for (const auto& d : r.diagnostics) {
        diagnostics.append(QJsonObject{
            {"element", fromStd(d.element)},
            {"pad", fromStd(d.pad)},
            {"message", fromStd(d.message)},
            {"isError", d.isError},
        });
    }
    QJsonArray missing;
    for (const auto& m : r.missing) missing.append(fromStd(m));
    QJsonArray refused;
    for (const auto& ref : r.refused) refused.append(fromStd(ref));

    return {
        {"status", fromStd(r.status)},
        {"message", fromStd(r.message)},
        {"errorElement", fromStd(r.errorElement)},
        {"ms", r.ms},
        {"complete", r.complete()},
        {"pads", pads},
        {"diagnostics", diagnostics},
        {"missing", missing},
        {"refused", refused},
    };
}

inline QJsonObject serializeGraph(const gps::Graph& g) {
    QJsonArray elements;
    for (const auto& e : g.elements) {
        QJsonObject props;
        for (const auto& [k, v] : e.props) props.insert(fromStd(k), fromStd(v));
        QJsonArray pads;
        for (const auto& p : e.pads) {
            pads.append(QJsonObject{
                {"identity", fromStd(p.identity)},
                {"direction", p.direction == gps::Pad::Direction::Source ? "src" : "sink"},
                {"templateCaps", fromStd(p.templateCaps)},
                {"negotiatedCaps", fromStd(p.negotiatedCaps)},
                {"allowedCaps", fromStd(p.allowedCaps)},
            });
        }
        elements.append(QJsonObject{
            {"name", fromStd(e.name)},
            {"factory", fromStd(e.factory)},
            {"group", fromStd(e.group)},
            {"props", props},
            {"x", e.x},
            {"y", e.y},
            {"pads", pads},
        });
    }
    QJsonArray links;
    for (const auto& l : g.links) {
        links.append(QJsonObject{
            {"srcElement", fromStd(l.srcElement)},
            {"srcPad", fromStd(l.srcPad)},
            {"sinkElement", fromStd(l.sinkElement)},
            {"sinkPad", fromStd(l.sinkPad)},
            {"caps", fromStd(l.caps)},
        });
    }
    QJsonArray exposed;
    for (const auto& ex : g.exposed) {
        exposed.append(QJsonObject{
            {"name", fromStd(ex.name)},
            {"element", fromStd(ex.element)},
            {"property", fromStd(ex.property)},
        });
    }
    return {
        {"name", fromStd(g.name)},
        {"elements", elements},
        {"links", links},
        {"exposed", exposed},
    };
}

inline QJsonObject makeSchema(const QJsonObject& properties, const QStringList& required = {}) {
    QJsonArray req;
    for (const QString& r : required) req.append(r);
    return {{"type", "object"}, {"properties", properties}, {"required", req}};
}
