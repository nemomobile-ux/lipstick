/***************************************************************************
**
** Copyright (c) 2013 - 2018 Jolla Ltd.
** Copyright (c) 2020 Open Mobile Platform LLC.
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

#include <QCoreApplication>
#include <QWaylandCompositor>
#include <QWaylandOutput>
#include <QWaylandSeat>
#include <private/qeventpoint_p.h>
#include <QTimer>
#include <QSGSimpleTextureNode>
#include <QEvent>
#include <QFile>
#include <sys/types.h>
#include <signal.h>
#include "lipstickcompositor.h"
#include "shaders/opaquesurfacetexturematerial.h"
#include "lipstickcompositorwindow.h"

LipstickCompositorWindow::LipstickCompositorWindow(int windowId, const QString &category,
                                                   QWaylandSurface *surface, QQuickItem *parent)
    : QWaylandQuickItem()
    , m_processId(0)
    , m_windowId(windowId)
    , m_category(category)
    , m_delayRemove(false)
    , m_windowClosed(false)
    , m_removePosted(false)
    , m_mouseRegionValid(false)
    , m_interceptingTouch(false)
    , m_mapped(false)
    , m_focusOnTouch(false)
    , m_contentRotation(0)
    , m_notificationMode(0)
    , m_topLevel(nullptr)
    , m_popup(nullptr)
{
    setFlags(QQuickItem::ItemIsFocusScope | flags());

    // Handle ungrab situations
    connect(this, SIGNAL(visibleChanged()), SLOT(handleTouchCancel()));
    connect(this, SIGNAL(enabledChanged()), SLOT(handleTouchCancel()));
    connect(this, SIGNAL(touchEventsEnabledChanged()), SLOT(handleTouchCancel()));

    connect(this, &QQuickItem::widthChanged, this, &LipstickCompositorWindow::updateRotatedPosition);
    connect(this, &QQuickItem::heightChanged, this, &LipstickCompositorWindow::updateRotatedPosition);

    if(surface) {
        connect(surface, SIGNAL(surfaceDestroyed()), this, SLOT(deleteLater()));
        connect(surface, &QWaylandSurface::configure, this, &LipstickCompositorWindow::configure);
        connect(surface, &QWaylandSurface::contentOrientationChanged,
                this, &LipstickCompositorWindow::contentOrientationChanged);

        m_processId = surface->client()->processId();
        setSurface(surface);
    }

    Q_UNUSED(parent)
    updatePolicyApplicationId();
}

LipstickCompositorWindow::~LipstickCompositorWindow()
{
    // We don't want tryRemove() posting an event anymore, we're dying anyway
    m_removePosted = true;
    if (auto *c = LipstickCompositor::instance()) {
        c->windowDestroyed(this);
    }
}

void LipstickCompositorWindow::updatePolicyApplicationId()
{
    if (m_processId <= 0) {
        return;
    }

    QString statFile = QString::fromLatin1("/proc/%1/stat").arg(m_processId);
    QFile f(statFile);
    if (!f.open(QIODevice::ReadOnly)) {
        qWarning() << Q_FUNC_INFO << "Cannot open proc stat for" << statFile;
        return;
    }

    // stat line values are split by ' ' in /proc/*/stat
    QByteArray data = f.readAll();

    int lastParen = data.lastIndexOf(')');
    QByteArray after = data.mid(lastParen + 2);
    QList<QByteArray> statFields = after.split(' ');

    // starttime is field 22, format %lld in stat, see man page for details.
    if (statFields.count() < 22) {
        qWarning() << Q_FUNC_INFO << "fields count < 22";
        return;
    }

    QString starttime = QString::fromUtf8(statFields.at(21));
    bool ok;
    qint64 value = starttime.toLongLong(&ok, 10);

    if (!ok) {
        qWarning() << Q_FUNC_INFO << "toLongLong not ok:" << starttime;
        return;
    }

    // format value as hex
    m_policyApplicationId = QString("%1").arg(value, 0, 16);
}

QVariant LipstickCompositorWindow::userData() const
{
    return m_data;
}

