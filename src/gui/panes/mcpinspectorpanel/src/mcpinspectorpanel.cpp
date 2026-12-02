// mcpinspectorpanel.cpp – see mcpinspectorpanel.h.
#include "mcpinspectorpanel.h"

#include <QAbstractItemView>
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

#include "mcpclientbar.h"
#include "mcpclientinstaller.h"
#include "theme.h"

namespace {

QString prettyJson(const QString& raw) {
    if (raw.trimmed().isEmpty()) return {};
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(raw.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError) return raw;
    return QString::fromUtf8(doc.toJson(QJsonDocument::Indented));
}

QFont monoFont() {
    QFont mono("DejaVu Sans Mono", 9);
    mono.setStyleHint(QFont::Monospace);
    return mono;
}

}  // namespace

McpInspectorPanel::McpInspectorPanel(McpAuditLogger& audit, QWidget* parent)
    : QWidget(parent), audit_(audit) {
    setObjectName("mcpInspectorPanel");

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(6);

    // Row 1: Bridge status + One-click AI client registration + Utility actions
    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(8);

    bridgeBadge_ = new QLabel(this);
    bridgeBadge_->setObjectName("mcpBridgeBadge");
    updateBridgeBadge();

    auto* connectLabel = new QLabel("Clients:", this);
    Theme::setStyle(connectLabel, "color: @muted@;");

    clientBar_ = new McpClientBar(this);

    copyButton_ = new QPushButton("Copy MCP Config", this);
    copyButton_->setObjectName("mcpCopyConfigButton");

    openLogButton_ = new QPushButton("Open Audit Log", this);
    openLogButton_->setObjectName("mcpOpenLogButton");

    clearButton_ = new QPushButton("Clear", this);
    clearButton_->setObjectName("mcpClearButton");

    topRow->addWidget(bridgeBadge_);
    topRow->addWidget(connectLabel);
    topRow->addWidget(clientBar_);
    topRow->addStretch(1);
    topRow->addWidget(copyButton_);
    topRow->addWidget(openLogButton_);
    topRow->addWidget(clearButton_);
    root->addLayout(topRow);

    // Row 2: Filter
    filterEdit_ = new QLineEdit(this);
    filterEdit_->setObjectName("mcpFilterEdit");
    filterEdit_->setPlaceholderText("Filter MCP calls (client, method, tool, status)...");
    filterEdit_->setClearButtonEnabled(true);
    root->addWidget(filterEdit_);

    auto* vSplitter = new QSplitter(Qt::Vertical, this);

    table_ = new QTableWidget(0, 6, vSplitter);
    table_->setObjectName("mcpAuditTable");
    table_->setHorizontalHeaderLabels({"Time", "Client", "Method / Tool", "Mode", "Duration (ms)", "Status"});
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setAlternatingRowColors(true);
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setStretchLastSection(false);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);

    auto* jsonSplitter = new QSplitter(Qt::Horizontal, vSplitter);

    auto* reqPane = new QWidget(jsonSplitter);
    auto* reqLayout = new QVBoxLayout(reqPane);
    reqLayout->setContentsMargins(0, 0, 0, 0);
    reqLayout->setSpacing(2);
    auto* reqTitle = new QLabel("Request JSON", reqPane);
    Theme::setStyle(reqTitle, "color: @muted@; font-weight: 600;");
    reqLayout->addWidget(reqTitle);
    requestView_ = new QPlainTextEdit(reqPane);
    requestView_->setObjectName("mcpRequestView");
    requestView_->setReadOnly(true);
    requestView_->setFont(monoFont());
    requestView_->setPlaceholderText("Select an MCP call above to inspect its JSON-RPC request.");
    reqLayout->addWidget(requestView_, 1);

    auto* respPane = new QWidget(jsonSplitter);
    auto* respLayout = new QVBoxLayout(respPane);
    respLayout->setContentsMargins(0, 0, 0, 0);
    respLayout->setSpacing(2);
    auto* respTitle = new QLabel("Response JSON", respPane);
    Theme::setStyle(respTitle, "color: @muted@; font-weight: 600;");
    respLayout->addWidget(respTitle);
    responseView_ = new QPlainTextEdit(respPane);
    responseView_->setObjectName("mcpResponseView");
    responseView_->setReadOnly(true);
    responseView_->setFont(monoFont());
    responseView_->setPlaceholderText("Select an MCP call above to inspect its JSON-RPC response.");
    respLayout->addWidget(responseView_, 1);

    vSplitter->addWidget(table_);
    vSplitter->addWidget(jsonSplitter);
    vSplitter->setStretchFactor(0, 1);
    vSplitter->setStretchFactor(1, 1);
    root->addWidget(vSplitter, 1);

    connect(filterEdit_, &QLineEdit::textChanged, this, &McpInspectorPanel::applyFilter);
    connect(copyButton_, &QPushButton::clicked, this, &McpInspectorPanel::copyConfig);
    connect(openLogButton_, &QPushButton::clicked, this, &McpInspectorPanel::openAuditLog);
    connect(clearButton_, &QPushButton::clicked, this, [this] { audit_.clear(); });
    connect(table_, &QTableWidget::itemSelectionChanged, this, &McpInspectorPanel::showSelectedDetails);
    connect(clientBar_, &McpClientBar::clientToggled, this, &McpInspectorPanel::clientToggled);
    connect(clientBar_, &McpClientBar::errorOccurred, this, &McpInspectorPanel::clientError);

    connect(&audit_, &McpAuditLogger::recorded, this, &McpInspectorPanel::appendEntry);
    connect(&audit_, &McpAuditLogger::cleared, this, &McpInspectorPanel::clearEntries);

    Theme::onChanged(this, [this] {
        updateBridgeBadge();
        for (int row = 0; row < table_->rowCount(); ++row) {
            if (QTableWidgetItem* statusItem = table_->item(row, 5)) {
                const int idx = table_->item(row, 0)->data(Qt::UserRole).toInt();
                if (idx >= 0 && idx < entries_.size()) {
                    statusItem->setForeground(entries_.at(idx).ok ? Theme::accent() : Theme::error());
                }
            }
        }
    });

    loadRecent();
}

