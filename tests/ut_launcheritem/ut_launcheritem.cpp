#include <QtTest/QtTest>

#include "launcheritem.h"

#include "ut_launcheritem.h"

Q_DECLARE_METATYPE(LauncherItem::LaunchCheck)

void Ut_LauncherItem::checkLaunch_data()
{
    QTest::addColumn<bool>("processRunning");
    QTest::addColumn<qint64>("msSinceLaunch");
    QTest::addColumn<qint64>("msSinceExit");
    QTest::addColumn<LauncherItem::LaunchCheck>("expected");

    QTest::newRow("running, just started") << true << qint64(500) << qint64(0) << LauncherItem::LaunchKeepWatching;
    QTest::newRow("running, slow start") << true << qint64(20000) << qint64(0) << LauncherItem::LaunchKeepWatching;
    QTest::newRow("running long without window") << true << qint64(30000) << qint64(0)
                                                  << LauncherItem::LaunchStopWatching;
    QTest::newRow("exited, grace period") << false << qint64(1000) << qint64(0) << LauncherItem::LaunchKeepWatching;
    QTest::newRow("exited, end of grace") << false << qint64(4000) << qint64(2999)
                                           << LauncherItem::LaunchKeepWatching;
    QTest::newRow("exited, no window after grace") << false << qint64(4000) << qint64(3000)
                                                    << LauncherItem::LaunchFailed;
    QTest::newRow("exited late, no window") << false << qint64(40000) << qint64(3000) << LauncherItem::LaunchFailed;
}

void Ut_LauncherItem::checkLaunch()
{
    QFETCH(bool, processRunning);
    QFETCH(qint64, msSinceLaunch);
    QFETCH(qint64, msSinceExit);
    QFETCH(LauncherItem::LaunchCheck, expected);

    QCOMPARE(LauncherItem::checkLaunch(processRunning, msSinceLaunch, msSinceExit), expected);
}

void Ut_LauncherItem::windowMatchesApp_data()
{
    QTest::addColumn<QString>("windowTitle");
    QTest::addColumn<QString>("windowAppId");
    QTest::addColumn<bool>("expected");

    // App: title "Calculator", desktop file id "glacier-calc.desktop", program "glacier-calc-bin"
    QTest::newRow("title") << "Calculator" << "" << true;
    QTest::newRow("app id = desktop file id") << "Other" << "glacier-calc" << true;
    QTest::newRow("app id = program") << "Other" << "glacier-calc-bin" << true;
    QTest::newRow("other app") << "Browser" << "glacier-browser" << false;
    QTest::newRow("no title, no app id") << "" << "" << false;
    QTest::newRow("app id with .desktop") << "Other" << "glacier-calc.desktop" << false;
}

void Ut_LauncherItem::windowMatchesApp()
{
    QFETCH(QString, windowTitle);
    QFETCH(QString, windowAppId);
    QFETCH(bool, expected);

    QCOMPARE(LauncherItem::windowMatchesApp(windowTitle, windowAppId, "Calculator", "glacier-calc.desktop",
                                            "glacier-calc-bin"),
             expected);
}

QTEST_GUILESS_MAIN(Ut_LauncherItem)
