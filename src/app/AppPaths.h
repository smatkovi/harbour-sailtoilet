#ifndef SAILTOILET_APPPATHS_H
#define SAILTOILET_APPPATHS_H

// AppPaths: the only place in this app that calls QStandardPaths.
//
//   data   ~/.local/share/harbour-sailtoilet/harbour-sailtoilet/   (AppDataLocation)
//   db     <data>/sailtoilet.db
//   conf   <data>/settings.conf
//   tiles  ~/.cache/harbour-sailtoilet/tiles/                      (CacheLocation + "/tiles")
//
// Only AppDataLocation and CacheLocation are used; a security gate checks
// that no other QStandardPaths location appears anywhere in the app.
//
// dataDir() and tileCacheDir() are created recursively and forced to mode
// 0700 on every call, so a directory with looser bits is tightened too.
//
// Settings live in dataDir(), not ~/.config: under the SailfishOS app
// sandbox a QSettings write under ~/.config did not survive a relaunch.
//
// Stateless; safe to call from any thread.
//
// Portions adapted from harbour-sailtide (MIT licence, same author):
//   Copyright (c) 2026 Linuxman. Permission is hereby granted, free of
//   charge, to any person obtaining a copy of this software and associated
//   documentation files (the "Software"), to deal in the Software without
//   restriction. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY
//   KIND. (Full text: https://gitea.com/Linuxman/harbour-sailtide/LICENSE)

#include <QString>

namespace AppPaths {

// ~/.local/share/harbour-sailtoilet/harbour-sailtoilet   (0700, created)
QString dataDir();

// ~/.cache/harbour-sailtoilet                            (0700, created)
QString cacheDir();

// <dataDir>/sailtoilet.db
QString dbPath();

// <dataDir>/settings.conf
QString settingsPath();

// <cacheDir>/tiles                                       (0700, created)
QString tileCacheDir();

} // namespace AppPaths

#endif // SAILTOILET_APPPATHS_H
