#ifndef SAILTOILET_BUILDINFO_H
#define SAILTOILET_BUILDINFO_H

// BuildInfo: the one place the compiled-in build identity is read.
//
// The version comes from VERSION in harbour-sailtoilet.pro, passed to the
// compiler as APP_VERSION. The User-Agent and the About page (via
// QCoreApplication::applicationVersion()) both read it through this header.
//
// QtCore only, no QObject, no state. Included by BuildInfo.cpp and
// AppGraph.cpp only, which keeps APP_VERSION out of other translation units.
//
// There is no fallback literal on purpose: a build that cannot say which
// version it is must not build, rather than send a wrong User-Agent.
#ifndef APP_VERSION
#  error "APP_VERSION is not defined. It is single-sourced from harbour-sailtoilet.pro (VERSION) — see ADR-013 / MIT-NET-09. There is deliberately NO fallback literal."
#endif

#include <QString>

namespace BuildInfo {

// e.g. "1.1.0": the .pro's VERSION and the RPM spec's Version:.
QString appVersion();

// The identifying User-Agent. Nothing device-, user-, locale- or
// settings-derived enters it: only compile-time constants.
QString userAgent();

// Publishes appVersion() as QCoreApplication::applicationVersion(), read by
// the About page as Qt.application.version. Called once from AppGraph::build().
void publishToApplication();

} // namespace BuildInfo

#endif // SAILTOILET_BUILDINFO_H
