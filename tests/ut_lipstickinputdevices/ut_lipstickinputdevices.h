#ifndef UT_LIPSTICKINPUTDEVICES_H
#define UT_LIPSTICKINPUTDEVICES_H

#include <QObject>
#include <QTemporaryDir>

class Ut_LipstickInputDevices : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void keyboardToEveryResource();
    void touchToEveryResource();

private:
    QTemporaryDir m_runtimeDir;
};

#endif