void LipstickCompositorWindow::setUserData(QVariant data)
{
    if (m_data == data)
        return;

    m_data = data;
    emit userDataChanged();
}

int LipstickCompositorWindow::windowId() const
{
    return m_windowId;
}

qint64 LipstickCompositorWindow::processId() const
{
    return m_processId;
}

QString LipstickCompositorWindow::policyApplicationId() const
{
    return m_policyApplicationId;
}

bool LipstickCompositorWindow::delayRemove() const
{
    return m_delayRemove;
}

void LipstickCompositorWindow::setDelayRemove(bool delay)
{
    if (delay == m_delayRemove)
        return;

    m_delayRemove = delay;
    emit delayRemoveChanged();

    tryRemove();
}

QString LipstickCompositorWindow::category() const
{
    return m_category;
}

void LipstickCompositorWindow::setTitle(QString title)
{
    m_title = title;
}

QString LipstickCompositorWindow::title() const
{
    return m_title;
}

// The xdg_toplevel app_id; by convention the name of the app's desktop file without ".desktop"
QString LipstickCompositorWindow::appId() const
{
    return m_topLevel ? m_topLevel->appId() : QString();
}

void LipstickCompositorWindow::imageAddref(QQuickItem *item)
{
    Q_ASSERT(!m_refs.contains(item));
    m_refs << item;
}

// Sizes from QML are in screen pixels, the client gets them in its logical pixels (output scale)
static QSize clientSize(const QSize &screenSize)
{
    LipstickCompositor *compositor = LipstickCompositor::instance();
    return compositor ? compositor->clientSize(screenSize) : screenSize;
}

// True if a part of the item is inside its window, not clipped away by a parent and not fully transparent.
static bool isOnScreen(const QQuickItem *item)
{
    if (!item->isVisible() || !item->window()) {
        return false;
    }
    QRectF rect = item->mapRectToScene(item->boundingRect());
    for (const QQuickItem *parent = item; parent; parent = parent->parentItem()) {
        if (parent->opacity() <= 0.0) {
            return false;
        }
        if (parent != item && parent->clip()) {
            rect &= parent->mapRectToScene(parent->clipRect());
        }
    }
    rect &= QRectF(QPointF(0, 0), item->window()->size());
    return !rect.isEmpty();
}

bool LipstickCompositorWindow::isShown() const
{
    if (isOnScreen(this)) {
        return true;
    }
    for (const QQuickItem *item : m_refs) {
        if (isOnScreen(item)) {
            return true;
        }
    }
    return false;
}

void LipstickCompositorWindow::imageRelease(QQuickItem *item)
{
    Q_ASSERT(m_refs.contains(item));
    m_refs.remove(m_refs.indexOf(item));
    Q_ASSERT(!m_refs.contains(item));

    tryRemove();
}

bool LipstickCompositorWindow::canRemove() const
{
    return m_windowClosed && !m_delayRemove && m_refs.size() == 0;
}

void LipstickCompositorWindow::tryRemove()
{
    if (canRemove() && !m_removePosted) {
        m_removePosted = true;
        QCoreApplication::postEvent(this, new QEvent(QEvent::User));
    }
}

QRect LipstickCompositorWindow::mouseRegionBounds() const
{
    if (m_mouseRegionValid)
        return m_mouseRegion.boundingRect();
    else
        return QRect(0, 0, int(width()), int(height()));
}

void LipstickCompositorWindow::refreshMouseRegion()
{
    QWindow *w = window();
    if (w) {
        QVariantMap mouseRegionProperty = w->property("MOUSE_REGION").toMap();
        if (!mouseRegionProperty.isEmpty()) {
            m_mouseRegion = mouseRegionProperty.value("MOUSE_REGION").value<QRegion>();
            m_mouseRegionValid = true;
            if (LipstickCompositor::instance()->debug())
                qDebug() << "Window" << windowId() << "mouse region set:" << m_mouseRegion;
        } else {
            m_mouseRegionValid = false;
            if (LipstickCompositor::instance()->debug())
                qDebug() << "Window" << windowId() << "mouse region cleared";
        }

        emit mouseRegionBoundsChanged();
    }
}

