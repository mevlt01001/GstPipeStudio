// theme.h – the active desktop colour scheme and its shared widget and canvas roles.
#pragma once

#include <QColor>
#include <QFont>
#include <QObject>
#include <QString>
#include <functional>

class QApplication;
class QWidget;

class Theme : public QObject {
    Q_OBJECT
public:
    enum class Mode { Dark, Light };

    static Mode mode();
    static void apply(QApplication& app, Mode mode = Mode::Dark);
    static void setMode(QApplication& app, Mode mode);
    static void onChanged(QObject* context, std::function<void()> refresh);
    static void setStyle(QWidget* widget, const QString& tokens);

    // Core semantic surfaces & text
    static QColor background();
    static QColor surface();
    static QColor panel();
    static QColor raised();
    static QColor box();
    static QColor line();
    static QColor lineStrong();
    static QColor text();
    static QColor muted();

    // Brand & semantic status
    static QColor accent();
    static QColor accentHover();
    static QColor onAccent();
    static QColor accentSoft();
    static QColor focusRing() { return accent(); }
    static QColor live();
    static QColor error();
    static QColor errorSoft();
    static QColor warning();

    // Canvas & widget roles
    static QColor grid();
    static QColor elementHeader();
    static QColor templateHeader();
    static QColor link();
    static QColor selection();
    static QColor itemHover();
    static QColor chrome();
    static QColor button();
    static QColor chartSeries(int series);

    static QFont uiFont(int pointSize = 10);
    static QFont monospaceFont(int pointSize = 9);

    static double contrast(const QColor& a, const QColor& b);
    static QString styleSheet();

signals:
    void changed();

private:
    static Theme& instance();
    Mode mode_ = Mode::Dark;
};