void McpInspectorPanel::setBridgeListening(bool listening) {
    if (bridgeListening_ == listening) return;
    bridgeListening_ = listening;
    updateBridgeBadge();
}

void McpInspectorPanel::updateBridgeBadge() {
    if (!bridgeBadge_) return;
    if (bridgeListening_) {
        bridgeBadge_->setText(QString::fromUtf8("\xE2\x97\x8F Bridge Live"));
        bridgeBadge_->setToolTip("Live GUI MCP bridge is listening for gps-mcp connections.");
        Theme::setStyle(bridgeBadge_, "color: @accent@; font-weight: 600;");
    } else {
        bridgeBadge_->setText(QString::fromUtf8("\xE2\x97\x8B Bridge Offline"));
        bridgeBadge_->setToolTip("Live GUI MCP bridge is not active.");
        Theme::setStyle(bridgeBadge_, "color: @muted@;");
    }
}

QString McpInspectorPanel::mcpConfigJson() {
    return McpClientInstaller::configSnippet(McpClient::Antigravity);
}

void McpInspectorPanel::loadRecent() {
    clearEntries();
    for (const McpAuditEntry& entry : audit_.recent(200)) {
        appendEntry(entry);
    }
}

void McpInspectorPanel::appendEntry(const McpAuditEntry& entry) {
    const int idx = entries_.size();
    entries_.append(entry);

    const int row = table_->rowCount();
    table_->insertRow(row);

    const QString target = entry.toolOrResource.isEmpty() ? entry.method
                                                        : QString("%1 (%2)").arg(entry.method, entry.toolOrResource);
    const QString client = entry.clientVersion.isEmpty()
                               ? entry.clientName
                               : QString("%1 %2").arg(entry.clientName, entry.clientVersion);
    const QString status = entry.ok ? QStringLiteral("ok")
                                    : (entry.errorSummary.isEmpty() ? QStringLiteral("error") : entry.errorSummary);

    auto* timeItem = new QTableWidgetItem(entry.timestamp);
    timeItem->setData(Qt::UserRole, idx);
    auto* statusItem = new QTableWidgetItem(status);
    statusItem->setForeground(entry.ok ? Theme::accent() : Theme::error());

    table_->setItem(row, 0, timeItem);
    table_->setItem(row, 1, new QTableWidgetItem(client));
    table_->setItem(row, 2, new QTableWidgetItem(target));
    table_->setItem(row, 3, new QTableWidgetItem(entry.mode));
    table_->setItem(row, 4, new QTableWidgetItem(QString::number(entry.durationMs, 'f', 2)));
    table_->setItem(row, 5, statusItem);

    const bool hidden = !matchesFilter(entry, filterEdit_->text().trimmed());
    table_->setRowHidden(row, hidden);
    if (table_->currentRow() < 0 && !hidden) {
        table_->selectRow(row);
    }
    emit countChanged(entries_.size());
}

void McpInspectorPanel::clearEntries() {
    entries_.clear();
    table_->setRowCount(0);
    requestView_->clear();
    responseView_->clear();
    emit countChanged(0);
}

bool McpInspectorPanel::matchesFilter(const McpAuditEntry& e, const QString& needle) const {
    if (needle.isEmpty()) return true;
    return e.clientName.contains(needle, Qt::CaseInsensitive) ||
           e.method.contains(needle, Qt::CaseInsensitive) ||
           e.toolOrResource.contains(needle, Qt::CaseInsensitive) ||
           e.mode.contains(needle, Qt::CaseInsensitive) ||
           e.errorSummary.contains(needle, Qt::CaseInsensitive) ||
           (e.ok ? QStringLiteral("ok") : QStringLiteral("error")).contains(needle, Qt::CaseInsensitive);
}

void McpInspectorPanel::applyFilter() {
    const QString needle = filterEdit_->text().trimmed();
    for (int row = 0; row < table_->rowCount(); ++row) {
        const int idx = table_->item(row, 0)->data(Qt::UserRole).toInt();
        table_->setRowHidden(row, !matchesFilter(entries_.at(idx), needle));
    }
}

void McpInspectorPanel::showSelectedDetails() {
    const int row = table_->currentRow();
    if (row < 0 || !table_->item(row, 0)) {
        requestView_->clear();
        responseView_->clear();
        return;
    }
    const int idx = table_->item(row, 0)->data(Qt::UserRole).toInt();
    if (idx < 0 || idx >= entries_.size()) return;
    const McpAuditEntry& e = entries_.at(idx);
    requestView_->setPlainText(prettyJson(e.requestJson));
    responseView_->setPlainText(prettyJson(e.responseJson));
}

void McpInspectorPanel::copyConfig() {
    if (QClipboard* cb = QGuiApplication::clipboard()) {
        cb->setText(mcpConfigJson());
    }
    emit configCopied();
}

void McpInspectorPanel::openAuditLog() {
    QDesktopServices::openUrl(QUrl::fromLocalFile(audit_.logPath()));
}