void LipstickCompositorWindow::refreshGrabbedKeys()
{
    QWindow *w = window();
    if (w) {
        const QStringList grabbedKeys = w->property("GRABBED_KEYS").toStringList();

        if (m_grabbedKeys.isEmpty() && !grabbedKeys.isEmpty()) {
            qApp->installEventFilter(this);
        } else if (!m_grabbedKeys.isEmpty() && grabbedKeys.isEmpty() && m_pressedGrabbedKeys.keys.isEmpty()) {
            // we don't remove the event filter if m_pressedGrabbedKeys.keys contains still some key.
            // we wait the key release for that.
            qApp->removeEventFilter(this);
        }

        m_grabbedKeys.clear();
        foreach (const QString &key, grabbedKeys)
            m_grabbedKeys.append(key.toInt());

        if (LipstickCompositor::instance()->debug())
            qDebug() << "Window" << windowId() << "grabbed keys changed:" << grabbedKeys;
    }
}

bool LipstickCompositorWindow::eventFilter(QObject *obj, QEvent *event)
{
    if (window() && obj == window() && m_interceptingTouch) {
        switch (event->type()) {
        case QEvent::TouchUpdate: {
            QTouchEvent *te = static_cast<QTouchEvent *>(event);
            // If we get press/release, don't intercept the event, but send it through QQuickWindow.
            // These are sent through to QQuickWindow so that the integrity of the touch
            // handling is maintained.
            if (te->touchPointStates() & (Qt::TouchPointPressed | Qt::TouchPointReleased))
                return false;
            // QQuickWindow did not deliver this event, so the points still have the position in the scene.
            for (int i = 0; i < te->pointCount(); ++i) {
                QEventPoint &point = te->point(i);
                QMutableEventPoint::setPosition(point, mapFromScene(point.scenePosition()));
            }
            handleTouchEvent(te);
            return true;
        }
        case QEvent::TouchEnd: // Intentional fall through...
        case QEvent::TouchCancel:
            obj->removeEventFilter(this);
            m_interceptingTouch = false;
        default:
            break;
        }
        return false;
    }

    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
        QKeyEvent *ke = static_cast<QKeyEvent *>(event);
        QWaylandSurface *m_surface = surface();
        if (m_surface
            && (m_grabbedKeys.contains(ke->key()) || m_pressedGrabbedKeys.keys.contains(ke->key()))
            && !ke->isAutoRepeat()) {
            QWaylandSeat *inputDevice = m_surface->compositor()->seatFor(ke);
            if (event->type() == QEvent::KeyPress) {
                if (m_pressedGrabbedKeys.keys.isEmpty()) {
                    QWaylandSurface *old = inputDevice->keyboardFocus();
                    m_pressedGrabbedKeys.oldFocus = old;
                    inputDevice->setKeyboardFocus(m_surface);
                }
                m_pressedGrabbedKeys.keys << ke->key();
            }
            inputDevice->sendFullKeyEvent(ke);
            if (event->type() == QEvent::KeyRelease) {
                m_pressedGrabbedKeys.keys.removeOne(ke->key());
                if (m_pressedGrabbedKeys.keys.isEmpty()) {
                    inputDevice->setKeyboardFocus(m_pressedGrabbedKeys.oldFocus);
                    if (m_grabbedKeys.isEmpty())
                        qApp->removeEventFilter(this);
                }
            }
            return true;
        }
    }
    return false;
}

bool LipstickCompositorWindow::isInProcess() const
{
    return false;
}

void LipstickCompositorWindow::itemChange(ItemChange change, const ItemChangeData &data)
{
    if (change == ItemSceneChange) {
        handleTouchCancel();
    }

    QWaylandQuickItem::itemChange(change, data);
}

bool LipstickCompositorWindow::event(QEvent *e)
{
    bool rv = QWaylandQuickItem::event(e);
    if (e->type() == QEvent::User) {
        m_removePosted = false;
        if (canRemove()) {
            deleteLater();
        }
    }
    return rv;
}

