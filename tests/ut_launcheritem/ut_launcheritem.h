#ifndef UT_LAUNCHERITEM_H
#define UT_LAUNCHERITEM_H

#include <QObject>

class Ut_LauncherItem : public QObject
{
    Q_OBJECT

private slots:
    void checkLaunch_data();
    void checkLaunch();
    void windowMatchesApp_data();
    void windowMatchesApp();
};

#endif
