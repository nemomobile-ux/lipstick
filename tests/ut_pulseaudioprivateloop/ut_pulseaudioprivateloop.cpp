#include <QtTest/QtTest>

#include "pulseaudioprivateloop.h"

class Ut_PulseAudioPrivateLoop : public QObject
{
    Q_OBJECT

private slots:
    void testScale();
    void testRoundTrip();
};

// The same scale as in pactl: 50 % is half of PA_VOLUME_NORM, not half of the amplitude
void Ut_PulseAudioPrivateLoop::testScale()
{
    QCOMPARE(PulseAudioPrivateLoop::fromPercent(0), pa_volume_t(PA_VOLUME_MUTED));
    QCOMPARE(PulseAudioPrivateLoop::fromPercent(50), pa_volume_t(PA_VOLUME_NORM / 2));
    QCOMPARE(PulseAudioPrivateLoop::fromPercent(100), pa_volume_t(PA_VOLUME_NORM));
}

// The value that was set has to come back unchanged, otherwise each step starts from a wrong volume
void Ut_PulseAudioPrivateLoop::testRoundTrip()
{
    for (int percent = 0; percent <= 100; ++percent) {
        pa_cvolume volume;
        pa_cvolume_set(&volume, 2, PulseAudioPrivateLoop::fromPercent(percent));
        QCOMPARE(PulseAudioPrivateLoop::toPercent(volume), percent);
    }
}

QTEST_MAIN(Ut_PulseAudioPrivateLoop)
#include "ut_pulseaudioprivateloop.moc"
