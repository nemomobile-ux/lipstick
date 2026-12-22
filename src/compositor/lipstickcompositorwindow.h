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

#ifndef LIPSTICKCOMPOSITORWINDOW_H
#define LIPSTICKCOMPOSITORWINDOW_H

#include <QWaylandQuickItem>
#include <QWaylandBufferRef>
#include <QWaylandXdgToplevel>

#include "lipstickglobal.h"

class LipstickCompositorWindowHwcNode;

class LIPSTICK_EXPORT LipstickCompositorWindow : public QWaylandQuickItem
{
    Q_OBJECT

    Q_PROPERTY(int windowId READ windowId CONSTANT)
    Q_PROPERTY(bool isInProcess READ isInProcess CONSTANT)

    Q_PROPERTY(bool delayRemove READ delayRemove WRITE setDelayRemove NOTIFY delayRemoveChanged)
    Q_PROPERTY(QVariant userData READ userData WRITE setUserData NOTIFY userDataChanged)

    Q_PROPERTY(QString category READ category CONSTANT)
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(QString appId READ appId NOTIFY appIdChanged)
    Q_PROPERTY(qint64 processId READ processId CONSTANT)

    Q_PROPERTY(QRect mouseRegionBounds READ mouseRegionBounds NOTIFY mouseRegionBoundsChanged)
    Q_PROPERTY(bool focusOnTouch READ focusOnTouch WRITE setFocusOnTouch NOTIFY focusOnTouchChanged)
    Q_PROPERTY(double bufferScale READ bufferScale WRITE setBufferScale NOTIFY bufferScaleChanged)
    Q_PROPERTY(uint notificationMode READ notificationMode WRITE setNotificationMode NOTIFY notificationModeChanged)

    Q_PROPERTY(bool activated READ activated NOTIFY activatedChanged)
    // Orientation of the buffer as the client announces it; a client that rotates its content itself sets it
    Q_PROPERTY(Qt::ScreenOrientation contentOrientation READ contentOrientation NOTIFY contentOrientationChanged)
    // Angle (0, 90, 180, 270) the home screen rotates the window by; at 90 and 270 the client gets a transposed size
    Q_PROPERTY(int contentRotation READ contentRotation WRITE setContentRotation NOTIFY contentRotationChanged)
    Q_PROPERTY(QVariantMap windowProperties READ windowProperties WRITE setWindowProperties NOTIFY windowPropertiesChanged)

public:
    LipstickCompositorWindow(int windowId, const QString &, QWaylandSurface *surface, QQuickItem *parent = 0);
    ~LipstickCompositorWindow();

    QVariant userData() const;
    void setUserData(QVariant);

    int windowId() const;
    qint64 processId() const;
    QString policyApplicationId() const;

    bool delayRemove() const;
    void setDelayRemove(bool);

    QString category() const;
    virtual QString title() const;
    QString appId() const;
    virtual bool isInProcess() const;

    QRect mouseRegionBounds() const;

    bool eventFilter(QObject *object, QEvent *event);

    Q_INVOKABLE void terminateProcess(int killTimeout);

    bool focusOnTouch() const;
    void setFocusOnTouch(bool focusOnTouch);

    uint notificationMode();
    void setNotificationMode(uint mode);

    bool activated();

    QWaylandXdgToplevel *topLevel() const;
    void setTopLevel(QWaylandXdgToplevel *topLevel);
    Q_INVOKABLE void setMinimized(const QSize &size);
    Q_INVOKABLE void setMaximized(const QSize &size);
    Q_INVOKABLE void setFullscreen(const QSize &size);
    Q_INVOKABLE void unsetMaximized();
    Q_INVOKABLE void unsetFullscreen();
    Q_INVOKABLE void resize(const QSize &size);

    qreal bufferScale() const;
    void setBufferScale(qreal scale);

    Qt::ScreenOrientation contentOrientation() const;

    int contentRotation() const;
    void setContentRotation(int angle);
    // The size that the client has to draw to cover the given size on the screen
    QSize rotatedSize(const QSize &size) const;

    QVariantMap windowProperties() const;
    void setWindowProperties(const QVariantMap &newWindowProperties);

    void setPopup(QWaylandXdgPopup *popup);

protected:
    void itemChange(ItemChange change, const ItemChangeData &data);
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data);

    virtual bool event(QEvent *);
    virtual void mousePressEvent(QMouseEvent *event);
    virtual void mouseMoveEvent(QMouseEvent *event);
    virtual void mouseReleaseEvent(QMouseEvent *event);
    virtual void wheelEvent(QWheelEvent *event);
    virtual void touchEvent(QTouchEvent *event);

signals:
    void userDataChanged();
    void titleChanged();
    void appIdChanged();
    void delayRemoveChanged();
    void mouseRegionBoundsChanged();
    void committed();
    void focusOnTouchChanged();
    void windowFlagsChanged();
    void notificationModeChanged();
    void resized();
    void bufferScaleChanged();
    void activatedChanged();
    void contentOrientationChanged();
    void contentRotationChanged();

    void windowPropertiesChanged();

private slots:
    void handleTouchCancel();
    void killProcess();
    void configure();
    void updateRotatedPosition();

private:
    friend class LipstickCompositor;
    friend class WindowModel;
    friend class WindowPixmapItem;
#ifdef UNIT_TEST
    friend class Ut_LipstickCompositor;
#endif
    void imageAddref(QQuickItem *item);
    void imageRelease(QQuickItem *item);

    bool canRemove() const;
    bool isShown() const;
    void tryRemove();
    void refreshMouseRegion();
    void refreshGrabbedKeys();
    void handleTouchEvent(QTouchEvent *e);
    // An item position in screen pixels in the logical pixels of the surface (output scale)
    QPointF surfacePosition(const QPointF &itemPosition) const;

    void setTitle(QString title);
    void updatePolicyApplicationId();

    QString m_title;
    qint64 m_processId;
    QString m_policyApplicationId;
    int m_windowId;
    QString m_category;
    bool m_delayRemove:1;
    bool m_windowClosed:1;
    bool m_removePosted:1;
    bool m_mouseRegionValid:1;
    bool m_interceptingTouch:1;
    bool m_mapped : 1;
    bool m_focusOnTouch : 1;
    QVariant m_data;
    QRegion m_mouseRegion;
    QList<int> m_grabbedKeys;
    struct {
        QWaylandSurface *oldFocus;
        QList<int> keys;
    } m_pressedGrabbedKeys;
    QVector<QQuickItem *> m_refs;
    QRectF m_sourceRect;
    qreal m_bufferScale;
    int m_contentRotation;
    uint m_notificationMode;
    QPointer<QWaylandXdgToplevel> m_topLevel;
    QVariantMap m_windowProperties;
    QWaylandXdgPopup *m_popup;
};

#endif // LIPSTICKCOMPOSITORWINDOW_H