QSGNode *LipstickCompositorWindow::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data)
{
    QSGNode *qsgNode = QWaylandQuickItem::updatePaintNode(oldNode, data);
    QSGSimpleTextureNode *node = dynamic_cast<QSGSimpleTextureNode *>(qsgNode);
    static int loggedCount = 0;
    if (!node)
        return qsgNode;

    // Keep the node in local coordinates; the scene graph applies the item
    // transform, so render and input stay consistent.

    // Faded windows (opacity < 1) are drawn with node->material(), which uses the texture alpha. XRGB buffers
    // (Mesa software rendering) have an undefined alpha byte, so use a material that ignores it.
    if (node->texture() && !node->texture()->hasAlphaChannel()) {
        OpaqueSurfaceTextureMaterial *material = dynamic_cast<OpaqueSurfaceTextureMaterial *>(node->material());
        if (!material) {
            material = new OpaqueSurfaceTextureMaterial;
            node->setMaterial(material);
            node->setFlag(QSGNode::OwnsMaterial);
        }
        material->setTexture(node->texture());
        node->markDirty(QSGNode::DirtyMaterial);
    }

    if (m_sourceRect.isValid())
        node->setSourceRect(m_sourceRect);

    return node;
}

void LipstickCompositorWindow::mousePressEvent(QMouseEvent *event)
{
    QWaylandSurface *m_surface = surface();
    if (m_surface && m_surface->inputRegionContains(surfacePosition(event->position()))
        && event->source() != Qt::MouseEventSynthesizedByQt) {
        if(!m_surface || !m_surface->compositor()) {
            return;
        }

        QWaylandSeat *inputDevice = m_surface->compositor()->seatFor(event);
        QWaylandView *v = view();
        if (inputDevice->mouseFocus() != v) {
            inputDevice->setMouseFocus(v);
            if (m_focusOnTouch && inputDevice->keyboardFocus() != m_surface) {
                takeFocus();
            }
        }
        // The client gets no motion while no button is held: send the press position first.
        inputDevice->sendMouseMoveEvent(v, surfacePosition(event->position()), event->globalPosition());
        inputDevice->sendMousePressEvent(event->button());
    } else {
        event->ignore();
    }
}

void LipstickCompositorWindow::mouseMoveEvent(QMouseEvent *event)
{
    QWaylandSurface *m_surface = surface();
    if (m_surface && event->source() != Qt::MouseEventSynthesizedByQt) {
        QWaylandView *v = view();
        if(!m_surface || !m_surface->compositor()) {
            return;
        }

        QWaylandSeat *inputDevice = m_surface->compositor()->seatFor(event);
        inputDevice->sendMouseMoveEvent(v, surfacePosition(event->position()), event->globalPosition());
    } else {
        event->ignore();
    }
}

void LipstickCompositorWindow::mouseReleaseEvent(QMouseEvent *event)
{
    QWaylandSurface *m_surface = surface();
    if (m_surface && event->source() != Qt::MouseEventSynthesizedByQt) {
        if(!m_surface || !m_surface->compositor()) {
            return;
        }

        QWaylandSeat *inputDevice = m_surface->compositor()->seatFor(event);
        inputDevice->sendMouseReleaseEvent(event->button());
    } else {
        event->ignore();
    }
}

void LipstickCompositorWindow::wheelEvent(QWheelEvent *event)
{
    QWaylandSurface *m_surface = surface();

    if (m_surface
        && (!m_mouseRegionValid || m_mouseRegion.contains(event->position().toPoint()))
        && m_surface->inputRegionContains(surfacePosition(event->position()))
        && event->source() != Qt::MouseEventSynthesizedByQt) {
        if(!m_surface || !m_surface->compositor()) {
            return;
        }

        QWaylandSeat *inputDevice = m_surface->compositor()->seatFor(event);
        if (inputDevice->mouseFocus() != this->view()) {
            inputDevice->setMouseFocus(this->view());
            if (m_focusOnTouch && inputDevice->keyboardFocus() != m_surface) {
                takeFocus();
            }
        }
        QPoint angle = event->angleDelta();
        inputDevice->sendMouseWheelEvent(Qt::Vertical, angle.y());
    } else {
        event->ignore();
    }
}

