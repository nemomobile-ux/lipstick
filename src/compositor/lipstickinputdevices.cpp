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

LipstickKeyboard::LipstickKeyboard(QWaylandSeat *seat, QObject *parent)
    : QWaylandKeyboard(seat, parent)
{
}

// The wl_keyboard resources of the focused client that Qt does not send to
QList<wl_resource *> LipstickKeyboard::otherResources()
{
    QList<wl_resource *> handles;
    if (!focus())
        return handles;

    QWaylandKeyboardPrivate *d = QWaylandKeyboardPrivate::get(this);
    const QList<QtWaylandServer::wl_keyboard::Resource *> resources
            = d->resourceMap().values(focus()->waylandClient());
    for (QtWaylandServer::wl_keyboard::Resource *resource : resources)
        handles.append(resource->handle);
    // Without a focus client, Qt lost its resource of the client and sends to none of them
    if (focusClient() && !handles.isEmpty())
        handles.removeFirst();
    return handles;
}

void LipstickKeyboard::setFocus(QWaylandSurface *surface)
{
    QWaylandKeyboardPrivate *d = QWaylandKeyboardPrivate::get(this);
    QWaylandSurface *oldFocus = focus();
    if (oldFocus && oldFocus != surface) {
        const uint32_t serial = compositor()->nextSerial();
        const QList<wl_resource *> handles = otherResources();
        for (wl_resource *handle : handles)
            d->send_leave(handle, serial, oldFocus->resource());
    }

    QWaylandKeyboard::setFocus(surface);

    QWaylandSurface *newFocus = focus();
    if (newFocus && newFocus != oldFocus) {
        const uint32_t serial = compositor()->nextSerial();
        const QByteArray keys = QByteArray::fromRawData(reinterpret_cast<const char *>(d->keys.data()),
                                                        d->keys.size() * sizeof(uint32_t));
        const QList<wl_resource *> handles = otherResources();
        for (wl_resource *handle : handles) {
            d->send_modifiers(handle, serial, d->modsDepressed, d->modsLatched, d->modsLocked, d->group);
            d->send_enter(handle, serial, newFocus->resource(), keys);
        }
    }
}

void LipstickKeyboard::sendKeyModifiers(QWaylandClient *client, uint32_t serial)
{
    QWaylandKeyboardPrivate *d = QWaylandKeyboardPrivate::get(this);
    const QList<QtWaylandServer::wl_keyboard::Resource *> resources = d->resourceMap().values(client->client());
    for (QtWaylandServer::wl_keyboard::Resource *resource : resources)
        d->send_modifiers(resource->handle, serial, d->modsDepressed, d->modsLatched, d->modsLocked, d->group);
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
    const QList<wl_resource *> handles = otherResources();
    if (handles.isEmpty())
        return;

    // Qt sends the modifiers to its resource only. Send them before every key: the state is then right for the key.
    QWaylandKeyboardPrivate *d = QWaylandKeyboardPrivate::get(this);
    const uint32_t time = compositor()->currentTimeMsecs();
    // Wayland key codes are evdev codes; Qt's codes are XKB key codes, 8 more
    const uint32_t key = code - 8;
    for (wl_resource *handle : handles) {
        d->send_modifiers(handle, compositor()->nextSerial(), d->modsDepressed, d->modsLatched, d->modsLocked,
                          d->group);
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
