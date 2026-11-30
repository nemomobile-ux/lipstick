/***************************************************************************
**
** Copyright (c) 2013 Jolla Ltd.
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

#include "windowpixmapitem.h"
#include "lipstickcompositor.h"
#include "lipstickcompositorwindow.h"
#include "shaders/opaquesurfacetexturematerial.h"
#include "shaders/roundedclipmaterial.h"
#include "shaders/surfacenode.h"

#include <QQmlProperty>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
#include <QtMath>

SnapshotProgram *WindowPixmapItem::s_snapshotProgram = nullptr;

WindowPixmapItem::WindowPixmapItem()
    : m_item(0)
    , m_id(0)
    , m_opaque(false)
    , m_radius(0)
    , m_xOffset(0)
    , m_yOffset(0)
    , m_xScale(1)
    , m_yScale(1)
    , m_hasBuffer(false)
    , m_hasPixmap(false)
    , m_surfaceDestroyed(false)
    , m_haveSnapshot(false)
{
    setFlag(ItemHasContents, true);
    setEnabled(false);
}

WindowPixmapItem::~WindowPixmapItem()
{
    setWindowId(0);
}

int WindowPixmapItem::windowId() const
{
    return m_id;
}

void WindowPixmapItem::setWindowId(int id)
{
    if (m_id == id)
        return;

    QSize oldSize = windowSize();
    if (m_item) {
        disconnect(m_item.data(), &QObject::destroyed, this, &WindowPixmapItem::itemDestroyed);
        if(m_item->surface()) {
            disconnect(m_item->surface(), &QWaylandSurface::destinationSizeChanged, this, &WindowPixmapItem::handleWindowSizeChanged);
            disconnect(m_item->surface(), &QWaylandSurface::configure, this, &WindowPixmapItem::configure);
            disconnect(m_item->surface(), &QWaylandSurface::surfaceDestroyed, this, &WindowPixmapItem::surfaceDestroyed);
        }

        if (!m_surfaceDestroyed)
            m_item->imageRelease(this);
        m_item->setDelayRemove(false);
        m_item = nullptr;
    }

    m_surfaceDestroyed = false;
    m_hasBuffer = false;
    m_id = id;
    updateItem();
    emit windowIdChanged();

    if(windowSize() != oldSize) {
         emit windowSizeChanged();
    }
}

void WindowPixmapItem::surfaceDestroyed()
{
    if (m_surfaceDestroyed)
        return;
    m_surfaceDestroyed = true;
    m_hasBuffer = false;
    if (m_item) {
        m_item->imageRelease(this);
    }
    update();
}

bool WindowPixmapItem::hasPixmap() const
{
    return m_hasPixmap;
}

bool WindowPixmapItem::opaque() const
{
    return m_opaque;
}

void WindowPixmapItem::setOpaque(bool o)
{
    if (m_opaque == o)
        return;

    m_opaque = o;
    if (m_item) update();

    emit opaqueChanged();
}

qreal WindowPixmapItem::radius() const
{
    return m_radius;
}

void WindowPixmapItem::setRadius(qreal r)
{
    if (m_radius == r)
        return;

    m_radius = r;
    if (m_item) update();

    emit radiusChanged();
}

qreal WindowPixmapItem::xOffset() const
{
    return m_xOffset;
}

void WindowPixmapItem::setXOffset(qreal xOffset)
{
    if (m_xOffset == xOffset)
        return;

    m_xOffset = xOffset;
    if (m_item) update();

    emit xOffsetChanged();
}

qreal WindowPixmapItem::yOffset() const
{
    return m_yOffset;
}

void WindowPixmapItem::setYOffset(qreal yOffset)
{
    if (m_yOffset == yOffset)
        return;

    m_yOffset = yOffset;
    if (m_item) update();

    emit yOffsetChanged();
}

qreal WindowPixmapItem::xScale() const
{
    return m_xScale;
}

void WindowPixmapItem::setXScale(qreal xScale)
{
    if (m_xScale == xScale)
        return;

    m_xScale = xScale;
    if (m_item || m_haveSnapshot) update();

    emit xScaleChanged();
}

qreal WindowPixmapItem::yScale() const
{
    return m_yScale;
}

void WindowPixmapItem::setYScale(qreal yScale)
{
    if (m_yScale == yScale)
        return;

    m_yScale = yScale;
    if (m_item || m_haveSnapshot) update();

    emit yScaleChanged();
}

QSize WindowPixmapItem::windowSize() const
{
    return m_windowSize;
}

void WindowPixmapItem::setWindowSize(const QSize &s)
{
    if (!m_item || !m_item->surface()) {
        return;
    }

    //TODO m_item->surface()->requestSize(s);
}

void WindowPixmapItem::handleWindowSizeChanged()
{
    if(m_item->surface()->destinationSize().isValid()) {
        m_windowSize = m_item->surface()->destinationSize();
        emit windowSizeChanged();
    }
}

void WindowPixmapItem::itemDestroyed(QObject *)
{
    m_item = nullptr;
    if (!m_haveSnapshot) {
        m_hasPixmap = false;
        emit hasPixmapChanged();
    }
}

/* rounded clip geometry helper removed - using shader material */

