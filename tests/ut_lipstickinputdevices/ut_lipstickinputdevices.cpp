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

// Firefox binds wl_seat twice and creates two wl_keyboard and two wl_touch resources. Every one of them must get
// the focus, the keys and the touch points.

#include "ut_lipstickinputdevices.h"

#include <QElapsedTimer>
#include <QFile>
#include <QTest>
#include <QWaylandCompositor>
#include <QWaylandOutput>
#include <QWaylandSeat>
#include <QWaylandSurface>
#include <functional>
#include <poll.h>
#include <unistd.h>
#include <wayland-client.h>
#include <wayland-server-core.h>

#include "lipstickinputdevices.h"

static const char *SocketName = "lipstick-ut-input-devices";

class TestCompositor : public QWaylandCompositor
{
public:
    TestCompositor()
    {
        setSocketName(SocketName);
        connect(this, &QWaylandCompositor::surfaceCreated, this, [this](QWaylandSurface *surface) {
            surfaces.append(surface);
        });
    }

    QList<QWaylandSurface *> surfaces;

protected:
    QWaylandKeyboard *createKeyboardDevice(QWaylandSeat *seat) override
    {
        return new LipstickKeyboard(seat);
    }

    QWaylandTouch *createTouchDevice(QWaylandSeat *seat) override
    {
        return new LipstickTouch(seat);
    }
};

struct TestKeyboard
{
    wl_keyboard *keyboard = nullptr;
    wl_surface *enteredSurface = nullptr;
    uint32_t lastKey = 0;
    uint32_t lastState = 0;
    int modifierEvents = 0;
};

static void keyboardKeymap(void *, wl_keyboard *, uint32_t, int32_t fd, uint32_t)
{
    close(fd);
}

static void keyboardEnter(void *data, wl_keyboard *, uint32_t, wl_surface *surface, wl_array *)
{
    static_cast<TestKeyboard *>(data)->enteredSurface = surface;
}

static void keyboardLeave(void *data, wl_keyboard *, uint32_t, wl_surface *)
{
    static_cast<TestKeyboard *>(data)->enteredSurface = nullptr;
}

static void keyboardKey(void *data, wl_keyboard *, uint32_t, uint32_t, uint32_t key, uint32_t state)
{
    TestKeyboard *keyboard = static_cast<TestKeyboard *>(data);
    keyboard->lastKey = key;
    keyboard->lastState = state;
}

static void keyboardModifiers(void *data, wl_keyboard *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)
{
    static_cast<TestKeyboard *>(data)->modifierEvents++;
}

static void keyboardRepeatInfo(void *, wl_keyboard *, int32_t, int32_t)
{
}

static const wl_keyboard_listener keyboardListener = {
    keyboardKeymap, keyboardEnter, keyboardLeave, keyboardKey, keyboardModifiers, keyboardRepeatInfo
};

struct TestTouch
{
    wl_touch *touch = nullptr;
    wl_surface *downSurface = nullptr;
    int downs = 0;
    int motions = 0;
    int ups = 0;
    int frames = 0;
};

static void touchDown(void *data, wl_touch *, uint32_t, uint32_t, wl_surface *surface, int32_t, wl_fixed_t,
                      wl_fixed_t)
{
    TestTouch *touch = static_cast<TestTouch *>(data);
    touch->downSurface = surface;
    touch->downs++;
}

static void touchUp(void *data, wl_touch *, uint32_t, uint32_t, int32_t)
{
    static_cast<TestTouch *>(data)->ups++;
}

static void touchMotion(void *data, wl_touch *, uint32_t, int32_t, wl_fixed_t, wl_fixed_t)
{
    static_cast<TestTouch *>(data)->motions++;
}

static void touchFrame(void *data, wl_touch *)
{
    static_cast<TestTouch *>(data)->frames++;
}

static void touchCancel(void *, wl_touch *)
{
}

static void touchShape(void *, wl_touch *, int32_t, wl_fixed_t, wl_fixed_t)
{
}

static void touchOrientation(void *, wl_touch *, int32_t, wl_fixed_t)
{
}

static const wl_touch_listener touchListener = {
    touchDown, touchUp, touchMotion, touchFrame, touchCancel, touchShape, touchOrientation
};

class TestClient
{
public:
    TestClient()
    {
        display = wl_display_connect(SocketName);
        registry = wl_display_get_registry(display);
        wl_registry_add_listener(registry, &registryListener, this);
    }

    ~TestClient()
    {
        wl_display_disconnect(display);
    }

    // Sends the requests, lets the compositor handle them and reads the events. The compositor runs in this thread,
    // so a blocking wl_display_roundtrip() would never return.
    void dispatch(TestCompositor *compositor)
    {
        wl_display_flush(display);
        QCoreApplication::processEvents();
        wl_display_flush_clients(compositor->display());
        if (wl_display_prepare_read(display) == 0) {
            pollfd fd = { wl_display_get_fd(display), POLLIN, 0 };
            if (poll(&fd, 1, 0) > 0)
                wl_display_read_events(display);
            else
                wl_display_cancel_read(display);
        }
        wl_display_dispatch_pending(display);
    }

    bool waitFor(TestCompositor *compositor, const std::function<bool()> &condition)
    {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < 5000) {
            dispatch(compositor);
            if (condition())
                return true;
            QTest::qWait(10);
        }
        return false;
    }

    wl_display *display = nullptr;
    wl_registry *registry = nullptr;
    wl_compositor *compositor = nullptr;
    wl_seat *seat = nullptr;

