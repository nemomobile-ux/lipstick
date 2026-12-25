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

#include "lipstickinputdevices.h"

#include <QWaylandClient>
#include <QWaylandCompositor>
#include <QWaylandSurface>
#include <QtWaylandCompositor/private/qwaylandkeyboard_p.h>
#include <QtWaylandCompositor/private/qwaylandtouch_p.h>

// Qt sends to the newest resource of the client: QMultiMap::value(). QMultiMap::values() lists the newest first.

struct KeyboardModifiers {
    uint32_t depressed = 0;
    uint32_t latched = 0;
    uint32_t locked = 0;
    uint32_t group = 0;
};

// QWaylandKeyboardPrivate keeps these fields private before Qt 6.12; the XKB state holds the same values.
static KeyboardModifiers keyboardModifiers(const QWaylandKeyboardPrivate *d)
{
    KeyboardModifiers modifiers;
#if QT_CONFIG(xkbcommon)
    if (xkb_state *state = d->xkbState()) {
        modifiers.depressed = xkb_state_serialize_mods(state, XKB_STATE_MODS_DEPRESSED);
        modifiers.latched = xkb_state_serialize_mods(state, XKB_STATE_MODS_LATCHED);
        modifiers.locked = xkb_state_serialize_mods(state, XKB_STATE_MODS_LOCKED);
        modifiers.group = xkb_state_serialize_layout(state, XKB_STATE_LAYOUT_EFFECTIVE);
    }
#else
    Q_UNUSED(d);
#endif
    return modifiers;
}

// The wl_keyboard resources of the focused client that Qt does not send to
static QList<QtWaylandServer::wl_keyboard::Resource *> otherKeyboardResources(QWaylandKeyboard *keyboard)
{
    QList<QtWaylandServer::wl_keyboard::Resource *> resources;
    if (!keyboard->focus())
        return resources;

    const QWaylandKeyboardPrivate *d = QWaylandKeyboardPrivate::get(keyboard);
    resources = d->resourceMap().values(keyboard->focus()->waylandClient());
    // Without a focus client, Qt lost its resource of the client and sends to none of them
    if (keyboard->focusClient() && !resources.isEmpty())
        resources.removeFirst();
    return resources;
}

static QList<wl_resource *> otherKeyboardHandles(QWaylandKeyboard *keyboard)
{
    QList<wl_resource *> handles;
    for (QtWaylandServer::wl_keyboard::Resource *resource : otherKeyboardResources(keyboard))
        handles.append(resource->handle);
    return handles;
}

LipstickKeyboard::LipstickKeyboard(QWaylandSeat *seat, QObject *parent)
    : QWaylandKeyboard(seat, parent)
{
}

void LipstickKeyboard::setFocus(QWaylandSurface *surface)
{
    QWaylandKeyboardPrivate *d = QWaylandKeyboardPrivate::get(this);
    QWaylandSurface *oldFocus = focus();
    if (oldFocus && oldFocus != surface) {
        const uint32_t serial = compositor()->nextSerial();
        for (wl_resource *handle : otherKeyboardHandles(this))
            d->send_leave(handle, serial, oldFocus->resource());
    }

    QWaylandKeyboard::setFocus(surface);

    QWaylandSurface *newFocus = focus();
    if (newFocus && newFocus != oldFocus) {
        // sendEnter sends the current modifiers and pressed keys, without accessing Qt private fields
        for (QtWaylandServer::wl_keyboard::Resource *resource : otherKeyboardResources(this))
            d->sendEnter(newFocus, resource);
    }
}

void LipstickKeyboard::sendKeyModifiers(QWaylandClient *client, uint32_t serial)
{
    QWaylandKeyboardPrivate *d = QWaylandKeyboardPrivate::get(this);
    const KeyboardModifiers modifiers = keyboardModifiers(d);
    const QList<QtWaylandServer::wl_keyboard::Resource *> resources = d->resourceMap().values(client->client());
    for (QtWaylandServer::wl_keyboard::Resource *resource : resources) {
        d->send_modifiers(resource->handle, serial, modifiers.depressed, modifiers.latched, modifiers.locked,
                          modifiers.group);
    }
}

