// viewpreferences.cpp – see viewpreferences.h.
#include "viewpreferences.h"

#include "settings.h"

ViewPreferences::ViewPreferences(Settings& settings, QObject* parent)
    : QObject(parent), settings_(settings), routing_(settings.linkRouting()), autoAlign_(settings.autoAlign()) {}

void ViewPreferences::setRouting(layout::Routing routing) {
    if (routing == routing_) return;
    routing_ = routing;
    settings_.setLinkRouting(routing);
    emit changed();
}

void ViewPreferences::setAutoAlign(bool on) {
    if (on == autoAlign_) return;
    autoAlign_ = on;
    settings_.setAutoAlign(on);
    emit changed();
}

void ViewPreferences::setConnectedMove(bool on) {
    if (on == connectedMove_) return;
    connectedMove_ = on;
    emit changed();
}
