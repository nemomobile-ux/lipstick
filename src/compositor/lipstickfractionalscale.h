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

#ifndef LIPSTICKFRACTIONALSCALE_H
#define LIPSTICKFRACTIONALSCALE_H

#include <QList>
#include <QPointer>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandSurface>

#include "qwayland-server-fractional-scale-v1.h"

class QWaylandOutput;
class FractionalScale;

// wp_fractional_scale_manager_v1: tells each surface the scale of the output. The scale is an integer for now
// (QWaylandOutput::scaleFactor()); clients draw with it and set the logical size with wp_viewporter.
class FractionalScaleManager
    : public QWaylandCompositorExtensionTemplate<FractionalScaleManager>
    , public QtWaylandServer::wp_fractional_scale_manager_v1
{
    Q_OBJECT
public:
    FractionalScaleManager(QWaylandCompositor *compositor, QWaylandOutput *output);

    void initialize() override;
    static const wl_interface *interface();

    // The scale in the protocol's unit: 1/120
    int preferredScale() const;

protected:
    void wp_fractional_scale_manager_v1_destroy(Resource *resource) override;
    void wp_fractional_scale_manager_v1_get_fractional_scale(Resource *resource, uint32_t id,
                                                             ::wl_resource *surface) override;

private:
    friend class FractionalScale;
    void sendPreferredScale();

    QPointer<QWaylandOutput> m_output;
    QList<FractionalScale *> m_scales;
};

class FractionalScale : public QtWaylandServer::wp_fractional_scale_v1
{
public:
    FractionalScale(FractionalScaleManager *manager, QWaylandSurface *surface, wl_client *client, uint32_t id);
    ~FractionalScale();

    QWaylandSurface *surface() const;

protected:
    void wp_fractional_scale_v1_destroy_resource(Resource *resource) override;
    void wp_fractional_scale_v1_destroy(Resource *resource) override;

private:
    QPointer<FractionalScaleManager> m_manager;
    QPointer<QWaylandSurface> m_surface;
};

#endif
