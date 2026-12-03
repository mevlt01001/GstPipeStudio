// environmentservice.cpp – see environmentservice.h.
#include "environmentservice.h"

EnvironmentService::EnvironmentService(QObject* parent) : QObject(parent) {
    connect(&check_, &StartupCheck::finished, this, &EnvironmentService::checked);
}

void EnvironmentService::check() { check_.start(); }
