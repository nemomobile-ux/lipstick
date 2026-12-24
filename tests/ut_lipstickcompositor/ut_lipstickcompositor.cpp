/***************************************************************************
**
** Copyright (c) 2013 - 2023 Jolla Ltd.
** Copyright (c) 2019 - 2020 Open Mobile Platform LLC.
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
#include <QTemporaryFile>
#include <QClipboard>
#include <QQuickItem>
#include <QGuiApplication>
#include <QThread>
#include <QWaylandOutput>
#include <QWaylandViewporter>
#include <wayland-client.h>
#include <cstring>
#include <functional>

#include "homeapplication.h"
#include "lipstickcompositor.h"
#include "lipstickcompositorwindow.h"
#include "touchscreen/touchscreen.h"
#include "ut_lipstickcompositor.h"
#include "displaystate_stub.h"
#include "mdconfitem_stub.h"
#include "lipsticktest.h"
#include "lipstickfractionalscale.h"
#include "lipstickxdgactivation.h"

LipstickCompositorWindow *gTestWindow = nullptr;
LipstickCompositorWindow *gGhostWindow = nullptr;
TouchScreen *gTouchScreen = nullptr;

// The HomeApplication stub (../stubs/homeapplication.cpp) only implements the
// constructor and event(), so the remaining methods that dereference the
// uninitialized private members must be replaced in this translation unit
// (definitions in the executable preempt the ones from liblipstick-qt6.so).
HomeApplication::~HomeApplication()
{
}

HomeApplication *HomeApplication::instance()
{
    return qobject_cast<HomeApplication *>(qApp);
}

TouchScreen *HomeApplication::touchScreen() const
{
    return gTouchScreen;
}

void HomeApplication::setDisplayOff()
{
}

namespace {

// Drives the display state of the real TouchScreen through the stubbed
// DeviceState::DisplayStateMonitor, same mechanism as in ut_screenlock.
void setDisplayState(TouchScreen::DisplayState state)
{
    emit gDisplayStateMonitorStub->displayState->displayStateChanged(
        static_cast<DeviceState::DisplayStateMonitor::DisplayState>(state));
}

} // namespace

void Ut_LipstickCompositor::initTestCase()
{
    // Stub out MDConfItem — the orientationLock item then returns "dynamic"
    // and never touches dconf.
    gMDConfItemStub->stubSetReturnValue("value", QVariant("dynamic"));

    // Real TouchScreen with a stubbed DisplayStateMonitor backend.
    gTouchScreen = new TouchScreen;

    // Create the compositor.  Connections to MCE, timed, logind and the
    // orientation sensor fail gracefully in the test environment (they
    // only produce warnings).
    compositor = new LipstickCompositor();
    QVERIFY(LipstickCompositor::instance() == compositor);

    // A mapped window (id 1) and an unmapped "ghost" window (id 2),
    // registered directly in the compositor's bookkeeping tables.
    gTestWindow = new LipstickCompositorWindow(1, QString(), nullptr);
    compositor->m_windows.insert(1, gTestWindow);
    compositor->m_mappedSurfaces.insert(1, gTestWindow);
    gTestWindow->m_mapped = true;

    gGhostWindow = new LipstickCompositorWindow(2, QString(), nullptr);
    compositor->m_windows.insert(2, gGhostWindow);

    compositor->m_totalWindowCount = 2;
}

void Ut_LipstickCompositor::cleanupTestCase()
{
    // Deleting a LipstickCompositorWindow calls windowDestroyed() on the
    // live compositor, which removes it from the bookkeeping tables.
    delete gGhostWindow;
    gGhostWindow = nullptr;
    delete gTestWindow;
    gTestWindow = nullptr;

    delete compositor;
    compositor = nullptr;

    delete gTouchScreen;
    gTouchScreen = nullptr;

    gDisplayStateMonitorStub->stubReset();
    gMDConfItemStub->stubReset();
}

void Ut_LipstickCompositor::init()
{
    // Reset state before each test.
    compositor->m_homeActive = true;
    compositor->m_topmostWindowId = 0;
    compositor->m_topmostWindowProcessId = 0;
    compositor->m_topmostWindowPolicyApplicationId = QString();
    compositor->m_synthesizeBackEvent = true;
    compositor->m_topmostWindowOrientation = Qt::PrimaryOrientation;
    compositor->m_screenOrientation = Qt::PrimaryOrientation;
    compositor->m_sessionActive = false;

    // Restore the window tables that previous tests may have modified.
    compositor->m_windows.insert(1, gTestWindow);
    compositor->m_windows.insert(2, gGhostWindow);
    compositor->m_mappedSurfaces.insert(1, gTestWindow);
    compositor->m_mappedSurfaces.remove(2);
    gTestWindow->m_mapped = true;
    gGhostWindow->m_mapped = false;
    compositor->m_totalWindowCount = 2;

    setDisplayState(TouchScreen::DisplayOn);
}

void Ut_LipstickCompositor::cleanup()
{
}

void Ut_LipstickCompositor::testInstanceAndDefaults()
{
    QVERIFY(LipstickCompositor::instance() == compositor);

    QCOMPARE(compositor->windowCount(), 1); // only gTestWindow is mapped
    QCOMPARE(compositor->ghostWindowCount(), 1); // gGhostWindow is not mapped
    QCOMPARE(compositor->homeActive(), true);
    QCOMPARE(compositor->topmostWindowId(), 0);
    QCOMPARE(compositor->synthesizeBackEvent(), true);
}

void Ut_LipstickCompositor::testSetHomeActive()
{
    QCOMPARE(compositor->homeActive(), true);

    QSignalSpy spy(compositor, &LipstickCompositor::homeActiveChanged);
    compositor->setHomeActive(false);
    QCOMPARE(compositor->homeActive(), false);
    QCOMPARE(spy.size(), 1);

    // Setting the same value should not emit the signal.
    spy.clear();
    compositor->setHomeActive(false);
    QCOMPARE(spy.count(), 0);

    compositor->setHomeActive(true);
    QCOMPARE(compositor->homeActive(), true);
    QCOMPARE(spy.size(), 1);
}

void Ut_LipstickCompositor::testWindowCountAndGhostWindowCount()
{
    QCOMPARE(compositor->windowCount(), 1);
    QCOMPARE(compositor->ghostWindowCount(), 1);

    // Add a third mapped window.
    LipstickCompositorWindow *win3 = new LipstickCompositorWindow(3, QString(), nullptr);
    compositor->m_windows.insert(3, win3);
    compositor->m_mappedSurfaces.insert(3, win3);
    compositor->m_totalWindowCount = 3;
    win3->m_mapped = true;

    QCOMPARE(compositor->windowCount(), 2); // gTestWindow + win3
    QCOMPARE(compositor->ghostWindowCount(), 1); // gGhostWindow

    // Unmap gTestWindow.
    compositor->m_mappedSurfaces.remove(1);
    gTestWindow->m_mapped = false;

    QCOMPARE(compositor->windowCount(), 1); // only win3
    QCOMPARE(compositor->ghostWindowCount(), 2); // total 3 - mapped 1

    // Deleting win3 routes through windowDestroyed(): it is removed from
    // m_windows and unmapped.  m_totalWindowCount is only decremented by
    // windowObjectDestroyed(), which is not connected for manual windows.
    delete win3;
    QCOMPARE(compositor->windowCount(), 0);
    QCOMPARE(compositor->ghostWindowCount(), 3); // total 3 - mapped 0
    QVERIFY(compositor->windowForId(3) == nullptr);
}

void Ut_LipstickCompositor::testUnmappedWindowCanMapAgain()
{
    // A client that hides a window and shows it again (the Maliit keyboard) unmaps and maps the same surface.
    // surfaceMapped() returns early for a window that is still marked as mapped, so unmapping must clear the mark.
    QSignalSpy spy(compositor, qOverload<QObject *>(&LipstickCompositor::windowRemoved));
    compositor->surfaceUnmapped(gTestWindow);
    QCOMPARE(spy.size(), 1);
    QCOMPARE(gTestWindow->m_mapped, false);
    QCOMPARE(compositor->windowCount(), 0);
}

void Ut_LipstickCompositor::testWindowForId()
{
    QObject *w = compositor->windowForId(1);
    QVERIFY(w != nullptr);
    QCOMPARE(qobject_cast<LipstickCompositorWindow *>(w), gTestWindow);

    // Non-existent window.
    QVERIFY(compositor->windowForId(999) == nullptr);

    // Ghost window exists in m_windows even though it is not mapped.
    QObject *gw = compositor->windowForId(2);
    QVERIFY(gw != nullptr);
    QCOMPARE(qobject_cast<LipstickCompositorWindow *>(gw), gGhostWindow);
}

void Ut_LipstickCompositor::testSurfaceForId()
{
    // surfaceForId delegates to window->surface().  Our test windows are
    // constructed without a surface, so it returns 0 for them, as well as
    // for unknown ids.
    QVERIFY(compositor->surfaceForId(1) == nullptr);
    QVERIFY(compositor->surfaceForId(999) == nullptr);
}

void Ut_LipstickCompositor::testSetTopmostWindowId()
{
    QCOMPARE(compositor->topmostWindowId(), 0);

    QSignalSpy spy(compositor, &LipstickCompositor::topmostWindowIdChanged);
    compositor->setTopmostWindowId(1);
    QCOMPARE(compositor->topmostWindowId(), 1);
    QCOMPARE(spy.size(), 1);

    // Setting the same value should not emit.
    spy.clear();
    compositor->setTopmostWindowId(1);
    QCOMPARE(spy.count(), 0);
}

void Ut_LipstickCompositor::testTopmostWindowProcessAndPolicyApplicationId()
{
    compositor->m_topmostWindowProcessId = 0;
    compositor->m_topmostWindowPolicyApplicationId = QString();

    QSignalSpy pidSpy(compositor, &LipstickCompositor::privateTopmostWindowProcessIdChanged);
    QSignalSpy appSpy(compositor, &LipstickCompositor::privateTopmostWindowPolicyApplicationIdChanged);

    // gTestWindow has processId 0 and an empty policyApplicationId.
    // The pid does not change (0 -> 0), so no pid signal; the policy
    // application id becomes "none".
    compositor->setTopmostWindowId(1);
    QCOMPARE(compositor->privateTopmostWindowProcessId(), 0);
    QCOMPARE(compositor->privateTopmostWindowPolicyApplicationId(), QString("none"));
    QCOMPARE(pidSpy.count(), 0);
    QCOMPARE(appSpy.count(), 1);

    // A non-existent window yields pid -1; policy id stays "none".
    compositor->setTopmostWindowId(999);
    QCOMPARE(compositor->privateTopmostWindowProcessId(), -1);
    QCOMPARE(pidSpy.count(), 1);
    QCOMPARE(appSpy.count(), 1);
}

void Ut_LipstickCompositor::testSetTopmostWindowOrientation()
{
    QCOMPARE(compositor->topmostWindowOrientation(), Qt::PrimaryOrientation);

    QSignalSpy spy(compositor, &LipstickCompositor::topmostWindowOrientationChanged);
    compositor->setTopmostWindowOrientation(Qt::LandscapeOrientation);
    QCOMPARE(compositor->topmostWindowOrientation(), Qt::LandscapeOrientation);
    QCOMPARE(spy.size(), 1);

    // Setting the same value should not emit.
    spy.clear();
    compositor->setTopmostWindowOrientation(Qt::LandscapeOrientation);
    QCOMPARE(spy.count(), 0);
}

void Ut_LipstickCompositor::testSetScreenOrientation()
{
    QCOMPARE(compositor->screenOrientation(), Qt::PrimaryOrientation);

    QSignalSpy spy(compositor, &LipstickCompositor::screenOrientationChanged);
    compositor->setScreenOrientation(Qt::LandscapeOrientation);
    QCOMPARE(compositor->screenOrientation(), Qt::LandscapeOrientation);
    QCOMPARE(spy.size(), 1);

    // Setting the same value should not emit.
    spy.clear();
    compositor->setScreenOrientation(Qt::LandscapeOrientation);
    QCOMPARE(spy.count(), 0);
}

void Ut_LipstickCompositor::testScreenOrientationWithoutPhysicalSize()
{
    // A landscape panel with an unknown physical size: landscape is its normal transform, portrait is rotated.
    QWaylandOutputMode mode(QSize(1280, 800), 60000);
    compositor->m_output->addMode(mode, true);
    compositor->m_output->setCurrentMode(mode);
    compositor->m_output->setPhysicalSize(QSize());

    compositor->setScreenOrientation(Qt::LandscapeOrientation);
    QCOMPARE(compositor->m_output->transform(), QWaylandOutput::TransformNormal);
    compositor->setScreenOrientation(Qt::PortraitOrientation);
    QCOMPARE(compositor->m_output->transform(), QWaylandOutput::Transform90);
}

void Ut_LipstickCompositor::testWindowContentRotation()
{
    QQuickItem screen;
    LipstickCompositorWindow window(10, "", nullptr);
    window.setParentItem(&screen);
    window.setSize(QSizeF(720, 1440));
    QCOMPARE(window.contentOrientation(), Qt::PrimaryOrientation);
    QCOMPARE(window.rotatedSize(QSize(720, 1440)), QSize(720, 1440));

    QSignalSpy spy(&window, &LipstickCompositorWindow::contentRotationChanged);
    window.setContentRotation(90);
    QCOMPARE(spy.size(), 1);
    QCOMPARE(window.rotatedSize(QSize(720, 1440)), QSize(1440, 720));

    // The client draws its first buffer in the new shape: the window covers the portrait screen again.
    window.setSize(QSizeF(1440, 720));
    QCOMPARE(window.mapRectToItem(&screen, window.boundingRect()), QRectF(0, 0, 720, 1440));
    // The top left corner of the content is at the top right of the screen, as for the home screen. Touch points
    // take the opposite way.
    QCOMPARE(window.mapToItem(&screen, QPointF(0, 0)), QPointF(720, 0));
    QCOMPARE(window.mapFromItem(&screen, QPointF(720, 100)), QPointF(100, 0));

    window.setContentRotation(-90);
    QCOMPARE(window.contentRotation(), 270);
    QCOMPARE(window.mapToItem(&screen, QPointF(0, 0)), QPointF(0, 1440));

    // Not a quarter turn: ignored
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Not a multiple of 90"));
    window.setContentRotation(45);
    QCOMPARE(window.contentRotation(), 270);

    window.setContentRotation(0);
    window.setSize(QSizeF(720, 1440));
    QCOMPARE(window.mapToItem(&screen, QPointF(0, 0)), QPointF(0, 0));
    QCOMPARE(window.rotatedSize(QSize(720, 1440)), QSize(720, 1440));
}

void Ut_LipstickCompositor::testSetSynthesizeBackEvent()
{
    QCOMPARE(compositor->synthesizeBackEvent(), true);

    QSignalSpy spy(compositor, &LipstickCompositor::synthesizeBackEventChanged);
    compositor->setSynthesizeBackEvent(false);
    QCOMPARE(compositor->synthesizeBackEvent(), false);
    QCOMPARE(spy.size(), 1);

    // Setting the same value should not emit.
    spy.clear();
    compositor->setSynthesizeBackEvent(false);
    QCOMPARE(spy.count(), 0);
}

void Ut_LipstickCompositor::testReactOnDisplayStateChanges()
{
    QSignalSpy offSpy(compositor, &LipstickCompositor::displayOff);
    QSignalSpy onSpy(compositor, &LipstickCompositor::displayOn);
    QSignalSpy dimmedSpy(compositor, &LipstickCompositor::displayDimmedChanged);

    // On -> Dimmed: display stays on, but dimmed state changes.
    compositor->reactOnDisplayStateChanges(TouchScreen::DisplayOn,
                                           TouchScreen::DisplayDimmed);
    QCOMPARE(dimmedSpy.count(), 1);
    QCOMPARE(offSpy.count(), 0);
    QCOMPARE(onSpy.count(), 0);

    // Dimmed -> Off: display goes off and is no longer dimmed.
    compositor->reactOnDisplayStateChanges(TouchScreen::DisplayDimmed,
                                           TouchScreen::DisplayOff);
    QCOMPARE(offSpy.count(), 1);
    QCOMPARE(onSpy.count(), 0);
    QCOMPARE(dimmedSpy.count(), 2);

    // Off -> On: display comes on.
    compositor->reactOnDisplayStateChanges(TouchScreen::DisplayOff,
                                           TouchScreen::DisplayOn);
    QCOMPARE(onSpy.count(), 1);

    // On -> On: nothing is emitted.
    compositor->reactOnDisplayStateChanges(TouchScreen::DisplayOn,
                                           TouchScreen::DisplayOn);
    QCOMPARE(offSpy.count(), 1);
    QCOMPARE(onSpy.count(), 1);
    QCOMPARE(dimmedSpy.count(), 2);
}

void Ut_LipstickCompositor::testDisplayDimmedAndDisplayAmbient()
{
    setDisplayState(TouchScreen::DisplayOn);
    QVERIFY(!compositor->displayDimmed());
    QVERIFY(!compositor->displayAmbient());

    setDisplayState(TouchScreen::DisplayDimmed);
    QVERIFY(compositor->displayDimmed());
    QVERIFY(compositor->displayAmbient());

    setDisplayState(TouchScreen::DisplayOff);
    QVERIFY(!compositor->displayDimmed());
    QVERIFY(!compositor->displayAmbient());
}

void Ut_LipstickCompositor::testClipboard()
{
    QObject *cb = compositor->clipboard();
    QVERIFY(cb != nullptr);
    QCOMPARE(cb, static_cast<QObject *>(QGuiApplication::clipboard()));
}

void Ut_LipstickCompositor::testCloseClientForWindowIdWithoutSurface()
{
    // Unknown window id — no crash.
    compositor->closeClientForWindowId(999);

    // Known window without a surface — no crash.
    compositor->closeClientForWindowId(1);
}

void Ut_LipstickCompositor::testRespondSupportCheckForUnknownRequest()
{
    // respondSupportCheck for a request id that was never queued is a no-op.
    compositor->respondSupportCheck(9999, true);
}

void Ut_LipstickCompositor::testSetUpdatesEnabledNowCompletes()
{
    // topmostWindowId is 0, so windowForId(0) returns nullptr — disabling
    // updates must not crash even without a focused window.
    compositor->setUpdatesEnabledNow(false);

    // Enabling updates again shows the window and flips completed() to true.
    compositor->setUpdatesEnabledNow(true);
    QVERIFY(compositor->completed());
}

void Ut_LipstickCompositor::testEventWithoutBackSynthesis()
{
    // With back synthesis disabled a right button event falls through to
    // QObject::event(), which ignores mouse events.
    compositor->setSynthesizeBackEvent(false);

    QMouseEvent mousePress(QEvent::MouseButtonPress, QPointF(0, 0),
                           QPointF(0, 0), Qt::RightButton,
                           Qt::RightButton, Qt::NoModifier);
    QVERIFY(!compositor->event(&mousePress));
}

void Ut_LipstickCompositor::testOpenUrlWithoutHandlerUsesPortal()
{
    // A URL from a Wayland client (qt_windowmanager.open_url) that no home screen handles goes to the portal.
    QDBusConnection bus = QDBusConnection::sessionBus();
    QVERIFY2(bus.isConnected(), "the test needs a session bus (dbus-run-session)");
    FakeOpenUriPortal portal;
    QVERIFY(bus.registerService(QStringLiteral("org.freedesktop.portal.Desktop")));
    QVERIFY(bus.registerObject(QStringLiteral("/org/freedesktop/portal/desktop"), &portal,
                               QDBusConnection::ExportAllSlots));

    QVERIFY(compositor->openUrl(nullptr, QUrl(QStringLiteral("https://example.org/page?a=1"))));
    QTRY_COMPARE(portal.uris, QStringList(QStringLiteral("https://example.org/page?a=1")));
    // The app that opens the link gets an activation token, but a client without the keyboard focus cannot bring it
    // to the front with it
    QCOMPARE(portal.activationTokens.size(), 1);
    QVERIFY(!portal.activationTokens.at(0).isEmpty());
    QVERIFY(!compositor->m_xdgActivation->useToken(portal.activationTokens.at(0)));

    // A link in lipstick itself: the user tapped it, the app may come to the front
    QVERIFY(compositor->openUrl(QUrl(QStringLiteral("https://example.org/home"))));
    QTRY_COMPARE(portal.uris.size(), 2);
    QVERIFY(compositor->m_xdgActivation->useToken(portal.activationTokens.at(1)));

    bus.unregisterObject(QStringLiteral("/org/freedesktop/portal/desktop"));
    bus.unregisterService(QStringLiteral("org.freedesktop.portal.Desktop"));
}

void Ut_LipstickCompositor::testOpenLocalFileUsesPortalOpenFile()
{
    // The portal refuses file:// URLs in OpenURI ("Not handling file uri"), so a local file goes to OpenFile
    QDBusConnection bus = QDBusConnection::sessionBus();
    QVERIFY2(bus.isConnected(), "the test needs a session bus (dbus-run-session)");
    FakeOpenUriPortal portal;
    QVERIFY(bus.registerService(QStringLiteral("org.freedesktop.portal.Desktop")));
    QVERIFY(bus.registerObject(QStringLiteral("/org/freedesktop/portal/desktop"), &portal,
                               QDBusConnection::ExportAllSlots));
    QTemporaryFile file;
    QVERIFY(file.open());
    file.write("picture data");
    file.close();

    QVERIFY(compositor->openUrl(nullptr, QUrl::fromLocalFile(file.fileName())));
    QTRY_COMPARE(portal.files, QStringList(QStringLiteral("picture data")));
    QCOMPARE(portal.uris, QStringList());
    // The app that opens the file gets an activation token, as with OpenURI
    QCOMPARE(portal.activationTokens.size(), 1);
    QVERIFY(!portal.activationTokens.at(0).isEmpty());
    QVERIFY(!compositor->m_xdgActivation->useToken(portal.activationTokens.at(0)));

    QVERIFY(compositor->openUrl(QUrl::fromLocalFile(file.fileName())));
    QTRY_COMPARE(portal.files.size(), 2);
    QVERIFY(compositor->m_xdgActivation->useToken(portal.activationTokens.at(1)));

    bus.unregisterObject(QStringLiteral("/org/freedesktop/portal/desktop"));
    bus.unregisterService(QStringLiteral("org.freedesktop.portal.Desktop"));
}

void Ut_LipstickCompositor::testOpenUrlWithHandlerEmitsSignal()
{
    // A home screen that connects openUrlRequested (as Sailfish does) gets the URL instead of the portal.
    QDBusConnection bus = QDBusConnection::sessionBus();
    QVERIFY2(bus.isConnected(), "the test needs a session bus (dbus-run-session)");
    FakeOpenUriPortal portal;
    QVERIFY(bus.registerService(QStringLiteral("org.freedesktop.portal.Desktop")));
    QVERIFY(bus.registerObject(QStringLiteral("/org/freedesktop/portal/desktop"), &portal,
                               QDBusConnection::ExportAllSlots));
    QSignalSpy spy(compositor, &LipstickCompositor::openUrlRequested);

    QVERIFY(compositor->openUrl(QUrl(QStringLiteral("mailto:someone@example.org"))));
    QCOMPARE(spy.size(), 1);
    QCOMPARE(spy.at(0).at(0).toUrl(), QUrl(QStringLiteral("mailto:someone@example.org")));
    QTest::qWait(200);
    QVERIFY(portal.uris.isEmpty());

    bus.unregisterObject(QStringLiteral("/org/freedesktop/portal/desktop"));
    bus.unregisterService(QStringLiteral("org.freedesktop.portal.Desktop"));
}

void Ut_LipstickCompositor::testDefaultOutputScale()
{
    QCOMPARE(LipstickCompositor::defaultOutputScale(268), 2); // PinePhone
    QCOMPARE(LipstickCompositor::defaultOutputScale(192), 2);
    QCOMPARE(LipstickCompositor::defaultOutputScale(141), 1); // 13" full HD laptop
    QCOMPARE(LipstickCompositor::defaultOutputScale(0), 1); // unknown size
}

void Ut_LipstickCompositor::testOutputScaleFromDconf()
{
    QWaylandOutputMode mode(QSize(720, 1440), 60000);
    compositor->m_output->addMode(mode, true);
    compositor->m_output->setCurrentMode(mode);
    // Without the key (the stub returns a string): the default for the screen of the test, 1
    QCOMPARE(compositor->m_output->scaleFactor(), 1);
    QCOMPARE(compositor->clientSize(QSize(720, 1440)), QSize(720, 1440));

    gMDConfItemStub->stubSetReturnValue("value", QVariant(2));
    compositor->updateOutputScale();
    QCOMPARE(compositor->m_output->scaleFactor(), 2);
    QCOMPARE(compositor->clientSize(QSize(720, 1440)), QSize(360, 720));

    gMDConfItemStub->stubSetReturnValue("value", QVariant(0));
    compositor->updateOutputScale();
    QCOMPARE(compositor->m_output->scaleFactor(), 1);
    gMDConfItemStub->stubSetReturnValue("value", QVariant("dynamic"));
}

namespace {

// What a Wayland client sees of the compositor: the globals and the scale of the output
struct ClientView {
    bool viewporter = false;
    bool fractionalScaleManager = false;
    bool xdgActivation = false;
    int outputScale = 0;
    wl_output *output = nullptr;
};

void outputGeometry(void *, wl_output *, int32_t, int32_t, int32_t, int32_t, int32_t, const char *, const char *,
                    int32_t)
{
}

void outputMode(void *, wl_output *, uint32_t, int32_t, int32_t, int32_t)
{
}

void outputDone(void *, wl_output *)
{
}

void outputScale(void *data, wl_output *, int32_t factor)
{
    static_cast<ClientView *>(data)->outputScale = factor;
}

const wl_output_listener outputListener = { outputGeometry, outputMode, outputDone, outputScale, nullptr, nullptr };

void registryGlobal(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
{
    Q_UNUSED(version)
    ClientView *view = static_cast<ClientView *>(data);
    if (strcmp(interface, "wp_viewporter") == 0) {
        view->viewporter = true;
    } else if (strcmp(interface, "wp_fractional_scale_manager_v1") == 0) {
        view->fractionalScaleManager = true;
    } else if (strcmp(interface, "xdg_activation_v1") == 0) {
        view->xdgActivation = true;
    } else if (strcmp(interface, "wl_output") == 0 && !view->output) {
        view->output = static_cast<wl_output *>(wl_registry_bind(registry, name, &wl_output_interface, 2));
        wl_output_add_listener(view->output, &outputListener, view);
    }
}

void registryGlobalRemove(void *, wl_registry *, uint32_t)
{
}

const wl_registry_listener registryListener = { registryGlobal, registryGlobalRemove };

} // namespace

void Ut_LipstickCompositor::testClientSeesOutputScaleAndGlobals()
{
    QTemporaryDir runtimeDir;
    if (qEnvironmentVariableIsEmpty("XDG_RUNTIME_DIR")) {
        qputenv("XDG_RUNTIME_DIR", runtimeDir.path().toLocal8Bit());
    }
    const QByteArray socketName = "lipstick-ut-" + QByteArray::number(QCoreApplication::applicationPid());
    compositor->setSocketName(socketName);
    compositor->create();
    QVERIFY(compositor->isCreated());

    gMDConfItemStub->stubSetReturnValue("value", QVariant(2));
    compositor->updateOutputScale();
    gMDConfItemStub->stubSetReturnValue("value", QVariant("dynamic"));
    // The extensions add themselves from the event loop. QWaylandQuickCompositor makes the viewporter.
    QWaylandViewporter *viewporter = nullptr;
    FractionalScaleManager *fractionalScaleManager = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT(
        [&]() {
            for (QWaylandCompositorExtension *extension : compositor->extensions()) {
                if (!viewporter) {
                    viewporter = qobject_cast<QWaylandViewporter *>(extension);
                }
                if (!fractionalScaleManager) {
                    fractionalScaleManager = qobject_cast<FractionalScaleManager *>(extension);
                }
            }
            return viewporter && fractionalScaleManager;
        }(),
        2000);
    QCOMPARE(fractionalScaleManager->preferredScale(), 240);

    // The client blocks in roundtrips: it runs in a thread while this one serves it.
    ClientView view;
    bool connected = false;
    QThread *client = QThread::create([&view, &connected, socketName]() {
        wl_display *display = wl_display_connect(socketName.constData());
        if (!display) {
            return;
        }
        connected = true;
        wl_registry *registry = wl_display_get_registry(display);
        wl_registry_add_listener(registry, &registryListener, &view);
        wl_display_roundtrip(display); // globals
        wl_display_roundtrip(display); // output events
        if (view.output) {
            wl_output_destroy(view.output);
        }
        wl_registry_destroy(registry);
        wl_display_disconnect(display);
    });
    client->start();
    QTRY_VERIFY(client->isFinished());
    delete client;

    QVERIFY(connected);
    QVERIFY2(view.viewporter, "the client sees no wp_viewporter");
    QVERIFY2(view.fractionalScaleManager, "the client sees no wp_fractional_scale_manager_v1");
    QVERIFY2(view.xdgActivation, "the client sees no xdg_activation_v1");
    QCOMPARE(view.outputScale, 2);
}

void Ut_LipstickCompositor::testXdgActivationTokens()
{
    XdgActivationManager activation(compositor);

    // A token of a client that had the keyboard focus works once
    const QString token = activation.newToken(true);
    QVERIFY(!token.isEmpty());
    QVERIFY(activation.useToken(token));
    QVERIFY(!activation.useToken(token));

    // A client without the focus gets a token, but it activates nothing
    QVERIFY(!activation.useToken(activation.newToken(false)));
    QVERIFY(!activation.useToken(QString()));
    QVERIFY(!activation.useToken("made-up-token"));

    // Each token is different
    QVERIFY(activation.newToken(true) != activation.newToken(true));

    // Nobody has the keyboard focus here
    QVERIFY(!activation.clientHasKeyboardFocus(nullptr));
}

void Ut_LipstickCompositor::testActivateServiceOwner()
{
    // The test process owns the service of the notification action
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString service = QStringLiteral("org.nemomobile.lipstick.UtActivation");
    QVERIFY(bus.registerService(service));

    const qint64 pid = QCoreApplication::applicationPid();
    std::function<LipstickCompositorWindow *(int, qint64)> addMappedWindow = [this](int id, qint64 windowPid) {
        LipstickCompositorWindow *window = new LipstickCompositorWindow(id, QString(), nullptr);
        window->m_processId = windowPid;
        window->m_mapped = true;
        compositor->m_windows.insert(id, window);
        compositor->m_mappedSurfaces.insert(id, window);
        return window;
    };
    LipstickCompositorWindow *older = addMappedWindow(3, pid);
    LipstickCompositorWindow *newer = addMappedWindow(4, pid);
    LipstickCompositorWindow *otherApp = addMappedWindow(5, pid + 1);

    QSignalSpy spy(compositor, &LipstickCompositor::windowRaised);
    compositor->activateServiceOwner(service);
    QCOMPARE(spy.size(), 1);
    QCOMPARE(spy.at(0).at(0).value<QObject *>(), newer);

    compositor->activateServiceOwner(QStringLiteral("org.nemomobile.lipstick.NoOwner"));
    QCOMPARE(spy.size(), 1);

    bus.unregisterService(service);
    delete older;
    delete newer;
    delete otherApp;
}

LIPSTICK_TEST_MAIN(Ut_LipstickCompositor)
