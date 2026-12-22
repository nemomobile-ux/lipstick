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

#ifndef LIPSTICKINPUTDEVICES_H
#define LIPSTICKINPUTDEVICES_H

#include <QList>
#include <QWaylandKeyboard>
#include <QWaylandTouch>

#include "lipstickglobal.h"

struct wl_resource;

// Qt 6.12 sends keyboard and touch events to one wl_keyboard and one wl_touch of a client only (QTBUG-132453).
// Firefox binds wl_seat twice (GTK and its own widget code), so GTK got no keys and no touch. These classes send
// the events to the other wl_keyboard and wl_touch resources of the client too. Remove them when Qt has the fix.

class LIPSTICK_EXPORT LipstickKeyboard : public QWaylandKeyboard
{
    Q_OBJECT

public:
    explicit LipstickKeyboard(QWaylandSeat *seat, QObject *parent = nullptr);

    void setFocus(QWaylandSurface *surface) override;
    void sendKeyModifiers(QWaylandClient *client, uint32_t serial) override;
    void sendKeyPressEvent(uint code) override;
    void sendKeyReleaseEvent(uint code) override;

private:
    QList<wl_resource *> otherResources();
    void sendKeyToOtherResources(uint code, uint32_t state);
};

class LIPSTICK_EXPORT LipstickTouch : public QWaylandTouch
{
    Q_OBJECT

public:
    explicit LipstickTouch(QWaylandSeat *seat, QObject *parent = nullptr);

    uint sendTouchPointEvent(QWaylandSurface *surface, int id, const QPointF &position,
                             Qt::TouchPointState state) override;
    void sendFrameEvent(QWaylandClient *client) override;
    void sendCancelEvent(QWaylandClient *client) override;

private:
    QList<wl_resource *> otherResources(QWaylandClient *client);
};

#endif // LIPSTICKINPUTDEVICES_H
