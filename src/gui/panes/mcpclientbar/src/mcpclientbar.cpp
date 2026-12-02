// mcpclientbar.cpp – see mcpclientbar.h.
#include "mcpclientbar.h"

#include <QHBoxLayout>
#include <QPushButton>
#include <QStyle>

McpClientBar::McpClientBar(QWidget* parent) : QWidget(parent) {
    setObjectName("mcpClientBar");
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    for (const McpClientStatus& s : McpClientInstaller::detectAll(homeOverride_)) {
        auto* btn = new QPushButton(this);
        btn->setObjectName(QString("mcpClientBtn_%1").arg(s.id));
        btn->setCursor(Qt::PointingHandCursor);
        connect(btn, &QPushButton::clicked, this, [this, c = s.client] { toggleClient(c); });
        buttons_.insert(s.client, btn);
        layout->addWidget(btn);
    }

    refresh();
}

void McpClientBar::setHomeOverride(const QString& home) {
    homeOverride_ = home;
    refresh();
}

void McpClientBar::refresh() {
    for (const McpClientStatus& s : McpClientInstaller::detectAll(homeOverride_)) {
        QPushButton* btn = buttons_.value(s.client);
        if (!btn) continue;

        btn->setText(QString("%1 %2").arg(s.installed ? QString::fromUtf8("\xE2\x97\x8F") : QString::fromUtf8("\xE2\x97\x8B"),
                                          s.displayName));
        btn->setProperty("mcpConnected", s.installed);
        if (QStyle* st = btn->style()) {
            st->unpolish(btn);
            st->polish(btn);
        }

        const QString stateText = s.installed
                                      ? QString("Registered (%1)\nClick to remove the MCP registration.").arg(s.configPath)
                                      : QString("%1 (%2)\nClick to connect gps-mcp.")
                                            .arg(s.detected ? QStringLiteral("Detected") : QStringLiteral("Not detected yet"),
                                                 s.configPath);
        btn->setToolTip(stateText);
    }
}

void McpClientBar::toggleClient(McpClient client) {
    const McpClientStatus current = McpClientInstaller::status(client, homeOverride_);
    QString err;
    const bool ok = current.installed
                        ? McpClientInstaller::uninstall(client, homeOverride_, &err)
                        : McpClientInstaller::install(client, QStringLiteral("gps-mcp"), homeOverride_, &err);
    refresh();
    if (!ok) {
        emit errorOccurred(err.isEmpty() ? QString("Failed to update %1 configuration").arg(current.displayName) : err);
        return;
    }
    emit clientToggled(current.displayName, !current.installed);
}
