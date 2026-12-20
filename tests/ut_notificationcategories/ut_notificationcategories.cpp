/***************************************************************************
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

#include <QtTest/QtTest>

#include "categorydefinitionstore.h"

// Checks the category files that lipstick installs
class Ut_NotificationCategories : public QObject
{
    Q_OBJECT

private slots:
    void testCategory_data();
    void testCategory();
};

void Ut_NotificationCategories::testCategory_data()
{
    QTest::addColumn<QString>("category");
    QTest::addColumn<QString>("key");
    QTest::addColumn<QString>("value");

    const QString reminder = QStringLiteral("x-nemo.calendar.reminder");
    QTest::newRow("calendar reminder sound") << reminder << QStringLiteral("x-nemo-feedback")
                                             << QStringLiteral("calendar");
    QTest::newRow("calendar reminder wakes the screen") << reminder << QStringLiteral("x-nemo-display-on")
                                                        << QStringLiteral("true");
    QTest::newRow("battery") << QStringLiteral("x-nemo.battery") << QStringLiteral("x-nemo-feedback")
                             << QStringLiteral("charging_started");
}

void Ut_NotificationCategories::testCategory()
{
    QFETCH(QString, category);
    QFETCH(QString, key);
    QFETCH(QString, value);

    CategoryDefinitionStore store(QStringLiteral(CATEGORIES_DIR));
    QVERIFY(store.categoryDefinitionExists(category));
    QCOMPARE(store.value(category, key), value);
}

QTEST_GUILESS_MAIN(Ut_NotificationCategories)
#include "ut_notificationcategories.moc"