void LipstickKeyboard::sendKeyPressEvent(uint code)
{
    QWaylandKeyboard::sendKeyPressEvent(code);
    sendKeyToOtherResources(code, WL_KEYBOARD_KEY_STATE_PRESSED);
}

void LipstickKeyboard::sendKeyReleaseEvent(uint code)
{
    QWaylandKeyboard::sendKeyReleaseEvent(code);
    sendKeyToOtherResources(code, WL_KEYBOARD_KEY_STATE_RELEASED);
}

void LipstickKeyboard::sendKeyToOtherResources(uint code, uint32_t state)
{
    const QList<wl_resource *> handles = otherKeyboardHandles(this);
    if (handles.isEmpty())
        return;

    // Qt sends the modifiers to its resource only. Send them before every key: the state is then right for the key.
    QWaylandKeyboardPrivate *d = QWaylandKeyboardPrivate::get(this);
    const KeyboardModifiers modifiers = keyboardModifiers(d);
    const uint32_t time = compositor()->currentTimeMsecs();
    // Wayland key codes are evdev codes; Qt's codes are XKB key codes, 8 more
    const uint32_t key = code - 8;
    for (wl_resource *handle : handles) {
        d->send_modifiers(handle, compositor()->nextSerial(), modifiers.depressed, modifiers.latched,
                          modifiers.locked, modifiers.group);
        d->send_key(handle, compositor()->nextSerial(), time, key, state);
    }
}

LipstickTouch::LipstickTouch(QWaylandSeat *seat, QObject *parent)
    : QWaylandTouch(seat, parent)
{
}

// The wl_touch resources of the client that Qt does not send to
QList<wl_resource *> LipstickTouch::otherResources(QWaylandClient *client)
{
    QList<wl_resource *> handles;
    if (!client)
        return handles;

    QWaylandTouchPrivate *d = static_cast<QWaylandTouchPrivate *>(QObjectPrivate::get(this));
    const QList<QtWaylandServer::wl_touch::Resource *> resources = d->resourceMap().values(client->client());
    for (QtWaylandServer::wl_touch::Resource *resource : resources)
        handles.append(resource->handle);
    if (!handles.isEmpty())
        handles.removeFirst();
    return handles;
}

uint LipstickTouch::sendTouchPointEvent(QWaylandSurface *surface, int id, const QPointF &position,
                                        Qt::TouchPointState state)
{
    const uint serial = QWaylandTouch::sendTouchPointEvent(surface, id, position, state);

    QWaylandTouchPrivate *d = static_cast<QWaylandTouchPrivate *>(QObjectPrivate::get(this));
    const uint32_t time = compositor()->currentTimeMsecs();
    const wl_fixed_t x = wl_fixed_from_double(position.x());
    const wl_fixed_t y = wl_fixed_from_double(position.y());
    const QList<wl_resource *> handles = otherResources(surface->client());
    for (wl_resource *handle : handles) {
        if (state == Qt::TouchPointPressed)
            d->send_down(handle, serial, time, surface->resource(), id, x, y);
        else if (state == Qt::TouchPointMoved)
            d->send_motion(handle, time, id, x, y);
        else if (state == Qt::TouchPointReleased)
            d->send_up(handle, serial, time, id);
    }
    return serial;
}

void LipstickTouch::sendFrameEvent(QWaylandClient *client)
{
    QWaylandTouch::sendFrameEvent(client);

    QWaylandTouchPrivate *d = static_cast<QWaylandTouchPrivate *>(QObjectPrivate::get(this));
    const QList<wl_resource *> handles = otherResources(client);
    for (wl_resource *handle : handles)
        d->send_frame(handle);
}

void LipstickTouch::sendCancelEvent(QWaylandClient *client)
{
    QWaylandTouch::sendCancelEvent(client);

    QWaylandTouchPrivate *d = static_cast<QWaylandTouchPrivate *>(QObjectPrivate::get(this));
    const QList<wl_resource *> handles = otherResources(client);
    for (wl_resource *handle : handles)
        d->send_cancel(handle);
}
