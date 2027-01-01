/***************************************************************************
**
** Copyright (c) 2014 Jolla Ltd.
**
** This file is part of lipstick.
**
** This library is free software; you can redistribute it and/or
** modify it under the terms of the GNU Lesser General Public
** License version 2.1 as published by the Free Software Foundation
** and appearing in the file LICENSE.LGPL included in the packaging
** of this file.
**
****************************************************************************/

#include <MDConfItem>
#include <QProcess>
#include <QtTest/QtTest>

#include "launcheritem.h"
#include "launchermodel.h"
#include "ut_launchermodel.h"
#include "mdesktopentry.h"

// Exec line and sandboxing of the stubbed desktop entries
static QString desktopExec;
static bool desktopSandboxed = false;

class MDesktopEntryPrivate
{
public:
    MDesktopEntryPrivate(const QString &fileName)
        : m_fileName(fileName)
    {
    }

    QString m_fileName;
};

MDesktopEntry::MDesktopEntry(const QString &fileName)
    : d_ptr(new MDesktopEntryPrivate(fileName))
{
}

MDesktopEntry::~MDesktopEntry()
{
    delete d_ptr;
}

QString
MDesktopEntry::fileName() const
{
    return d_ptr->m_fileName;
}

QString
MDesktopEntry::exec() const
{
    return desktopExec;
}

QString
MDesktopEntry::name() const
{
    return "";
}

QString
MDesktopEntry::icon() const
{
    return "";
}

QString
MDesktopEntry::type() const
{
    return "Application";
}

QStringList
MDesktopEntry::categories() const
{
    return QStringList();
}

QString
MDesktopEntry::nameUnlocalized() const
{
    return "";
}

bool
MDesktopEntry::noDisplay() const
{
    return false;
}

QStringList
MDesktopEntry::notShowIn() const
{
    return QStringList();
}

bool
MDesktopEntry::isValid() const
{
    return true;
}

bool
MDesktopEntry::isSandboxed() const
{
    return desktopSandboxed;
}

uint
MDesktopEntry::hash() const
{
    return 1234;
}

QString
MDesktopEntry::value(const QString &group, const QString &key) const
{
    Q_UNUSED(key)
    Q_UNUSED(group)

    return QString();
}

// Configured values by key; the definition here preempts the one of libmlite
static QHash<QString, QVariant> configuration;

QVariant MDConfItem::value(const QVariant &defaultValue) const
{
    return configuration.value(key(), defaultValue);
}

bool QFile::exists() const
{
    return true;
}

// Records the last launched command instead of starting it
static QString launchedProgram;
static QStringList launchedArguments;

bool QProcess::startDetached(qint64 *pid)
{
    launchedProgram = program();
    launchedArguments = arguments();
    if (pid)
        *pid = 0;
    return true;
}

void Ut_LauncherModel::init()
{
    launcherModel = new LauncherModel();
}

void Ut_LauncherModel::cleanup()
{
    delete launcherModel;
}

void Ut_LauncherModel::testUpdating()
{
    // Test if basic updating behavior works for a random package
    QVERIFY(launcherModel->packageInModel("somepackage") == NULL);

    launcherModel->updatingStarted("somepackage", "Some Package",
                                   "/usr/share/pixmaps/example.png", "", "org.example.caller");

    auto item = launcherModel->packageInModel("somepackage");
    QVERIFY(item != NULL);
    QVERIFY(item->updatingProgress() == -1);
    QVERIFY(item->isTemporary());
    QVERIFY(launcherModel->temporaryItemToReplace() == item);

    launcherModel->updatingProgress("somepackage", 20, "org.example.caller");

    QVERIFY(launcherModel->packageInModel("somepackage") == item);
    QVERIFY(item->updatingProgress() == 20);

    launcherModel->updatingProgress("somepackage", 40, "org.example.caller");

    QVERIFY(launcherModel->packageInModel("somepackage") == item);
    QVERIFY(item->updatingProgress() == 40);

    launcherModel->updatingFinished("somepackage", "org.example.caller");

    // The temporary item is removed asynchronously after a holdback period
    // (LAUNCHER_UPDATING_REMOVAL_HOLDBACK_MS in launchermodel.cpp is 3000 ms)
    QTRY_VERIFY_WITH_TIMEOUT(launcherModel->packageInModel("somepackage") == NULL, 5000);
    QVERIFY(launcherModel->temporaryItemToReplace() == NULL);
}