void LipstickCompositorWindow::touchEvent(QTouchEvent *event)
{
    if (touchEventsEnabled() && surface()) {
        handleTouchEvent(event);

        static bool lipstick_touch_interception = qEnvironmentVariableIsEmpty("LIPSTICK_NO_TOUCH_INTERCEPTION");
        if (lipstick_touch_interception && event->type() == QEvent::TouchBegin) {
            // On TouchBegin, start intercepting
            if (event->isAccepted() && !m_interceptingTouch) {
                m_interceptingTouch = true;
                if (QWindow *w = window()) {
                    w->installEventFilter(this);
                }
            }
        }
    } else {
        event->ignore();
    }
}

void LipstickCompositorWindow::handleTouchEvent(QTouchEvent *event)
{
    QList<QTouchEvent::TouchPoint> points = event->points();

    QWaylandSurface *m_surface = surface();
    if (!m_surface) {
        event->ignore();
        return;
    }

    if (event->touchPointStates() & Qt::TouchPointPressed) {
        foreach (const QTouchEvent::TouchPoint &p, points) {
            if ((m_mouseRegionValid && !m_mouseRegion.contains(p.position().toPoint()))
                || !m_surface->inputRegionContains(surfacePosition(p.position()))) {
                event->ignore();
                return;
            }
        }
    }

    if(!m_surface || !m_surface->compositor()) {
        return;
    }

    QWaylandSeat *inputDevice = m_surface->compositor()->seatFor(event);
    event->accept();

    QWaylandView *vview = view();
    if (vview && (!vview->surface() || vview->surface()->isCursorSurface()))
        vview = Q_NULLPTR;
    inputDevice->setMouseFocus(vview);

    QWaylandView *v = view();
    if (inputDevice->mouseFocus() != v) {
        QPoint pointPos;
        if (!points.isEmpty())
            pointPos = points.at(0).position().toPoint();
        inputDevice->setMouseFocus(v);

        if (m_focusOnTouch && inputDevice->keyboardFocus() != m_surface) {
            takeFocus();
        }
    }
    // QWaylandTouch sends the positions as they are: map them to the surface (output scale; the item handles the
    // rotation). The event keeps the ids and states.
    QList<QEventPoint> surfacePoints;
    for (const QEventPoint &p : std::as_const(points)) {
        surfacePoints.append(QMutableEventPoint::withTimeStamp(p.timestamp(), p.id(), p.state(),
                                                               surfacePosition(p.position()), p.scenePosition(),
                                                               p.globalPosition()));
    }
    QTouchEvent surfaceEvent(event->type(), event->pointingDevice(), event->modifiers(), surfacePoints);
    inputDevice->sendFullTouchEvent(surface(), &surfaceEvent);
}

QPointF LipstickCompositorWindow::surfacePosition(const QPointF &itemPosition) const
{
    // As QWaylandQuickItem shows the surface: its logical size times the output scale, in the pixels of the window
    qreal scale = view()->output() ? view()->output()->scaleFactor() : 1;
    if (window()) {
        scale /= window()->devicePixelRatio();
    }
    QPointF p = itemPosition / scale;

    // If the client buffer differs from the item (client did not follow a resize
    // configure), the buffer is scaled into the item. Map touch to buffer coords.
    if (surface()) {
        const QSize src = surface()->sourceGeometry().toRect().size();
        if (src.isValid() && width() > 0 && height() > 0
            && (src.width() != qRound(width()) || src.height() != qRound(height()))) {
            p.setX(p.x() * src.width() / width());
            p.setY(p.y() * src.height() / height());
        }
    }
    return p;
}

void LipstickCompositorWindow::handleTouchCancel()
{
    QWaylandSurface *m_surface = surface();
    if (!m_surface)
        return;
    QWaylandSeat *inputDevice = m_surface->compositor()->defaultSeat();
    QWaylandView *v = view();
    if (inputDevice->mouseFocus() == v &&
        (!isVisible() || !isEnabled() || !touchEventsEnabled())) {
        inputDevice->sendTouchCancelEvent(surface()->client());
        inputDevice->setMouseFocus(0);
    }
    if (QWindow *w = window())
        w->removeEventFilter(this);
    m_interceptingTouch = false;
}