QSGNode *WindowPixmapItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    QSGTextureProvider *liveProvider = nullptr;
    QSGTexture *liveTexture = nullptr;
    if (m_item) {
        // QWaylandQuickItem creates its buffer texture provider when it is first rendered. Never fall back to a
        // layer on the window item: a layer turns the undefined alpha byte of XRGB buffers into real alpha and the
        // app window shows through.
        liveProvider = m_item->textureProvider();
        if (!liveProvider) {
            QMetaObject::invokeMethod(this, &QQuickItem::update, Qt::QueuedConnection);
        } else {
            if (!m_textureProviders.contains(liveProvider)) {
                // Repaint when the window shows a new buffer. Connections end with the provider or this item.
                m_textureProviders.insert(liveProvider);
                connect(liveProvider, &QSGTextureProvider::textureChanged, this, &QQuickItem::update,
                        Qt::QueuedConnection);
            }
            liveTexture = liveProvider->texture();
        }
    }

    if (!liveTexture || m_surfaceDestroyed || width() <= 0 || height() <= 0) {
        delete oldNode;
        return nullptr;
    }

    const QRectF rect(0, 0, width(), height());
    const QRectF sourceRect(m_xOffset, m_yOffset, m_xScale, m_yScale);

    // Rounded corners: use a shader material that applies a rounded-rect alpha
    // mask so corners are rendered transparent (instead of stencil clipping).
    if (m_radius > 0) {
        QSGGeometryNode *node = dynamic_cast<QSGGeometryNode *>(oldNode);
        RoundedClipMaterial *mat = nullptr;
        if (!node || !dynamic_cast<RoundedClipMaterial *>(node->material())) {
            delete oldNode;
            node = new QSGGeometryNode();
            QSGGeometry *geom = new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4);
            node->setGeometry(geom);
            node->setFlag(QSGNode::OwnsGeometry);
            mat = new RoundedClipMaterial();
            node->setMaterial(mat);
            node->setFlag(QSGNode::OwnsMaterial);
        } else {
            mat = static_cast<RoundedClipMaterial *>(node->material());
        }

        QSGGeometry::updateTexturedRectGeometry(node->geometry(), rect, sourceRect);
        mat->setTexture(liveTexture);
        mat->setRadius(float(m_radius));
        mat->setItemSize(rect.size());
        node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
        return node;
    }

    // Simple path: no rounded corners. The material fetches the texture from the provider at render time; the
    // provider replaces and deletes its texture on every new buffer.
    {
        QSGGeometryNode *n = dynamic_cast<QSGGeometryNode *>(oldNode);
        OpaqueSurfaceTextureMaterial *material = n ? dynamic_cast<OpaqueSurfaceTextureMaterial *>(n->material())
                                                   : nullptr;
        if (!material) {
            delete oldNode;
            n = new QSGGeometryNode();
            n->setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4));
            n->setFlag(QSGNode::OwnsGeometry);
            material = new OpaqueSurfaceTextureMaterial();
            n->setMaterial(material);
            n->setFlag(QSGNode::OwnsMaterial);
        }
        material->setTextureProvider(liveProvider);
        QSGGeometry::updateTexturedRectGeometry(n->geometry(), rect, sourceRect);
        n->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);

        // Apps such as Firefox draw their content into subsurfaces, which QWaylandQuickItem shows as child items.
        while (QSGNode *child = n->firstChild()) {
            n->removeChildNode(child);
            delete child;
        }
        appendSubsurfaceNodes(n, m_item.data(), QPointF(0, 0));
        return n;
    }

    // Fallback to shader-based node for advanced effects.
    SurfaceNode *node = dynamic_cast<SurfaceNode *>(oldNode);
    if (!node) {
        delete oldNode;
        node = new SurfaceNode();
    }

    node->setTextureProvider(liveProvider, false);
    node->setRect(QRectF(0, 0, width(), height()));
    node->setBlending(!m_opaque);
    node->setRadius(m_radius);
    node->setXOffset(m_xOffset);
    node->setYOffset(m_yOffset);
    node->setXScale(m_xScale);
    node->setYScale(m_yScale);
    node->updateGeometry();
    return node;
}