void Ut_LauncherModel::testUpdatingFileAppears()
{
    // Test that starting an update with a non-existing item will add it to the
    // launcher list, and that when the file appears during the updating phase,
    // it will properly be transformed into a non-temporary launcher item and
    // persist even after the updating phase has finished.
    QVERIFY(launcherModel->packageInModel("somepackage") == NULL);

    const QString DESKTOPFILE("/usr/share/applications/lipstick_ut_launchermodel.desktop");

    launcherModel->updatingStarted("somepackage", "Some Package",
                                   "/usr/share/pixmaps/example.png", DESKTOPFILE,
                                   "org.example.caller");

    auto item = launcherModel->packageInModel("somepackage");
    QVERIFY(item != NULL);
    QVERIFY(item->updatingProgress() == -1);
    QVERIFY(item->isTemporary());
    QVERIFY(launcherModel->temporaryItemToReplace() == item);

    QVERIFY(launcherModel->itemInModel(DESKTOPFILE) == item);

    QStringList added, modified, removed;
    added << DESKTOPFILE;
    launcherModel->onFilesUpdated(added, modified, removed);

    QVERIFY(launcherModel->itemInModel(DESKTOPFILE) == item);
    QVERIFY(!item->isTemporary());

    launcherModel->updatingFinished("somepackage", "org.example.caller");

    QVERIFY(launcherModel->itemInModel(DESKTOPFILE) == item);
    QVERIFY(!item->isUpdating());

    QVERIFY(launcherModel->packageInModel("somepackage") == NULL);
    QVERIFY(launcherModel->temporaryItemToReplace() == NULL);
}

void Ut_LauncherModel::testLaunchTimeout()
{
    LauncherItem item;

    // The default time is much longer than this test
    item.setIsLaunching(true);
    QTest::qWait(1500);
    QVERIFY(item.isLaunching());
    item.setIsLaunching(false);

    configuration.insert("/lipstick/launchTimeout", 1);
    item.setIsLaunching(true);
    QVERIFY(item.isLaunching());
    QTRY_VERIFY_WITH_TIMEOUT(!item.isLaunching(), 3000);
    configuration.clear();
}

void Ut_LauncherModel::testSandboxedExecFieldCodes_data()
{
    QTest::addColumn<QString>("exec");
    QTest::addColumn<QStringList>("arguments");
    QTest::addColumn<QStringList>("expected");

    const QString app("/usr/bin/lipstick-ut-app");
    QTest::newRow("no field codes") << app << QStringList() << QStringList { app };
    QTest::newRow("arguments appended") << app << QStringList { "a" } << QStringList { app, "a" };
    QTest::newRow("file list without files") << app + " %F" << QStringList() << QStringList { app };
    QTest::newRow("file list") << app + " %F" << QStringList { "a", "b" } << QStringList { app, "a", "b" };
    QTest::newRow("url list before option") << app + " %U --x" << QStringList() << QStringList { app, "--x" };
    QTest::newRow("file in option") << app + " --file=%f" << QStringList { "a" }
                                    << QStringList { app, "--file=a" };
    QTest::newRow("no icon") << app + " %i" << QStringList() << QStringList { app };
    QTest::newRow("percent") << app + " 100%%" << QStringList() << QStringList { app, "100%" };
    QTest::newRow("quoted") << app + " \"two words\"" << QStringList() << QStringList { app, "two words" };
}

void Ut_LauncherModel::testSandboxedExecFieldCodes()
{
    QFETCH(QString, exec);
    QFETCH(QStringList, arguments);
    QFETCH(QStringList, expected);

    // No booster socket: the launch goes straight to sailjail
    QTemporaryDir runtimeDir;
    qputenv("XDG_RUNTIME_DIR", runtimeDir.path().toLocal8Bit());
    desktopExec = exec;
    desktopSandboxed = true;

    LauncherItem item("/usr/share/applications/lipstick-ut-app.desktop");
    item.launchWithArguments(arguments);

    desktopExec.clear();
    desktopSandboxed = false;

    QCOMPARE(launchedProgram, QString("/usr/bin/sailjail"));
    QCOMPARE(launchedArguments, QStringList({ "-p", "lipstick-ut-app.desktop", "--" }) + expected);
}

void Ut_LauncherModel::testSandboxedExecInPath_data()
{
    QTest::addColumn<QString>("exec");
    QTest::addColumn<QString>("binary");
    QTest::addColumn<QStringList>("arguments");

    QTest::newRow("name only") << "lipstick-ut-app" << "lipstick-ut-app" << QStringList();
    QTest::newRow("name with argument") << "lipstick-ut-qml harbour-app" << "lipstick-ut-qml"
                                        << QStringList { "harbour-app" };
}

void Ut_LauncherModel::testSandboxedExecInPath()
{
    QFETCH(QString, exec);
    QFETCH(QString, binary);
    QFETCH(QStringList, arguments);

    // sailjail refuses a program without an absolute path: Exec=NAME is looked up in PATH
    QTemporaryDir binDir;
    QFile file(binDir.filePath(binary));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();
    QVERIFY(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    const QByteArray path = qgetenv("PATH");
    qputenv("PATH", binDir.path().toLocal8Bit() + ':' + path);

    QTemporaryDir runtimeDir;
    qputenv("XDG_RUNTIME_DIR", runtimeDir.path().toLocal8Bit());
    desktopExec = exec;
    desktopSandboxed = true;

    LauncherItem item("/usr/share/applications/lipstick-ut-app.desktop");
    item.launchWithArguments(QStringList());

    qputenv("PATH", path);
    desktopExec.clear();
    desktopSandboxed = false;

    QCOMPARE(launchedProgram, QString("/usr/bin/sailjail"));
    QCOMPARE(launchedArguments, QStringList({ "-p", "lipstick-ut-app.desktop", "--", file.fileName() })
             + arguments);
}

QTEST_MAIN(Ut_LauncherModel)
