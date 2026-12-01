// mcpclientbar.h – reusable one-click toggle bar for registering gps-mcp with AI clients.
#pragma once

#include <QHash>
#include <QWidget>

#include "mcpclientinstaller.h"

class QPushButton;

class McpClientBar : public QWidget {
    Q_OBJECT
public:
    explicit McpClientBar(QWidget* parent = nullptr);

    void setHomeOverride(const QString& home);
    void refresh();

signals:
    void clientToggled(const QString& displayName, bool connected);
    void errorOccurred(const QString& message);

private:
    void toggleClient(McpClient client);

    QString homeOverride_;
    QHash<McpClient, QPushButton*> buttons_;
};
