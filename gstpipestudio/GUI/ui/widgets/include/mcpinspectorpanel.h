// mcpinspectorpanel.h – live MCP audit inspector panel with one-click AI client registration and JSON inspection.
#pragma once

#include <QList>
#include <QWidget>

#include "mcpaudit.h"

class McpClientBar;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;

class McpInspectorPanel : public QWidget {
    Q_OBJECT
public:
    explicit McpInspectorPanel(McpAuditLogger& audit, QWidget* parent = nullptr);

    int entryCount() const { return entries_.size(); }
    void setBridgeListening(bool listening);
    McpClientBar* clientBar() const { return clientBar_; }
    static QString mcpConfigJson();

signals:
    void configCopied();
    void countChanged(int count);
    void clientToggled(const QString& displayName, bool connected);
    void clientError(const QString& message);

private:
    void loadRecent();
    void appendEntry(const McpAuditEntry& entry);
    void clearEntries();
    void applyFilter();
    bool matchesFilter(const McpAuditEntry& entry, const QString& needle) const;
    void showSelectedDetails();
    void copyConfig();
    void openAuditLog();
    void updateBridgeBadge();

    McpAuditLogger& audit_;
    QList<McpAuditEntry> entries_;
    bool bridgeListening_ = false;
    QLabel* bridgeBadge_ = nullptr;
    McpClientBar* clientBar_ = nullptr;
    QLineEdit* filterEdit_ = nullptr;
    QPushButton* copyButton_ = nullptr;
    QPushButton* openLogButton_ = nullptr;
    QPushButton* clearButton_ = nullptr;
    QTableWidget* table_ = nullptr;
    QPlainTextEdit* requestView_ = nullptr;
    QPlainTextEdit* responseView_ = nullptr;
};