void LipstickCompositorWindow::terminateProcess(int killTimeout)
{
    pid_t pid = processId();
    if (pid > 0) {
        kill(pid, SIGTERM);
        QTimer::singleShot(killTimeout, this, SLOT(killProcess()));
    }
}

void LipstickCompositorWindow::killProcess()
{
    pid_t pid = processId();
    if (pid > 0) {
        kill(pid, SIGKILL);
    }
}

void LipstickCompositorWindow::configure()
{
    if (!surface())
        return;

    QRectF sourceRect = m_sourceRect;
    QSize destSize = surface()->sourceGeometry().toRect().size();

    if (!destSize.isValid()) {
        destSize = sourceRect.isValid()
        ? sourceRect.toRect().size()
        : QSize();
    }

    if (destSize.isValid()) {
        setSize(destSize);
    } else if (sourceRect.isValid()) {
        setSize(sourceRect.toRect().size());
    } else {
        setSize(QGuiApplication::primaryScreen()->size());
    }

    emit committed();
}

bool LipstickCompositorWindow::focusOnTouch() const
{
    return m_focusOnTouch;
}

void LipstickCompositorWindow::setFocusOnTouch(bool focusOnTouch)
{
    if (m_focusOnTouch == focusOnTouch)
        return;

    m_focusOnTouch = focusOnTouch;
    emit focusOnTouchChanged();
}

uint LipstickCompositorWindow::notificationMode()
{
    return m_notificationMode;
}

void LipstickCompositorWindow::setNotificationMode(uint mode)
{
    if(mode != m_notificationMode) {
        m_notificationMode = mode;
        emit notificationModeChanged();
    }
}

bool LipstickCompositorWindow::activated()
{
    if(!m_topLevel) {
        return false;
    }

    return m_topLevel->activated();
}

QWaylandXdgToplevel *LipstickCompositorWindow::topLevel() const
{
    return m_topLevel;
}

void LipstickCompositorWindow::setTopLevel(QWaylandXdgToplevel* topLevel)
{
    if(!topLevel) {
        return;
    }

    if(m_topLevel) {
        disconnect(m_topLevel, &QWaylandXdgToplevel::activatedChanged, this, &LipstickCompositorWindow::activatedChanged);
        disconnect(m_topLevel, &QWaylandXdgToplevel::appIdChanged, this, &LipstickCompositorWindow::appIdChanged);
    }
    m_topLevel = topLevel;
    connect(m_topLevel, &QWaylandXdgToplevel::activatedChanged, this, &LipstickCompositorWindow::activatedChanged);
    connect(m_topLevel, &QWaylandXdgToplevel::appIdChanged, this, &LipstickCompositorWindow::appIdChanged);
    emit appIdChanged();
}

void LipstickCompositorWindow::setMinimized(const QSize &size)
{
    if(!m_topLevel) {
        return;
    }

    if(m_topLevel->maximized()) {
        m_topLevel->sendUnmaximized(clientSize(size));
    }
}

void LipstickCompositorWindow::setMaximized(const QSize &size)
{
    if(!m_topLevel) {
        return;
    }

    if(!m_topLevel->maximized()) {
        m_topLevel->sendMaximized(clientSize(rotatedSize(size)));
    }
}

void LipstickCompositorWindow::setFullscreen(const QSize &size)
{
    if(!m_topLevel) {
        return;
    }

    if(!m_topLevel->fullscreen()) {
        m_topLevel->sendFullscreen(clientSize(rotatedSize(size)));
    }
}

void LipstickCompositorWindow::unsetMaximized()
{
    if(!m_topLevel) {
        return;
    }

    if(m_topLevel->maximized()) {
        m_topLevel->unsetMaximized();
    }
}

void LipstickCompositorWindow::unsetFullscreen()
{
    if(!m_topLevel) {
        return;
    }

    if(m_topLevel->fullscreen()) {
        m_topLevel->unsetFullscreen();
    }
}

