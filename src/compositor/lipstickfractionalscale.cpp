/***************************************************************************
**
** Copyright (c) 2026 Jolla Mobile Ltd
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

#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandOutput>
#include <QtWaylandCompositor/QWaylandSurface>

#include "lipstickfractionalscale.h"

FractionalScaleManager::FractionalScaleManager(QWaylandCompositor *compositor, QWaylandOutput *output)
    : QWaylandCompositorExtensionTemplate<FractionalScaleManager>(compositor)
    , m_output(output)
{
    connect(output, &QWaylandOutput::scaleFactorChanged, this, &FractionalScaleManager::sendPreferredScale);
}

void FractionalScaleManager::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    QWaylandCompositor *compositor = static_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) {
        qWarning() << "Failed to find QWaylandCompositor when initializing FractionalScaleManager";
        return;
    }
    init(compositor->display(), 1);
}

const wl_interface *FractionalScaleManager::interface()
{
    return QtWaylandServer::wp_fractional_scale_manager_v1::interface();
}

int FractionalScaleManager::preferredScale() const
{
    const int scaleFactor = m_output ? m_output->scaleFactor() : 1;
    return scaleFactor * 120;
}

void FractionalScaleManager::sendPreferredScale()
{
    for (FractionalScale *scale : std::as_const(m_scales)) {
        scale->send_preferred_scale(preferredScale());
    }
}

void FractionalScaleManager::wp_fractional_scale_manager_v1_destroy(Resource *resource)
{
    // Fractional scale objects may outlive the manager
    wl_resource_destroy(resource->handle);
}

void FractionalScaleManager::wp_fractional_scale_manager_v1_get_fractional_scale(Resource *resource, uint32_t id,
                                                                                 ::wl_resource *surfaceResource)
{
    QWaylandSurface *surface = QWaylandSurface::fromResource(surfaceResource);
    if (!surface) {
        qWarning() << "Couldn't find surface for fractional scale";
        return;
    }
    for (FractionalScale *scale : std::as_const(m_scales)) {
        if (scale->surface() == surface) {
            wl_resource_post_error(resource->handle, error_fractional_scale_exists,
                                   "the surface already has a fractional_scale object");
            return;
        }
    }

    FractionalScale *scale = new FractionalScale(this, surface, resource->client(), id);
    m_scales.append(scale);
    scale->send_preferred_scale(preferredScale());
}

FractionalScale::FractionalScale(FractionalScaleManager *manager, QWaylandSurface *surface, wl_client *client,
                                 uint32_t id)
    : QtWaylandServer::wp_fractional_scale_v1(client, id, 1)
    , m_manager(manager)
    , m_surface(surface)
{
}

FractionalScale::~FractionalScale()
{
    if (m_manager) {
        m_manager->m_scales.removeOne(this);
    }
}

QWaylandSurface *FractionalScale::surface() const
{
    return m_surface;
}

void FractionalScale::wp_fractional_scale_v1_destroy_resource(Resource *resource)
{
    Q_UNUSED(resource)
    delete this;
}

void FractionalScale::wp_fractional_scale_v1_destroy(Resource *resource)
{
    wl_resource_destroy(resource->handle);
}
