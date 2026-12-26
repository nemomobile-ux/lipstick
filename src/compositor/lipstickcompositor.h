/***************************************************************************
**
** Copyright (c) 2013 - 2023 Jolla Ltd.
** Copyright (c) 2019 - 2020 Open Mobile Platform LLC.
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

#ifndef LIPSTICKCOMPOSITOR_H
#define LIPSTICKCOMPOSITOR_H

#include <QQuickWindow>
#include "lipstickglobal.h"
#include "homeapplication.h"
#include <QQmlParserStatus>
#include <QWaylandQuickCompositor>
#include <QWaylandQuickOutput>
#include <QWaylandXdgShell>
#include <QWaylandQtWindowManager>
#include <QQmlComponent>
#include <QWaylandClient>
#include <QWaylandSurface>
#include <QPointer>
#include <QTimer>
#include <MDConfItem>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <timed-qt5/interface>
#include <timed-qt5/exception>
#include <timed-qt5/event-declarations.h>
#else
#include <timed-qt6/interface>
#include <timed-qt6/exception>
#include <timed-qt6/event-declarations.h>
#endif
class WindowModel;
class LipstickCompositorWindow;
class LipstickCompositorProcWindow;
class QOrientationSensor;
class LipstickRecorderManager;
class XdgActivationManager;
class QMceNameOwner;
#include "lipstickkeymap.h"

struct QueuedSetUpdatesEnabledCall
{
    QueuedSetUpdatesEnabledCall(const QDBusConnection &connection, const QDBusMessage &message, bool enable)
    : m_connection(connection)
    , m_message(message)
    , m_enable(enable)
    {
    }

    QDBusConnection m_connection;
    QDBusMessage m_message;
    bool m_enable;
};

struct QueuedFileServiceCall
{
    QueuedFileServiceCall()
        : m_connection(QDBusConnection::sessionBus())
    {
    }

    QueuedFileServiceCall(const QDBusConnection &connection, const QDBusMessage &message)
        : m_connection(connection)
        , m_message(message)
    {
    }

    QDBusConnection m_connection;
    QDBusMessage m_message;
};

class LIPSTICK_EXPORT LipstickCompositor
#ifndef LIPSTICK_UNIT_TEST_STUB
        : public QWaylandQuickCompositor
#endif
        , public QDBusContext

{
    Q_OBJECT

    Q_PROPERTY(int windowCount READ windowCount NOTIFY windowCountChanged)
    Q_PROPERTY(int ghostWindowCount READ ghostWindowCount NOTIFY ghostWindowCountChanged)
    Q_PROPERTY(bool homeActive READ homeActive WRITE setHomeActive NOTIFY homeActiveChanged)
    Q_PROPERTY(bool sessionActive READ sessionActive NOTIFY sessionActiveChanged)
    Q_PROPERTY(bool debug READ debug CONSTANT)
    Q_PROPERTY(int topmostWindowId READ topmostWindowId WRITE setTopmostWindowId NOTIFY topmostWindowIdChanged)
    Q_PROPERTY(Qt::ScreenOrientation topmostWindowOrientation READ topmostWindowOrientation WRITE setTopmostWindowOrientation NOTIFY topmostWindowOrientationChanged)
    Q_PROPERTY(Qt::ScreenOrientation screenOrientation READ screenOrientation WRITE setScreenOrientation NOTIFY screenOrientationChanged)
    Q_PROPERTY(Qt::ScreenOrientation sensorOrientation READ sensorOrientation NOTIFY sensorOrientationChanged)
    Q_PROPERTY(QObject* clipboard READ clipboard CONSTANT)
    Q_PROPERTY(QVariant orientationLock READ orientationLock NOTIFY orientationLockChanged)
    Q_PROPERTY(bool displayDimmed READ displayDimmed NOTIFY displayDimmedChanged)
    Q_PROPERTY(bool completed READ completed NOTIFY completedChanged)
    Q_PROPERTY(bool synthesizeBackEvent READ synthesizeBackEvent WRITE setSynthesizeBackEvent NOTIFY synthesizeBackEventChanged)
    Q_PROPERTY(QQuickWindow *quickWindow READ quickWindow CONSTANT)
    Q_PROPERTY(bool ambientSupported READ ambientSupported CONSTANT)
    Q_PROPERTY(bool ambientEnabled READ ambientEnabled WRITE setAmbientEnabled NOTIFY ambientEnabledChanged)
    Q_PROPERTY(bool displayAmbient READ displayAmbient NOTIFY displayAmbientChanged)
    Q_PROPERTY(LipstickKeymap *keymap READ keymap WRITE setKeymap NOTIFY keymapChanged)

public:
    LipstickCompositor();
    ~LipstickCompositor();

    static LipstickCompositor *instance();

    // The default output scale for a screen without the dconf key /lipstick/screen/primary/scale
    static int defaultOutputScale(qreal physicalDotsPerInch);
    // A size in screen pixels (window items, the output) in the logical pixels of the clients
    QSize clientSize(const QSize &screenSize) const;

    bool openUrl(QWaylandClient *client, const QUrl &url);
    void retainedSelectionReceived(QMimeData *mimeData) Q_DECL_OVERRIDE;

    int windowCount() const;
    int ghostWindowCount() const;

    bool homeActive() const;
    void setHomeActive(bool);
    bool sessionActive() const;

    int topmostWindowId() const { return m_topmostWindowId; }
    void setTopmostWindowId(int id);

    QString privateTopmostWindowPolicyApplicationId() const { return m_topmostWindowPolicyApplicationId; }

    Qt::ScreenOrientation topmostWindowOrientation() const { return m_topmostWindowOrientation; }
    void setTopmostWindowOrientation(Qt::ScreenOrientation topmostWindowOrientation);

    Qt::ScreenOrientation screenOrientation() const { return m_screenOrientation; }
    void setScreenOrientation(Qt::ScreenOrientation screenOrientation);

    Qt::ScreenOrientation sensorOrientation() const { return m_sensorOrientation; }

    QVariant orientationLock() const { return m_orientationLock->value("dynamic"); }

    bool displayDimmed() const;

    QObject *clipboard() const;

    bool debug() const;

    Q_INVOKABLE QObject *windowForId(int) const;
    Q_INVOKABLE void closeClientForWindowId(int);
    Q_INVOKABLE void clearKeyboardFocus();
    Q_INVOKABLE void setDisplayOff();
    Q_INVOKABLE QVariant settingsValue(const QString &key, const QVariant &defaultValue = QVariant()) const
    {
        return (key == "orientationLock") ? m_orientationLock->value(defaultValue)
                                          : MDConfItem("/lipstick/" + key).value(defaultValue);
    }
    Q_INVOKABLE void openUrl(const QString &url)
    {
        openUrl(QUrl(url));
    }
    Q_INVOKABLE bool openUrl(const QUrl &url);
    void activateServiceOwner(const QString &service);
    void checkMimeSupported(const QString &mimeType, const QDBusMessage &message,
                            const QDBusConnection &connection);
    void checkUrlSupported(const QString &url, const QDBusMessage &message,
                           const QDBusConnection &connection);
    void respondSupportCheck(uint requestId, bool supported);


    LipstickCompositorProcWindow *mapProcWindow(const QString &title, const QString &category, const QRect &);
    LipstickCompositorProcWindow *mapProcWindow(const QString &title, const QString &category, const QRect &,
                                                QQuickItem *rootItem);

    QWaylandSurface *surfaceForId(int) const;
    int windowIdForLink(int, uint) const;

    bool completed();

    bool synthesizeBackEvent() const;
    void setSynthesizeBackEvent(bool enable);

    void setUpdatesEnabledNow(bool enabled, bool inAmbientMode = false);

    bool ambientSupported() const;
    void setAmbientEnabled(bool enabled);
    bool ambientEnabled() const { return m_ambientModeEnabled; }
    Q_INVOKABLE void setAmbientUpdatesEnabled(bool enabled);

    bool displayAmbient() const;
    Q_INVOKABLE void setUpdatesEnabled(bool enabled, bool inAmbientMode = false);
    LipstickCompositorWindow *createView(QWaylandSurface *surf);

    LipstickKeymap *keymap() const;
    void setKeymap(LipstickKeymap *keymap);

    QQuickWindow *quickWindow() { return m_window; }

protected:
    void timerEvent(QTimerEvent *e) Q_DECL_OVERRIDE;
    bool event(QEvent *e) Q_DECL_OVERRIDE;
    void sendKeyEvent(QEvent::Type type, Qt::Key key, quint32 nativeScanCode);
    QWaylandKeyboard *createKeyboardDevice(QWaylandSeat *seat) override;
    QWaylandTouch *createTouchDevice(QWaylandSeat *seat) override;

signals:
    void windowAdded(QObject *window);
    void windowRemoved(QObject *window);
    void windowRaised(QObject *window);
    void windowLowered(QObject *window);
    void windowHidden(QObject *window);

    void windowCountChanged();
    void ghostWindowCountChanged();

    void availableWinIdsChanged();

    void homeActiveChanged();
    void directRenderingActiveChanged();
    void sessionActiveChanged();
    void topmostWindowIdChanged();
    void privateTopmostWindowProcessIdChanged(int pid);
    void privateTopmostWindowPolicyApplicationIdChanged(QString applicationId);
    void topmostWindowOrientationChanged();
    void screenOrientationChanged();
    void sensorOrientationChanged();
    void orientationLockChanged();
    void displayDimmedChanged();

    void displayAmbientEntered();
    void displayAmbientLeft();
    // Display entered/left ambient mode.
    void displayAmbientChanged();
    // Update the screen in ambient mode.
    void displayAmbientUpdate();

    void displayOn();
    void displayOff();
    void displayAboutToBeOn();
    void displayAboutToBeOff();

    void ambientEnabledChanged();

    void completedChanged();
    void synthesizeBackEventChanged();
    void keymapChanged();

    void showUnlockScreen();

    void openUrlRequested(const QUrl &url);
    void checkMimeSupportedRequested(uint requestId, const QString &mimeType);
    void checkUrlSupportedRequested(uint requestId, const QUrl &url);

public slots:
    uint privateGetSetupActions() const {
        /* Lipstick acquires graphics resources already in
         * QGuiApplication construction phase and there is
         * no practical way to delay this -> we need to return
         * no-op from this method call handler and ensure that
         * android compositor gets started by other means like
         * by using suitable ExecStartPre=dummy_compositor
         * command from lipstick.service file.
         */
        enum {
            CompositorActionNone = 0,
            CompositorActionStopHwc = (1<<0),
            CompositorActionStartpHwc = (1<<1),
            CompositorActionRestartpHwc = (1<<2),
        };
        return CompositorActionNone;
    }
    int privateTopmostWindowProcessId() const { return m_topmostWindowProcessId; }

