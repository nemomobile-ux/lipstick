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

#ifndef LIPSTICKXDGACTIVATION_H
#define LIPSTICKXDGACTIVATION_H

#include <QElapsedTimer>
#include <QHash>
#include <QPointer>
#include <QString>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandSurface>

#include "qwayland-server-xdg-activation-v1.h"

// xdg_activation_v1: a client brings a window to the front with a token, for example the app that a link opens.
// Focus stealing prevention as in KWin: only a token that a client asked for while it had the keyboard focus can
// activate a window. A token works once and for 30 seconds, like in wlroots.
class XdgActivationManager
    : public QWaylandCompositorExtensionTemplate<XdgActivationManager>
    , public QtWaylandServer::xdg_activation_v1
{
    Q_OBJECT
public:
    explicit XdgActivationManager(QWaylandCompositor *compositor);

    void initialize() override;
    static const wl_interface *interface();

    QString newToken(bool canActivate);
    // Removes the token; true when it may activate a window
    bool useToken(const QString &token);
    bool clientHasKeyboardFocus(wl_client *client) const;

signals:
    void activationRequested(QWaylandSurface *surface);

protected:
    void xdg_activation_v1_destroy(Resource *resource) override;
    void xdg_activation_v1_get_activation_token(Resource *resource, uint32_t id) override;
    void xdg_activation_v1_activate(Resource *resource, const QString &token, struct ::wl_resource *surface) override;

private:
    struct Token {
        bool canActivate;
        QElapsedTimer age;
    };
    QHash<QString, Token> m_tokens;
};

class XdgActivationToken : public QtWaylandServer::xdg_activation_token_v1
{
public:
    XdgActivationToken(XdgActivationManager *manager, wl_client *client, uint32_t id);

protected:
    void xdg_activation_token_v1_destroy_resource(Resource *resource) override;
    void xdg_activation_token_v1_set_serial(Resource *resource, uint32_t serial, struct ::wl_resource *seat) override;
    void xdg_activation_token_v1_set_app_id(Resource *resource, const QString &app_id) override;
    void xdg_activation_token_v1_set_surface(Resource *resource, struct ::wl_resource *surface) override;
    void xdg_activation_token_v1_commit(Resource *resource) override;
    void xdg_activation_token_v1_destroy(Resource *resource) override;

private:
    bool checkNotCommitted(Resource *resource);

    QPointer<XdgActivationManager> m_manager;
    bool m_committed;
};

#endif
