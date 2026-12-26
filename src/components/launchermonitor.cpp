
// This file is part of lipstick, a QML desktop library
//
// Copyright (c) 2012 Jolla Ltd.
// Copyright (c) 2024 Chupligin Sergey <neochapay@gmail.com>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License version 2.1 as published by the Free Software Foundation
// and appearing in the file LICENSE.LGPL included in the packaging
// of this file.
//
// This code is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU Lesser General Public License for more details.

#include "launchermonitor.h"

#include "launcheritem.h"

#include <logging.h>

#include <QDir>
#include <QDebug>
#include <QSet>

/**
 * Timeout (in milliseconds) to hold back sending updates, so that we can
 * combine multiple updates to icons and desktop file in one go. Also to
 * avoid doing extraneous updates in case files get added/changed/removed
 * in quick succession.
 **/
#define LAUNCHER_MONITOR_HOLDBACK_TIMEOUT_MS 2000

LauncherMonitor::LauncherMonitor()
    : QObject()
    , m_watcher()
    , m_holdbackTimer()
    , m_knownFiles()
    , m_addedFiles()
    , m_modifiedFiles()
    , m_removedFiles()
{
    initialize();
}

LauncherMonitor::LauncherMonitor(const QString &desktopFilesPath,
        const QString &iconFilesPath)
    : QObject()
    , m_watcher()
    , m_holdbackTimer()
    , m_knownFiles()
    , m_addedFiles()
    , m_modifiedFiles()
    , m_removedFiles()
{
    initialize();

    m_iconFilesPaths << iconFilesPath;
    m_desktopFilesPaths << desktopFilesPath;

    m_watcher.addPaths(m_iconFilesPaths);
    m_watcher.addPaths(m_desktopFilesPaths);

    // Force initial scan of directories
    // Scan the desktop files first, so that the launcher items are already
    // available by the time the icons will be processed
    onDirectoryChanged(desktopFilesPath);
    onDirectoryChanged(iconFilesPath);
}

void LauncherMonitor::initialize()
{
    m_holdbackTimer.setSingleShot(true);

    QObject::connect(&m_watcher, &QFileSystemWatcher::directoryChanged,
                     this, &LauncherMonitor::onDirectoryChanged);
    QObject::connect(&m_watcher, &QFileSystemWatcher::fileChanged,
                     this, &LauncherMonitor::onFileChanged);
    QObject::connect(&m_holdbackTimer, &QTimer::timeout,
                     this, &LauncherMonitor::onHoldbackTimerTimeout);
}

LauncherMonitor::~LauncherMonitor()
{
}

void LauncherMonitor::start()
{
    // Manually force sending an update (this should be called when signals are
    // hooked up and the model is ready to receive update events)
    m_holdbackTimer.stop();
    onHoldbackTimerTimeout();
}

QStringList LauncherMonitor::directories() const
{
    return m_desktopFilesPaths;
}

void LauncherMonitor::setDirectories(const QStringList &dirs)
{
    setDirectories(dirs, &m_desktopFilesPaths);
}

QStringList LauncherMonitor::iconDirectories() const
{
    return m_iconFilesPaths;
}

void LauncherMonitor::setIconDirectories(const QStringList &dirs)
{
    setDirectories(dirs, &m_iconFilesPaths);
}

static QStringList normalizedDirs(const QStringList &dirs)
{
    QStringList result;
    result.reserve(dirs.size());
    for (const QString &dir : dirs) {
        QString normalized = dir;
        if (!normalized.endsWith(QLatin1Char('/'))) {
            normalized.append(QLatin1Char('/'));
        }
        if (!result.contains(normalized)) {
            result.append(normalized);
        }
    }
    return result;
}

void LauncherMonitor::setDirectories(const QStringList &newDirs, QStringList *targetDirs)
{
    const QStringList normalizedNewDirs = normalizedDirs(newDirs);
    if (normalizedDirs(*targetDirs) == normalizedNewDirs) {
        *targetDirs = normalizedNewDirs;
        return;
    }

    static QSet<QString> warnedMissingDirs;
    QStringList newPaths;
    QStringList::ConstIterator it = normalizedNewDirs.begin();
    while (it != normalizedNewDirs.end()) {
        if (!targetDirs->contains(*it)) {
            if (!QDir(*it).exists()) {
                if (!warnedMissingDirs.contains(*it)) {
                    warnedMissingDirs.insert(*it);
                    qWarning() << "LauncherMonitor skipping non-existing directory" << *it;
                }
            } else {
                newPaths << *it;
            }
        } else {
            targetDirs->removeAll(*it);
        }
        ++it;
    }

    if (!targetDirs->isEmpty()) {
        m_watcher.removePaths(*targetDirs);
    }

    *targetDirs = normalizedNewDirs;
    m_watcher.addPaths(newPaths);
    foreach (QString path, newPaths)
        onDirectoryChanged(path);
}