private slots:
    void onHasContentChanged();
    void updateKeymap();
    void surfaceTitleChanged();
    void surfaceSetFullScreen(QWaylandOutput *output);
    void surfaceDamaged(const QRegion &);
    void windowSwapped();
    void windowObjectDestroyed();
    void windowPropertyChanged(const QString &);
    void reactOnDisplayStateChanges(TouchScreen::DisplayState oldState, TouchScreen::DisplayState newState);
    void homeApplicationAboutToDestroy();
    void setScreenOrientationFromSensor();
    void clipboardDataChanged();
    void onVisibleChanged(bool visible);
    void initialize();
    void processQueuedSetUpdatesEnabledCalls();

    void onToplevelCreated(QWaylandXdgToplevel * topLevel, QWaylandXdgSurface * shellSurface);
    void onPopupCreated(QWaylandXdgPopup *popup, QWaylandXdgSurface *shellSurface);

    void onWindowActivated();
    void onActivationRequested(QWaylandSurface *surface);
    void onToplevelMaximized();
    void updateOutputScale();

#ifdef UNIT_TEST
    friend class Ut_NotificationFeedbackPlayer;
    friend class Ut_NotificationPreviewPresenter;
    friend class Ut_LipstickCompositor;
#endif

private:
    friend class LipstickCompositorWindow;
    friend class LipstickCompositorProcWindow;
    friend class WindowModel;
    friend class WindowProperty;
    friend class NotificationPreviewPresenter;
    friend class NotificationFeedbackPlayer;

    void surfaceMapped(QWaylandSurface *surface);
    void surfaceUnmapped(QWaylandSurface *surface);
    void surfaceUnmapped(LipstickCompositorWindow *item);

    void windowAdded(int);
    void windowRemoved(int);
    void windowDestroyed(LipstickCompositorWindow *item);
    void readContent();
    void surfaceCommitted();
    void onSurfaceCreated(QWaylandSurface *surface);
    // canActivate: the app that opens the URL may come to the front (xdg-activation token for the portal)
    bool openUrl(const QUrl &url, bool canActivate);

    void scheduleAmbientUpdate();
    void activateLogindSession();
    void takeLogindSessionControl();

    static LipstickCompositor *m_instance;

    int m_totalWindowCount;
    QHash<int, LipstickCompositorWindow *> m_mappedSurfaces;
    QHash<int, LipstickCompositorWindow *> m_windows;

    int m_nextWindowId;
    QList<WindowModel *> m_windowModels;

    bool m_homeActive;
    bool m_sessionActive;

    int m_topmostWindowId;
    int m_topmostWindowProcessId;
    QString m_topmostWindowPolicyApplicationId;
    Qt::ScreenOrientation m_topmostWindowOrientation;
    Qt::ScreenOrientation m_screenOrientation;
    Qt::ScreenOrientation m_sensorOrientation;
    QOrientationSensor* m_orientationSensor;
    QPointer<QMimeData> m_retainedSelection;
    MDConfItem *m_orientationLock;
    MDConfItem *m_outputScale;
    bool m_updatesEnabled;
    bool m_completed;
    bool m_synthesizeBackEvent;
    int m_onUpdatesDisabledUnfocusedWindowId;
    LipstickRecorderManager *m_recorder;
    XdgActivationManager *m_xdgActivation;
    bool m_fakeRepaintTriggered;
    QQuickWindow *m_window;
    QWaylandOutput *m_output;
    QWaylandXdgShell *m_xdgShell;
    QWaylandQtWindowManager *m_wm;

    Maemo::Timed::Interface *m_timedDbus;
    bool m_ambientModeEnabled;

    QList<QueuedSetUpdatesEnabledCall> m_queuedSetUpdatesEnabledCalls;
    QHash<uint, QueuedFileServiceCall> m_queuedFileServiceCalls;
    uint m_nextFileServiceCallId;
    QMceNameOwner *m_mceNameOwner;

    QString m_logindSession;
    uint m_sessionActivationTries;

    LipstickKeymap *m_keymap = nullptr;
};

#endif // LIPSTICKCOMPOSITOR_H