void LipstickCompositorWindow::resize(const QSize &size)
{
    if(!m_topLevel) {
        return;
    }

    if(this->size() != rotatedSize(size)) {
        // The size is the one on the screen, also for a rotated window.
        // A window as big as the screen is maximized. A smaller one (windowed mode of the home screen) gets a plain
        // size, so the client draws its shadows and borders again.
        QWaylandOutput *output = compositor() ? compositor()->defaultOutput() : nullptr;
        if (output && size == output->geometry().size()) {
            m_topLevel->sendMaximized(clientSize(rotatedSize(size)));
        } else {
            QList<QWaylandXdgToplevel::State> states = m_topLevel->states();
            states.removeAll(QWaylandXdgToplevel::MaximizedState);
            states.removeAll(QWaylandXdgToplevel::FullscreenState);
            states.removeAll(QWaylandXdgToplevel::ResizingState);
            m_topLevel->sendConfigure(clientSize(rotatedSize(size)), states);
        }
        emit resized();
    }
}

qreal LipstickCompositorWindow::bufferScale() const
{
    return m_bufferScale;
}

void LipstickCompositorWindow::setBufferScale(qreal scale)
{
    if (m_bufferScale == scale)
        return;

    m_bufferScale = scale;

    emit bufferScaleChanged();
}

Qt::ScreenOrientation LipstickCompositorWindow::contentOrientation() const
{
    return surface() ? surface()->contentOrientation() : Qt::PrimaryOrientation;
}

int LipstickCompositorWindow::contentRotation() const
{
    return m_contentRotation;
}

void LipstickCompositorWindow::setContentRotation(int angle)
{
    if (angle % 90 != 0) {
        qWarning() << Q_FUNC_INFO << "Not a multiple of 90:" << angle;
        return;
    }
    angle = (angle % 360 + 360) % 360;
    if (m_contentRotation == angle) {
        return;
    }

    const bool transpose = (m_contentRotation - angle) % 180 != 0;
    m_contentRotation = angle;
    setRotation(angle);
    setPosition(QPointF(0, 0));
    if (surface()) {
        // Drop a size that was set for the old shape (maximize request, opening animation), follow the client's buffer
        resetWidth();
        resetHeight();
    }
    updateRotatedPosition();

    if (transpose && m_topLevel) {
        // Keep the states: a maximized window stays maximized, a fullscreen one (video) fullscreen. The item may
        // still have the size from before the last rotation, so use the screen size for both.
        QWaylandOutput *output = compositor() ? compositor()->defaultOutput() : nullptr;
        QSize newSize = size().toSize().transposed();
        if (output && (m_topLevel->maximized() || m_topLevel->fullscreen())) {
            newSize = rotatedSize(output->geometry().size());
        }
        m_topLevel->sendConfigure(clientSize(newSize), m_topLevel->states());
    }
    emit contentRotationChanged();
}

QSize LipstickCompositorWindow::rotatedSize(const QSize &size) const
{
    return m_contentRotation % 180 == 0 ? size : size.transposed();
}

// The item rotates around its center: move it, so that the top left corner on the screen stays at the parent's origin.
void LipstickCompositorWindow::updateRotatedPosition()
{
    if (m_contentRotation % 180 == 0) {
        return;
    }
    const qreal offset = (height() - width()) / 2;
    setPosition(QPointF(offset, -offset));
}

QVariantMap LipstickCompositorWindow::windowProperties() const
{
    return m_windowProperties;
}

void LipstickCompositorWindow::setWindowProperties(const QVariantMap &newWindowProperties)
{
    if (m_windowProperties == newWindowProperties)
        return;
    m_windowProperties = newWindowProperties;
    emit windowPropertiesChanged();
}

void LipstickCompositorWindow::setPopup(QWaylandXdgPopup *popup)
{
    if (!popup) {
        return;
    }

    if (m_popup == popup) {
        return;
    }

    if (m_popup) {
        m_popup->sendPopupDone();
        m_popup = nullptr;
    }

    m_popup = popup;

    QWaylandSurface *surface = m_popup->xdgSurface()->surface();
    if (!surface) {
        return;
    }

    setZ(1000);

    QObject::connect(m_popup, &QObject::destroyed, [=]() {
                         m_popup = nullptr;
                     });
}