// Adds a node for each subsurface of item, recursively. offset is the position of item in the window item.
void WindowPixmapItem::appendSubsurfaceNodes(QSGNode *parentNode, QQuickItem *item, const QPointF &offset)
{
    const qreal windowWidth = m_item->width();
    const qreal windowHeight = m_item->height();
    if (windowWidth <= 0 || windowHeight <= 0)
        return;

    const QList<QQuickItem *> children = item->childItems();
    for (QQuickItem *childItem : children) {
        QWaylandQuickItem *subsurfaceItem = qobject_cast<QWaylandQuickItem *>(childItem);
        if (!subsurfaceItem || !subsurfaceItem->surface())
            continue;

        const QPointF position = offset + subsurfaceItem->position();
        QSGTextureProvider *provider = subsurfaceItem->textureProvider();
        if (!provider) {
            QMetaObject::invokeMethod(this, &QQuickItem::update, Qt::QueuedConnection);
        } else if (provider->texture()) {
            if (!m_textureProviders.contains(provider)) {
                m_textureProviders.insert(provider);
                connect(provider, &QSGTextureProvider::textureChanged, this, &QQuickItem::update,
                        Qt::QueuedConnection);
            }

            // Map the subsurface from window coordinates to the part of the window this item shows.
            const qreal x = (position.x() / windowWidth - m_xOffset) / m_xScale * width();
            const qreal y = (position.y() / windowHeight - m_yOffset) / m_yScale * height();
            const qreal w = subsurfaceItem->width() / windowWidth / m_xScale * width();
            const qreal h = subsurfaceItem->height() / windowHeight / m_yScale * height();

            QSGGeometryNode *node = new QSGGeometryNode();
            node->setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4));
            node->setFlag(QSGNode::OwnsGeometry);
            OpaqueSurfaceTextureMaterial *material = new OpaqueSurfaceTextureMaterial();
            material->setTextureProvider(provider);
            node->setMaterial(material);
            node->setFlag(QSGNode::OwnsMaterial);
            QSGGeometry::updateTexturedRectGeometry(node->geometry(), QRectF(x, y, w, h), QRectF(0, 0, 1, 1));
            parentNode->appendChildNode(node);
        }

        appendSubsurfaceNodes(parentNode, subsurfaceItem, position);
    }
}

void WindowPixmapItem::updateItem()
{
    LipstickCompositor *c = LipstickCompositor::instance();
    Q_ASSERT(m_item == 0);

    if (c && m_id) {
        LipstickCompositorWindow *w = static_cast<LipstickCompositorWindow *>(c->windowForId(m_id));
        if (!w) {
            qWarning() << "WindowPixmapItem: no window for id" << m_id;
            if (m_hasPixmap && !m_haveSnapshot) {
                m_hasPixmap = false;
                emit hasPixmapChanged();
            }
            return;
        } else if (w->surface()) {
            m_item = w;
            m_item->setDelayRemove(true);
            connect(m_item->surface(), &QWaylandSurface::destinationSizeChanged, this, &WindowPixmapItem::handleWindowSizeChanged);
            connect(m_item->surface(), &QWaylandSurface::configure, this, &WindowPixmapItem::configure);
            connect(m_item.data(), &QWaylandQuickItem::surfaceDestroyed, this, &WindowPixmapItem::surfaceDestroyed);
            connect(m_item.data(), &QObject::destroyed, this, &WindowPixmapItem::itemDestroyed);
            m_windowSize = m_item->surface()->destinationSize();
            m_hasBuffer = m_item->surface()->hasContent();

            // QWaylandQuickItem provides the buffer texture itself; updatePaintNode() enables a layer only when it
            // doesn't. A layer would turn the undefined X byte of XRGB8888 buffers into alpha.
            // Texture provider becomes available on the render thread; schedule repaint.
            QMetaObject::invokeMethod(this, &QQuickItem::update, Qt::QueuedConnection);
        } else {
            qWarning() << "WindowPixmapItem: window" << m_id << "has no surface";
        }

        w->imageAddref(this);

        update();
    }
    const bool hadPixmap = m_hasPixmap;
    m_hasPixmap = m_item || m_haveSnapshot;
    if (m_hasPixmap != hadPixmap) {
        emit hasPixmapChanged();
    }
}

void WindowPixmapItem::configure(bool hasBuffer)
{
    if (m_hasBuffer != hasBuffer) {
        m_hasBuffer = hasBuffer;
        update();
    }
}

void WindowPixmapItem::cleanupOpenGL()
{
    disconnect(window(), &QQuickWindow::sceneGraphInvalidated, this, &WindowPixmapItem::cleanupOpenGL);
    delete s_snapshotProgram;
    s_snapshotProgram = 0;
}
