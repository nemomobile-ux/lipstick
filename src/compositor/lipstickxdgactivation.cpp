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

#include <QUuid>
#include <QtWaylandCompositor/QWaylandClient>
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandSeat>

#include "lipstickxdgactivation.h"

static const qint64 TOKEN_LIFETIME_MS = 30000;

XdgActivationManager::XdgActivationManager(QWaylandCompositor *compositor)
    : QWaylandCompositorExtensionTemplate<XdgActivationManager>(compositor)
{
}

void XdgActivationManager::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    QWaylandCompositor *compositor = static_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) {
        qWarning() << "Failed to find QWaylandCompositor when initializing XdgActivationManager";
        return;
    }
    init(compositor->display(), 1);
}

const wl_interface *XdgActivationManager::interface()
{
    return QtWaylandServer::xdg_activation_v1::interface();
}

QString XdgActivationManager::newToken(bool canActivate)
{
    // Forget the tokens nobody used
    QHash<QString, Token>::iterator it = m_tokens.begin();
    while (it != m_tokens.end()) {
        if (it->age.hasExpired(TOKEN_LIFETIME_MS)) {
            it = m_tokens.erase(it);
        } else {
            ++it;
        }
    }

    const QString token = QUuid::createUuid().toString(QUuid::WithoutBraces);
    Token data;
    data.canActivate = canActivate;
    data.age.start();
    m_tokens.insert(token, data);
    return token;
}

bool XdgActivationManager::useToken(const QString &token)
{
    if (!m_tokens.contains(token)) {
        return false;
    }
    const Token data = m_tokens.take(token);
    return data.canActivate && !data.age.hasExpired(TOKEN_LIFETIME_MS);
}

bool XdgActivationManager::clientHasKeyboardFocus(wl_client *client) const
{
    QWaylandCompositor *compositor = static_cast<QWaylandCompositor *>(extensionContainer());
    QWaylandSeat *seat = compositor ? compositor->defaultSeat() : nullptr;
    QWaylandSurface *focus = seat ? seat->keyboardFocus() : nullptr;
    return focus && focus->client() && focus->client()->client() == client;
}

void XdgActivationManager::xdg_activation_v1_destroy(Resource *resource)
{
    // Token objects may outlive the manager
    wl_resource_destroy(resource->handle);
}

void XdgActivationManager::xdg_activation_v1_get_activation_token(Resource *resource, uint32_t id)
{
    new XdgActivationToken(this, resource->client(), id);
}

void XdgActivationManager::xdg_activation_v1_activate(Resource *resource, const QString &token,
                                                      struct ::wl_resource *surfaceResource)
{
    Q_UNUSED(resource)
    QWaylandSurface *surface = QWaylandSurface::fromResource(surfaceResource);
    if (!useToken(token)) {
        qDebug() << "Activation request without a valid token denied";
        return;
    }
    if (surface) {
        emit activationRequested(surface);
    }
}

XdgActivationToken::XdgActivationToken(XdgActivationManager *manager, wl_client *client, uint32_t id)
    : QtWaylandServer::xdg_activation_token_v1(client, id, 1)
    , m_manager(manager)
    , m_committed(false)
{
}

void XdgActivationToken::xdg_activation_token_v1_destroy_resource(Resource *resource)
{
    Q_UNUSED(resource)
    delete this;
}

bool XdgActivationToken::checkNotCommitted(Resource *resource)
{
    if (m_committed) {
        wl_resource_post_error(resource->handle, error_already_used, "the activation token was already used");
        return false;
    }
    return true;
}

// The serial, app id and surface give nothing that the keyboard focus does not tell already
void XdgActivationToken::xdg_activation_token_v1_set_serial(Resource *resource, uint32_t serial,
                                                            struct ::wl_resource *seat)
{
    Q_UNUSED(serial)
    Q_UNUSED(seat)
    checkNotCommitted(resource);
}

void XdgActivationToken::xdg_activation_token_v1_set_app_id(Resource *resource, const QString &app_id)
{
    Q_UNUSED(app_id)
    checkNotCommitted(resource);
}

void XdgActivationToken::xdg_activation_token_v1_set_surface(Resource *resource, struct ::wl_resource *surface)
{
    Q_UNUSED(surface)
    checkNotCommitted(resource);
}

void XdgActivationToken::xdg_activation_token_v1_commit(Resource *resource)
{
    if (!checkNotCommitted(resource)) {
        return;
    }
    m_committed = true;
    if (!m_manager) {
        send_done(resource->handle, QString());
        return;
    }
    // A token is always given, so that the client does not wait; it activates only when the client has the focus
    const bool canActivate = m_manager->clientHasKeyboardFocus(resource->client());
    send_done(resource->handle, m_manager->newToken(canActivate));
}

void XdgActivationToken::xdg_activation_token_v1_destroy(Resource *resource)
{
    wl_resource_destroy(resource->handle);
}