void LauncherMonitor::reset(const QStringList &dirs)
{
    setDirectories(QStringList(), &m_desktopFilesPaths);
    m_knownFiles.clear();
    setDirectories(dirs, &m_desktopFilesPaths);
}

void LauncherMonitor::onDirectoryChanged(const QString &path)
{
    QDir dir(path);
    QStringList seen = dir.entryList();
    QStringList added;
    QStringList removed;
    QStringList &knownFiles = m_knownFiles[path];
    
    // Calculate added and removed files
    foreach (const QString &filename, knownFiles) {
        if (filename.startsWith(".")) {
            continue;
        }

        if (!seen.contains(filename)) {
            removed.append(dir.filePath(filename));
        }
    }
    foreach (const QString &filename, seen) {
        if (filename.startsWith(".")) {
            continue;
        }

        if (!knownFiles.contains(filename)) {
            added.append(dir.filePath(filename));
        }
    }

    // First, stop monitoring all removed files and then tell interested
    // parties that these files have gone.
    // After that, do the same thing for added files.
    if (!removed.isEmpty()) {
        m_watcher.removePaths(removed);

        foreach (const QString &filename, removed) {
            m_modifiedFiles.removeAll(filename);
            if (m_addedFiles.contains(filename)) {
                // We have an "added" notification that's not sent out yet
                // Just remove this notification, as if nothing happened
                //
                // (=> the file has been added and quickly removed again)
                m_addedFiles.removeAll(filename);
            } else {
                m_removedFiles.append(filename);
            }
        }
    }

    if (!added.isEmpty()) {
        m_watcher.addPaths(added);

        foreach (const QString &filename, added) {
            m_modifiedFiles.removeAll(filename);
            if (m_removedFiles.contains(filename)) {
                // We have a "removed" notification that's not sent out yet
                // Just remove this notification, as if nothing happened
                //
                // (=> the file has vanished and re-appeared quickly)
                m_removedFiles.removeAll(filename);
            } else {
                m_addedFiles.append(filename);
            }
        }
    }

    // Schedule updating the launcher icons
    m_holdbackTimer.start(LAUNCHER_MONITOR_HOLDBACK_TIMEOUT_MS);

    knownFiles = seen;
}

void LauncherMonitor::onFileChanged(const QString &path)
{
    m_modifiedFiles.append(path);
    // Schedule updating the launcher icons
    m_holdbackTimer.start(LAUNCHER_MONITOR_HOLDBACK_TIMEOUT_MS);
}

void LauncherMonitor::onHoldbackTimerTimeout()
{
    QStringList modifiedCandidates = m_modifiedFiles;
    foreach (const QString &filename, modifiedCandidates) {
        // This takes care of avoiding sending modifications for two cases:
        //   1. The file was added and then modified
        //   2. The file was modified and then removed
        if (m_addedFiles.contains(filename) || m_removedFiles.contains(filename)) {
            m_modifiedFiles.removeOne(filename);
        }
    }

    if (m_addedFiles.isEmpty() && m_modifiedFiles.isEmpty() && m_removedFiles.isEmpty()) {
        // Nothing to update
        return;
    }

    qCDebug(lcLipstickAppLaunchLog) << "=========";
    qCDebug(lcLipstickAppLaunchLog) << "Added:" << m_addedFiles;
    qCDebug(lcLipstickAppLaunchLog) << "Modified:" << m_modifiedFiles;
    qCDebug(lcLipstickAppLaunchLog) << "Removed:" << m_removedFiles;
    qCDebug(lcLipstickAppLaunchLog) << "=========";

    emit filesUpdated(m_addedFiles, m_modifiedFiles, m_removedFiles);
    m_addedFiles.clear();
    m_modifiedFiles.clear();
    m_removedFiles.clear();
}