private:
    static void global(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
    {
        TestClient *client = static_cast<TestClient *>(data);
        if (strcmp(interface, "wl_compositor") == 0) {
            client->compositor = static_cast<wl_compositor *>(
                    wl_registry_bind(registry, name, &wl_compositor_interface, 1));
        } else if (strcmp(interface, "wl_seat") == 0 && !client->seat) {
            client->seat = static_cast<wl_seat *>(wl_registry_bind(registry, name, &wl_seat_interface, version));
        }
    }

    static void globalRemove(void *, wl_registry *, uint32_t)
    {
    }

    static const wl_registry_listener registryListener;
};

const wl_registry_listener TestClient::registryListener = { TestClient::global, TestClient::globalRemove };

void Ut_LipstickInputDevices::initTestCase()
{
    // libwayland-server puts its socket there; CI containers do not set it
    if (qEnvironmentVariableIsEmpty("XDG_RUNTIME_DIR")) {
        QVERIFY(m_runtimeDir.isValid());
        qputenv("XDG_RUNTIME_DIR", QFile::encodeName(m_runtimeDir.path()));
    }
}

void Ut_LipstickInputDevices::keyboardToEveryResource()
{
    TestCompositor compositor;
    compositor.setDefaultOutput(new QWaylandOutput(&compositor, nullptr));
    compositor.create();
    QWaylandSeat *seat = compositor.defaultSeat();
    QVERIFY(qobject_cast<LipstickKeyboard *>(seat->keyboard()));

    TestClient client;
    QVERIFY(client.waitFor(&compositor, [&]() { return client.compositor && client.seat; }));
    TestKeyboard first;
    TestKeyboard second;
    first.keyboard = wl_seat_get_keyboard(client.seat);
    wl_keyboard_add_listener(first.keyboard, &keyboardListener, &first);
    second.keyboard = wl_seat_get_keyboard(client.seat);
    wl_keyboard_add_listener(second.keyboard, &keyboardListener, &second);
    wl_surface *surface = wl_compositor_create_surface(client.compositor);
    QVERIFY(client.waitFor(&compositor, [&]() { return compositor.surfaces.size() == 1; }));

    seat->setKeyboardFocus(compositor.surfaces.at(0));
    QVERIFY(client.waitFor(&compositor, [&]() {
        return first.enteredSurface == surface && second.enteredSurface == surface;
    }));

    // Qt key codes are XKB key codes, evdev + 8
    seat->keyboard()->sendKeyPressEvent(30 + 8);
    QVERIFY(client.waitFor(&compositor, [&]() {
        return first.lastKey == 30 && first.lastState == WL_KEYBOARD_KEY_STATE_PRESSED
                && second.lastKey == 30 && second.lastState == WL_KEYBOARD_KEY_STATE_PRESSED;
    }));
    QVERIFY(first.modifierEvents > 0);
    QVERIFY(second.modifierEvents > 0);

    seat->keyboard()->sendKeyReleaseEvent(30 + 8);
    QVERIFY(client.waitFor(&compositor, [&]() {
        return first.lastState == WL_KEYBOARD_KEY_STATE_RELEASED
                && second.lastState == WL_KEYBOARD_KEY_STATE_RELEASED;
    }));

    seat->setKeyboardFocus(nullptr);
    QVERIFY(client.waitFor(&compositor, [&]() { return !first.enteredSurface && !second.enteredSurface; }));

    wl_keyboard_destroy(first.keyboard);
    wl_keyboard_destroy(second.keyboard);
    wl_surface_destroy(surface);
}

void Ut_LipstickInputDevices::touchToEveryResource()
{
    TestCompositor compositor;
    compositor.setDefaultOutput(new QWaylandOutput(&compositor, nullptr));
    compositor.create();
    QWaylandSeat *seat = compositor.defaultSeat();
    QVERIFY(qobject_cast<LipstickTouch *>(seat->touch()));

    TestClient client;
    QVERIFY(client.waitFor(&compositor, [&]() { return client.compositor && client.seat; }));
    TestTouch first;
    TestTouch second;
    first.touch = wl_seat_get_touch(client.seat);
    wl_touch_add_listener(first.touch, &touchListener, &first);
    second.touch = wl_seat_get_touch(client.seat);
    wl_touch_add_listener(second.touch, &touchListener, &second);
    wl_surface *surface = wl_compositor_create_surface(client.compositor);
    QVERIFY(client.waitFor(&compositor, [&]() { return compositor.surfaces.size() == 1; }));
    QWaylandSurface *serverSurface = compositor.surfaces.at(0);

    seat->sendTouchPointPressed(serverSurface, 0, QPointF(10, 20));
    seat->sendTouchFrameEvent(serverSurface->client());
    QVERIFY(client.waitFor(&compositor, [&]() { return first.frames == 1 && second.frames == 1; }));
    QCOMPARE(first.downSurface, surface);
    QCOMPARE(second.downSurface, surface);

    seat->sendTouchPointMoved(serverSurface, 0, QPointF(30, 40));
    seat->sendTouchFrameEvent(serverSurface->client());
    QVERIFY(client.waitFor(&compositor, [&]() { return first.frames == 2 && second.frames == 2; }));
    QCOMPARE(first.motions, 1);
    QCOMPARE(second.motions, 1);

    seat->sendTouchPointReleased(serverSurface, 0, QPointF(30, 40));
    seat->sendTouchFrameEvent(serverSurface->client());
    QVERIFY(client.waitFor(&compositor, [&]() { return first.frames == 3 && second.frames == 3; }));
    QCOMPARE(first.ups, 1);
    QCOMPARE(second.ups, 1);

    wl_touch_destroy(first.touch);
    wl_touch_destroy(second.touch);
    wl_surface_destroy(surface);
}

QTEST_MAIN(Ut_LipstickInputDevices)
