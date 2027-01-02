/***************************************************************************
**
** Copyright (c) 2013 - 2019 Jolla Ltd.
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


#include <QWaylandSeat>
#include <QWaylandKeymap>
#include <QWaylandXdgDecorationManagerV1>
#include "lipstickkeymap.h"
#include <QDesktopServices>
#include <QtSensors/QOrientationSensor>
#include <QClipboard>
#include <QMetaMethod>
#include <QSettings>
#include <QMimeData>
#include <QVariantList>
#include <QDBusConnectionInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QFile>
#include <QtGui/qpa/qplatformnativeinterface.h>
#include "homeapplication.h"
#include "touchscreen/touchscreen.h"
#include "windowmodel.h"
#include "lipstickcompositorprocwindow.h"
#include "lipstickcompositor.h"
#include "lipstickcompositoradaptor.h"
#include "fileserviceadaptor.h"
#include "lipsticksettings.h"
#include "lipstickrecorder.h"
#include "lipstickfractionalscale.h"
#include "lipstickxdgactivation.h"
#include "lipstickinputdevices.h"
#include <qpa/qwindowsysteminterface.h>
#include "logging.h"
#include <private/qguiapplication_p.h>
#include <QtGui/qpa/qplatformintegration.h>
#include <QWaylandQuickShellSurfaceItem>
#include <QScreen>
#include <wayland-server-core.h>

#include <mce/dbus-names.h>
#include <mce/mode-names.h>
#include <qmcenameowner.h>
#include <dbus/dbus-protocol.h>
#include <sys/types.h>
#include <systemd/sd-bus.h>
#include <systemd/sd-login.h>
#include <unistd.h>

#define MCE_DISPLAY_LPM_SET_SUPPORTED "set_lpm_supported"

namespace {
const int FileServiceRequestTimeout = 30 * 1000;

bool debuggingCompositorHandover()
{
    static int debugging = -1;
    if (debugging < 0) {
        const QByteArray raw(qgetenv("DEBUG_COMPOSITOR_HANDOVER"));
        const QString env(QString::fromLocal8Bit(raw));
        debugging = env.startsWith('y');
    }
    return debugging > 0;
}
}

LipstickCompositor *LipstickCompositor::m_instance = 0;

LipstickCompositor::LipstickCompositor()
    : m_totalWindowCount(0)
    , m_nextWindowId(1)
    , m_homeActive(true)
    , m_sessionActive(false)
    , m_topmostWindowId(0)
    , m_topmostWindowProcessId(0)
    , m_topmostWindowOrientation(Qt::PrimaryOrientation)
    , m_screenOrientation(Qt::PrimaryOrientation)
    , m_sensorOrientation(Qt::PrimaryOrientation)
    , m_retainedSelection(0)
    , m_updatesEnabled(true)
    , m_completed(false)
    , m_synthesizeBackEvent(true)
    , m_onUpdatesDisabledUnfocusedWindowId(0)
    , m_xdgActivation(nullptr)
    , m_fakeRepaintTriggered(false)
    , m_ambientModeEnabled(false)
    , m_queuedSetUpdatesEnabledCalls()
    , m_nextFileServiceCallId(1)
    , m_mceNameOwner(new QMceNameOwner(this))
    , m_sessionActivationTries(0)
{
    m_window = new QQuickWindow();
    const QSize screenSize = QGuiApplication::primaryScreen()
            ? QGuiApplication::primaryScreen()->size()
            : QSize();
    if (screenSize.isValid())
        m_window->setGeometry(QRect(QPoint(0, 0), screenSize));

    if (debuggingCompositorHandover()) {
        m_window->setColor(Qt::magenta);
    } else {
        m_window->setColor(Qt::black);
    }

    QWaylandQuickOutput *output = new QWaylandQuickOutput(this, m_window);
    output->setSizeFollowsWindow(true);
    // windowSwapped() sends the frame callbacks, only to windows on screen.
    output->setAutomaticFrameCallback(false);
    m_output = output;
    connect(m_window, &QQuickWindow::frameSwapped, this, &LipstickCompositor::windowSwapped);
    connect(this, &QWaylandCompositor::surfaceCreated, this, &LipstickCompositor::onSurfaceCreated);

    m_window->show();

    m_xdgShell = new QWaylandXdgShell(this);
    connect(m_xdgShell, &QWaylandXdgShell::toplevelCreated, this, &LipstickCompositor::onToplevelCreated);
    connect(m_xdgShell, &QWaylandXdgShell::popupCreated, this, &LipstickCompositor::onPopupCreated);

    // Clients that support xdg-decoration (Qt, foot, SDL) draw no title bar: lipstick draws none either, like phoc.
    // The extension has no constructor that takes the compositor, so queue the Polish event that initializes it.
    QWaylandXdgDecorationManagerV1 *decorationManager = new QWaylandXdgDecorationManagerV1();
    decorationManager->setParent(this);
    decorationManager->setExtensionContainer(this);
    decorationManager->setPreferredMode(QWaylandXdgToplevel::ServerSideDecoration);
    QCoreApplication::postEvent(decorationManager, new QEvent(QEvent::Polish));

    m_wm = new QWaylandQtWindowManager(this);
    connect(m_wm, &QWaylandQtWindowManager::openUrl, this,
            [this](QWaylandClient* client, const QUrl& url) {
                this->openUrl(client, url);
            });

    QGuiApplication::primaryScreen()->handle()->setPowerState(QPlatformScreen::PowerStateOn);

    setRetainedSelectionEnabled(true);

    if (m_instance) qFatal("LipstickCompositor: Only one compositor instance per process is supported");
    m_instance = this;

    m_orientationLock = new MDConfItem("/lipstick/orientationLock", this);
    connect(m_orientationLock, SIGNAL(valueChanged()), SIGNAL(orientationLockChanged()));

    // Load legacy settings from the config file and delete it from there
    QSettings legacySettings("nemomobile", "lipstick");
    QString legacyOrientationKey("Compositor/orientationLock");
    if (legacySettings.contains(legacyOrientationKey)) {
        m_orientationLock->set(legacySettings.value(legacyOrientationKey));
        legacySettings.remove(legacyOrientationKey);
    }

    connect(m_window, SIGNAL(visibleChanged(bool)), this, SLOT(onVisibleChanged(bool)));
    if (HomeApplication::instance()) {
        QObject::connect(HomeApplication::instance(), SIGNAL(aboutToDestroy()), this, SLOT(homeApplicationAboutToDestroy()));
    }
    connect(this->quickWindow(), &QQuickWindow::afterRendering, this, &LipstickCompositor::readContent, Qt::DirectConnection);

    m_orientationSensor = new QOrientationSensor(this);
    QObject::connect(m_orientationSensor, SIGNAL(readingChanged()), this, SLOT(setScreenOrientationFromSensor()));
    if (!m_orientationSensor->connectToBackend()) {
        qWarning() << "Could not connect to the orientation sensor backend";
    } else {
        if (!m_orientationSensor->start())
            qWarning() << "Could not start the orientation sensor";
    }
    if (HomeApplication::instance()) {
        emit HomeApplication::instance()->homeActiveChanged();
    }

    QDesktopServices::setUrlHandler("http", this, "openUrl");
    QDesktopServices::setUrlHandler("https", this, "openUrl");
    QDesktopServices::setUrlHandler("mailto", this, "openUrl");

    connect(QGuiApplication::clipboard(), SIGNAL(dataChanged()), SLOT(clipboardDataChanged()));

    m_timedDbus = new Maemo::Timed::Interface();
    if( !m_timedDbus->isValid() )
    {
        qWarning() << "invalid dbus interface:" << m_timedDbus->lastError();
    }

    QTimer::singleShot(0, this, SLOT(initialize()));

    m_recorder = new LipstickRecorderManager(this);
    new FractionalScaleManager(this, m_output);
    m_xdgActivation = new XdgActivationManager(this);
    connect(m_xdgActivation, &XdgActivationManager::activationRequested,
            this, &LipstickCompositor::onActivationRequested);

    // Like the scale of a monitor in phoc, mutter or KWin. Clients draw with it; lipstick's own window and its QML
    // stay in screen pixels.
    m_outputScale = new MDConfItem("/lipstick/screen/primary/scale", this);
    connect(m_outputScale, &MDConfItem::valueChanged, this, &LipstickCompositor::updateOutputScale);
    updateOutputScale();

    QObject::connect(m_mceNameOwner, &QMceNameOwner::validChanged,
                     this, &LipstickCompositor::processQueuedSetUpdatesEnabledCalls);
    QObject::connect(m_mceNameOwner, &QMceNameOwner::nameOwnerChanged,
                     this, &LipstickCompositor::processQueuedSetUpdatesEnabledCalls);

    setUpdatesEnabledNow(false);
}

static inline bool displayStateIsDimmed(TouchScreen::DisplayState state)
{
    return state == TouchScreen::DisplayDimmed;
}

static bool displayStateIsOn(TouchScreen::DisplayState state)
{
    return state == TouchScreen::DisplayOn || state == TouchScreen::DisplayDimmed;
}

LipstickCompositor::~LipstickCompositor()
{
    // ~QWindow can a call into onVisibleChanged and QWaylandCompositor after we
    // are destroyed, so disconnect it.
    disconnect(m_window, SIGNAL(visibleChanged(bool)), this, SLOT(onVisibleChanged(bool)));

    delete m_timedDbus;

    m_instance = nullptr;
}

LipstickCompositor *LipstickCompositor::instance()
{
    return m_instance;
}

void LipstickCompositor::homeApplicationAboutToDestroy()
{
    m_window->hide();
    m_window->releaseResources();

    // When destroying LipstickCompositor ~QQuickWindow() is called after
    // ~QWaylandQuickCompositor(), so changes to the items in the window may end
    // up calling code such as LipstickCompositorWindow::handleTouchCancel(),
    // which will try to use the compositor, at that point not usable anymore.
    // So delete all the windows here.
    auto windows = m_windows.values();
    m_windows.clear();
    for (auto *w : windows) {
        delete w;
    }

    m_instance = 0;
    delete this;
}


void LipstickCompositor::onVisibleChanged(bool visible)
{
    if (!visible) {
        m_output->sendFrameCallbacks();
    }
}

static LipstickCompositorWindow *surfaceWindow(QWaylandSurface *surface)
{
    return surface->views().isEmpty() ? 0 : static_cast<LipstickCompositorWindow *>(surface->views().first()->renderObject());
}

void LipstickCompositor::onToplevelCreated(QWaylandXdgToplevel * topLevel, QWaylandXdgSurface * shellSurface)
{
    QWaylandSurface *surface = shellSurface->surface();
    LipstickCompositorWindow *window = surfaceWindow(surface);
    if (!window)
        window = createView(surface);

    if(window) {
        window->setTopLevel(topLevel);
        connect(topLevel, &QWaylandXdgToplevel::titleChanged, this, &LipstickCompositor::surfaceTitleChanged);
        connect(topLevel, &QWaylandXdgToplevel::setFullscreen, this, &LipstickCompositor::surfaceSetFullScreen);
        connect(topLevel, &QWaylandXdgToplevel::activatedChanged, this, &LipstickCompositor::onWindowActivated);
        connect(topLevel, &QWaylandXdgToplevel::setMaximized, this, &LipstickCompositor::onToplevelMaximized);
        // An app that leaves fullscreen is maximized again.
        connect(topLevel, &QWaylandXdgToplevel::unsetFullscreen, this, &LipstickCompositor::onToplevelMaximized);

        // Like phoc, start the window maximized at the screen size, before its first buffer: GTK and libadwaita
        // apps then drop their shadows, rounded corners and resize borders.
        topLevel->sendMaximized(clientSize(m_output->geometry().size()));
    }
}

void LipstickCompositor::onPopupCreated(QWaylandXdgPopup *popup, QWaylandXdgSurface *shellSurface)
{
    QWaylandSurface *surface = shellSurface->surface();
    LipstickCompositorWindow *window = surfaceWindow(surface);

    if (!window)
        window = createView(surface);

    window->setPopup(popup);

    // A popup (menu, tooltip) is drawn on top of its parent window, not as a window of its own. Its position is
    // relative to the parent's window geometry; both surfaces may have client-side shadows around that geometry.
    QWaylandXdgSurface *parentXdgSurface = popup->parentXdgSurface();
    LipstickCompositorWindow *parentWindow = parentXdgSurface ? surfaceWindow(parentXdgSurface->surface()) : nullptr;
    if (parentWindow) {
        window->setParentItem(parentWindow);
        // The positions are in the logical pixels of the client, the item in screen pixels.
        const QPoint position = parentXdgSurface->windowGeometry().topLeft() + popup->unconstrainedPosition()
                - shellSurface->windowGeometry().topLeft();
        window->setPosition(position * m_output->scaleFactor());
    }

    connect(popup, &QWaylandXdgPopup::destroyed, window, &QObject::deleteLater);
}

void LipstickCompositor::onWindowActivated()
{
    LipstickCompositorWindow *window = qobject_cast<LipstickCompositorWindow *>(sender());

    if(window && window->activated()) {
        emit windowRaised(window);
    }
}

// The home screen brings the window to the front (windowRaised), as when the user picks it in the switcher
void LipstickCompositor::onActivationRequested(QWaylandSurface *surface)
{
    LipstickCompositorWindow *window = surfaceWindow(surface);
    if (window) {
        emit windowRaised(window);
    }
}

// A notification tap: the app that handles the action comes to the front, as GNOME Shell activates the app
void LipstickCompositor::activateServiceOwner(const QString &service)
{
    QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
    if (!bus) {
        return;
    }
    const QDBusReply<uint> pid = bus->servicePid(service);
    if (!pid.isValid()) {
        return;
    }
    LipstickCompositorWindow *newest = nullptr;
    for (LipstickCompositorWindow *window : std::as_const(m_mappedSurfaces)) {
        if (window->processId() == pid.value() && !window->m_popup
                && (!newest || window->windowId() > newest->windowId())) {
            newest = window;
        }
    }
    if (newest) {
        emit windowRaised(newest);
    }
}

void LipstickCompositor::onToplevelMaximized()
{
    QWaylandXdgToplevel *toplevel = qobject_cast<QWaylandXdgToplevel *>(sender());
    if (!toplevel) {
        return;
    }

    QWaylandSurface *surface = toplevel->xdgSurface()->surface();
    LipstickCompositorWindow *window = surfaceWindow(surface);

    if (!window)
        return;

    QRect geom = m_output->geometry();

    window->setPosition(geom.topLeft());
    window->setSize(window->rotatedSize(geom.size()));

    toplevel->sendMaximized(clientSize(window->rotatedSize(geom.size())));
}

int LipstickCompositor::defaultOutputScale(qreal physicalDotsPerInch)
{
    // As mutter: 2 from 192 dpi up (PinePhone 268 dpi), 1 below (laptops, the VM)
    return physicalDotsPerInch >= 192 ? 2 : 1;
}

QSize LipstickCompositor::clientSize(const QSize &screenSize) const
{
    return screenSize / m_output->scaleFactor();
}

void LipstickCompositor::updateOutputScale()
{
    int scale = m_outputScale->value().toInt();
    if (scale < 1) {
        QScreen *screen = QGuiApplication::primaryScreen();
        scale = defaultOutputScale(screen ? screen->physicalDotsPerInch() : 0);
    }
    if (m_output->scaleFactor() == scale) {
        return;
    }
    qCDebug(lcLipstickCoreLog) << "Output scale" << scale;
    m_output->setScaleFactor(scale);

    // The windows get the new logical size (maximized and fullscreen windows keep their state)
    for (LipstickCompositorWindow *window : std::as_const(m_windows)) {
        QWaylandXdgToplevel *topLevel = window->m_topLevel;
        if (topLevel && (topLevel->maximized() || topLevel->fullscreen())) {
            topLevel->sendConfigure(clientSize(window->rotatedSize(m_output->geometry().size())),
                                    topLevel->states());
        }
    }
}

void LipstickCompositor::onSurfaceCreated(QWaylandSurface *surface)
{
    // Windows are created for xdg_toplevel and xdg_popup surfaces only (onToplevelCreated, onPopupCreated).
    connect(surface, SIGNAL(hasContentChanged()), this, SLOT(onHasContentChanged()));
    connect(surface, SIGNAL(damaged(QRegion)), this, SLOT(surfaceDamaged(QRegion)));
}

// A Qt app gives its links to lipstick (qt_windowmanager.open_url) instead of the portal
bool LipstickCompositor::openUrl(QWaylandClient *client, const QUrl &url)
{
    const bool canActivate = client && m_xdgActivation->clientHasKeyboardFocus(client->client());
    return openUrl(url, canActivate);
}

// A link in lipstick itself, which the user tapped
bool LipstickCompositor::openUrl(const QUrl &url)
{
    return openUrl(url, true);
}

bool LipstickCompositor::openUrl(const QUrl &url, bool canActivate)
{
    if (isSignalConnected(QMetaMethod::fromSignal(&LipstickCompositor::openUrlRequested))) {
        emit openUrlRequested(url);
        return true;
    }

    // No home screen handles the URL: ask xdg-desktop-portal, as a Qt app does on other desktops. The portal opens
    // the default application of the scheme or file type (mimeapps.list, MimeType in the desktop files).
    // The portal starts the app with the token (XDG_ACTIVATION_TOKEN); the app gives it back to bring its window to
    // the front, also when it runs already
    QVariantMap options;
    options.insert(QStringLiteral("activation_token"), m_xdgActivation->newToken(canActivate));
    // OpenURI refuses file:// URLs; a local file goes to OpenFile as an open file descriptor.
    QDBusMessage message;
    if (url.isLocalFile()) {
        QFile file(url.toLocalFile());
        if (!file.open(QIODevice::ReadOnly)) {
            qWarning() << "Cannot open" << url << ":" << file.errorString();
            return false;
        }
        message = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"),
                                                 QStringLiteral("/org/freedesktop/portal/desktop"),
                                                 QStringLiteral("org.freedesktop.portal.OpenURI"),
                                                 QStringLiteral("OpenFile"));
        // The message keeps its own copy of the descriptor, so the file may close here
        message << QString() << QVariant::fromValue(QDBusUnixFileDescriptor(file.handle())) << options;
    } else {
        message = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"),
                                                 QStringLiteral("/org/freedesktop/portal/desktop"),
                                                 QStringLiteral("org.freedesktop.portal.OpenURI"),
                                                 QStringLiteral("OpenURI"));
        message << QString() << url.toString() << options;
    }
    QDBusPendingCallWatcher *watcher
            = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [url](QDBusPendingCallWatcher *call) {
        if (call->isError())
            qWarning() << "Cannot open" << url << "with xdg-desktop-portal:" << call->error().message();
        call->deleteLater();
    });
    return true;
}

void LipstickCompositor::checkMimeSupported(const QString &mimeType, const QDBusMessage &message,
                                            const QDBusConnection &connection)
{
    if (!isSignalConnected(QMetaMethod::fromSignal(&LipstickCompositor::checkMimeSupportedRequested))) {
        connection.send(message.createReply(QVariantList() << false));
        return;
    }

    const uint requestId = m_nextFileServiceCallId++;
    if (m_nextFileServiceCallId == 0)
        m_nextFileServiceCallId = 1;

    m_queuedFileServiceCalls.insert(requestId, QueuedFileServiceCall(connection, message));
    QTimer::singleShot(FileServiceRequestTimeout, this, [this, requestId]() {
        respondSupportCheck(requestId, false);
    });
    emit checkMimeSupportedRequested(requestId, mimeType);
}

void LipstickCompositor::respondSupportCheck(uint requestId, bool supported)
{
    if (!m_queuedFileServiceCalls.contains(requestId))
        return;

    const QueuedFileServiceCall queued = m_queuedFileServiceCalls.take(requestId);
    queued.m_connection.send(queued.m_message.createReply(QVariantList() << supported));
}

void LipstickCompositor::checkUrlSupported(const QString &url, const QDBusMessage &message,
                                           const QDBusConnection &connection)
{
    if (!isSignalConnected(QMetaMethod::fromSignal(&LipstickCompositor::checkUrlSupportedRequested))) {
        connection.send(message.createReply(QVariantList() << false));
        return;
    }

    const uint requestId = m_nextFileServiceCallId++;
    if (m_nextFileServiceCallId == 0)
        m_nextFileServiceCallId = 1;

    m_queuedFileServiceCalls.insert(requestId, QueuedFileServiceCall(connection, message));
    QTimer::singleShot(FileServiceRequestTimeout, this, [this, requestId]() {
        respondSupportCheck(requestId, false);
    });
    emit checkUrlSupportedRequested(requestId, QUrl(url));
}

QWaylandKeyboard *LipstickCompositor::createKeyboardDevice(QWaylandSeat *seat)
{
    return new LipstickKeyboard(seat);
}

QWaylandTouch *LipstickCompositor::createTouchDevice(QWaylandSeat *seat)
{
    return new LipstickTouch(seat);
}

void LipstickCompositor::retainedSelectionReceived(QMimeData *mimeData)
{
    if (!m_retainedSelection)
        m_retainedSelection = new QMimeData;

    // Make a copy to allow QClipboard to take ownership of our data
    m_retainedSelection->clear();
    foreach (const QString &format, mimeData->formats())
        m_retainedSelection->setData(format, mimeData->data(format));

    QGuiApplication::clipboard()->setMimeData(m_retainedSelection.data());
}

int LipstickCompositor::windowCount() const
{
    return m_mappedSurfaces.count();
}

int LipstickCompositor::ghostWindowCount() const
{
    return m_totalWindowCount - windowCount();
}

bool LipstickCompositor::homeActive() const
{
    return m_homeActive;
}

bool LipstickCompositor::sessionActive() const
{
    return m_sessionActive;
}

void LipstickCompositor::setHomeActive(bool a)
{
    if (a == m_homeActive)
        return;

    m_homeActive = a;

    emit homeActiveChanged();
    emit HomeApplication::instance()->homeActiveChanged();
}

bool LipstickCompositor::debug() const
{
    static enum { Yes, No, Unknown } status = Unknown;
    if (status == Unknown) {
        QByteArray v = qgetenv("LIPSTICK_COMPOSITOR_DEBUG");
        bool value = !v.isEmpty() && v != "0" && v != "false";
        if (value) status = Yes;
        else status = No;
    }
    return status == Yes;
}

QObject *LipstickCompositor::windowForId(int id) const
{
    QObject *window = m_windows.value(id, NULL);
    return window;
}

void LipstickCompositor::closeClientForWindowId(int id)
{
    LipstickCompositorWindow *window = m_windows.value(id, 0);

    if (!window || !window->surface()) {
        return;
    }

    // The standard close request: GTK, Qt, Kirigami and other apps close the window and quit with their last
    // window, and may still ask to save first. Only Qt apps bind the Qt window manager extension.
    QWaylandXdgToplevel *topLevel = window->topLevel();
    if (topLevel) {
        topLevel->sendClose();
    } else {
        QWaylandQtWindowManager *wmExtension = QWaylandQtWindowManager::findIn(this);
        if (wmExtension)
            wmExtension->sendQuitMessage(window->surface()->client());
        else
            window->surface()->client()->close();
    }
}

QWaylandSurface *LipstickCompositor::surfaceForId(int id) const
{
    LipstickCompositorWindow *window = m_windows.value(id, 0);
    return window ? window->surface() : 0;
}

int LipstickCompositor::windowIdForLink(int siblingId, uint link) const
{
    if (LipstickCompositorWindow *sibling = m_windows.value(siblingId)) {
        for (LipstickCompositorWindow *window : m_windows) {
            QWaylandSurface *windowSurface = window->surface();

            if (windowSurface
                    && sibling->processId() == window->processId()
                    && window->windowProperties().value("WINID", uint(0)).toUInt() == link) {
                return window->windowId();
            }
        }
    }

    return 0;
}

bool LipstickCompositor::completed()
{
    return m_completed;
}

bool LipstickCompositor::synthesizeBackEvent() const
{
    return m_synthesizeBackEvent;
}

void LipstickCompositor::setSynthesizeBackEvent(bool enable)
{
    if (enable != m_synthesizeBackEvent) {
        m_synthesizeBackEvent = enable;
        emit synthesizeBackEventChanged();
    }
}

void LipstickCompositor::clearKeyboardFocus()
{
    defaultSeat()->setKeyboardFocus(NULL);
}

void LipstickCompositor::setDisplayOff()
{
    HomeApplication::instance()->setDisplayOff();
}

void LipstickCompositor::surfaceDamaged(const QRegion &)
{
    if (!m_window->isVisible()) {
        // If the compositor is not visible, do not throttle.
        // make it conditional to QT_WAYLAND_COMPOSITOR_NO_THROTTLE?
        m_output->sendFrameCallbacks();
    }
}

QObject *LipstickCompositor::clipboard() const
{
    return QGuiApplication::clipboard();
}

void LipstickCompositor::setTopmostWindowId(int id)
{
    if (id != m_topmostWindowId) {
        m_topmostWindowId = id;
        emit topmostWindowIdChanged();

        LipstickCompositorWindow *window = m_windows.value(id);

        int pid = window ? window->processId() : -1;

        if (m_topmostWindowProcessId != pid) {
            m_topmostWindowProcessId = pid;
            emit privateTopmostWindowProcessIdChanged(m_topmostWindowProcessId);
        }

        QString applicationId = window && !window->policyApplicationId().isEmpty()
                                    ? window->policyApplicationId() : "none";

        if (m_topmostWindowPolicyApplicationId != applicationId) {
            m_topmostWindowPolicyApplicationId = applicationId;
            emit privateTopmostWindowPolicyApplicationIdChanged(m_topmostWindowPolicyApplicationId);
        }
    }
}

LipstickCompositorWindow *LipstickCompositor::createView(QWaylandSurface *surface)
{
    int id = m_nextWindowId++;
    LipstickCompositorWindow *item = new LipstickCompositorWindow(id, "", surface, m_window->contentItem());
    connect(item, &LipstickCompositorWindow::destroyed, this, [=] {
        windowDestroyed(item);
    });
    m_windows.insert(item->windowId(), item);
    return item;
}

void LipstickCompositor::activateLogindSession()
{
    m_sessionActivationTries++;

    if (m_logindSession.isEmpty()) {
        /* Find the current session based on uid */
        uid_t uid = getuid();
        char **sessions = NULL;
        uid_t *uids = NULL;
        uint count = 0;
        if (sd_seat_get_sessions("seat0", &sessions, &uids, &count) > 0) {
            for (uint i = 0; i < count; ++i) {
                if (uids[i] == uid) {
                    m_logindSession = sessions[i];
                    break;
                }
            }
            for (char **s = sessions; *s ; ++s)
                free(*s);
        }
        free(sessions);
        free(uids);

        if (m_logindSession.isEmpty()) {
            qCWarning(lcLipstickCoreLog) << "Could not read session id, could not activate session";
            return;
        }
    }

    if (sd_session_is_active(m_logindSession.toUtf8()) > 0) {
        if (!m_sessionActive) {
            m_sessionActive = true;
            emit sessionActiveChanged();
        }
        qCInfo(lcLipstickCoreLog) << "Session" << m_logindSession << "successfully activated";
        return;
    }

    if (m_sessionActivationTries > 10) {
        qCWarning(lcLipstickCoreLog) << "Could not activate session, giving up";
        return;
    }

    qCDebug(lcLipstickCoreLog) << "Activating session on seat0";

    QDBusMessage method = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.login1"),
        QStringLiteral("/org/freedesktop/login1"),
        QStringLiteral("org.freedesktop.login1.Manager"),
        QStringLiteral("ActivateSession"));
    method.setArguments({ m_logindSession });

    QDBusPendingCall call = QDBusConnection::systemBus().asyncCall(method);
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        QDBusPendingReply<void> reply = *call;
        if (reply.isError()) {
            qCWarning(lcLipstickCoreLog) << "Could not activate session:" << reply.error();
        } else {
            // VT switching may fail without notice, check status again a bit later
            QTimer::singleShot(100, this, &LipstickCompositor::activateLogindSession);
        }
        call->deleteLater();
    });

    qCDebug(lcLipstickCoreLog) << "Session" << m_logindSession << "is activating";
}

void LipstickCompositor::takeLogindSessionControl()
{
    // Like other compositors, become the controller of the logind session. logind then mutes the keyboard of the
    // session's VT (K_OFF), so that keys typed into lipstick do not also reach the VT. Qt does this only when the
    // VT is on standard input, which is not the case for a systemd user service.
    unsigned int vt = 0;
    if (m_logindSession.isEmpty() || sd_session_get_vt(m_logindSession.toUtf8(), &vt) < 0) {
        return;
    }

    QDBusMessage getSession = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.login1"),
        QStringLiteral("/org/freedesktop/login1"),
        QStringLiteral("org.freedesktop.login1.Manager"),
        QStringLiteral("GetSession"));
    getSession.setArguments({ m_logindSession });
    QDBusReply<QDBusObjectPath> sessionPath = QDBusConnection::systemBus().call(getSession);
    if (!sessionPath.isValid()) {
        qCWarning(lcLipstickCoreLog) << "Could not find session" << m_logindSession << sessionPath.error();
        return;
    }

    QDBusMessage takeControl = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.login1"),
        sessionPath.value().path(),
        QStringLiteral("org.freedesktop.login1.Session"),
        QStringLiteral("TakeControl"));
    takeControl.setArguments({ false });
    QDBusReply<void> reply = QDBusConnection::systemBus().call(takeControl);
    if (!reply.isValid()) {
        qCWarning(lcLipstickCoreLog) << "Could not take control of session" << m_logindSession << reply.error();
        return;
    }
    qCInfo(lcLipstickCoreLog) << "Took control of session" << m_logindSession << "on VT" << vt;
}

void LipstickCompositor::initialize()
{
    activateLogindSession();
    takeLogindSessionControl();

    if (HomeApplication::instance()) {
        TouchScreen *touchScreen = HomeApplication::instance()->touchScreen();
        if (touchScreen) {
            reactOnDisplayStateChanges(TouchScreen::DisplayUnknown, touchScreen->currentDisplayState());
            connect(touchScreen, &TouchScreen::displayStateChanged, this, &LipstickCompositor::reactOnDisplayStateChanges);
        }
    }

    new LipstickCompositorAdaptor(this);

    QDBusConnection systemBus = QDBusConnection::systemBus();

    if (!systemBus.registerObject("/", this)) {
        qWarning("Unable to register object at path /: %s", systemBus.lastError().message().toUtf8().constData());
    }

    /* We might have for example minui based encryption unlock ui
     * running as compositor and waiting to be able to hand-off
     * to us -> use ReplaceExistingService to facilitate this.
     */
    QDBusReply<QDBusConnectionInterface::RegisterServiceReply> reply =
        systemBus.interface()->registerService(QStringLiteral("org.nemomobile.compositor"),
                                               QDBusConnectionInterface::ReplaceExistingService,
                                               QDBusConnectionInterface::DontAllowReplacement);
    if (!reply.isValid()) {
        qWarning("Unable to register D-Bus service org.nemomobile.compositor: %s",
                 reply.error().message().toUtf8().constData());
    } else if (reply.value() != QDBusConnectionInterface::ServiceRegistered) {
        qWarning("Unable to register D-Bus service org.nemomobile.compositor: %s",
                 "Did not get primary name ownership");
    }


    QDBusMessage message = QDBusMessage::createMethodCall(MCE_SERVICE, MCE_REQUEST_PATH, MCE_REQUEST_IF, MCE_DISPLAY_LPM_SET_SUPPORTED);
    message.setArguments(QVariantList() << ambientSupported());
    QDBusConnection::systemBus().asyncCall(message);

    new FileServiceAdaptor(this);
    QDBusConnection sessionBus = QDBusConnection::sessionBus();
    sessionBus.registerObject(QLatin1String("/"), this);
    sessionBus.registerService(QLatin1String("org.nemomobile.fileservice"));
}

void LipstickCompositor::windowDestroyed(LipstickCompositorWindow *item)
{
    int id = item->windowId();

    m_windows.remove(id);
    surfaceUnmapped(item);
}

void LipstickCompositor::readContent()
{
    m_recorder->recordFrame(this->quickWindow());
}

void LipstickCompositor::onHasContentChanged()
{
    QWaylandSurface *surface = qobject_cast<QWaylandSurface *>(sender());
    if(!surface) {
        return;
    }

    // Only xdg_toplevel surfaces are windows. Cursor surfaces and subsurfaces are drawn by their owner, popups are
    // children of their parent window. The cursor role may be set only after the first commit.
    if (surface->role() != QWaylandXdgToplevel::role())
        return;

    if(surface->hasContent())
        surfaceMapped(surface);
    else
        surfaceUnmapped(surface);
}

void LipstickCompositor::surfaceMapped(QWaylandSurface *surface)
{
    LipstickCompositorWindow *item = surfaceWindow(surface);
    if (!item)
        item = createView(surface);

    // The surface was mapped for the first time
    if (item->m_mapped)
        return;

    item->m_mapped = true;

    if (!item->parentItem()) {
        // TODO why contentItem?
        item->setParentItem(m_window->contentItem());
    }

    m_totalWindowCount++;
    m_mappedSurfaces.insert(item->windowId(), item);

    item->setTouchEventsEnabled(true);

    emit windowCountChanged();
    emit windowAdded(item);

    windowAdded(item->windowId());

    emit availableWinIdsChanged();
}

void LipstickCompositor::surfaceTitleChanged()
{
    QWaylandXdgToplevel *xdgShellSurface = qobject_cast<QWaylandXdgToplevel*>(sender());
    LipstickCompositorWindow *window = surfaceWindow(xdgShellSurface->xdgSurface()->surface());
    if (window) {
        window->setTitle(xdgShellSurface->title());
        emit window->titleChanged();

        int windowId = window->windowId();

        for (int ii = 0; ii < m_windowModels.count(); ++ii)
            m_windowModels.at(ii)->titleChanged(windowId);
    }
}

void LipstickCompositor::surfaceSetFullScreen(QWaylandOutput *output)
{
    QWaylandXdgToplevel *xdgShellSurface = qobject_cast<QWaylandXdgToplevel*>(sender());

    QWaylandOutput *designatedOutput = output ? output : m_output;
    if (!designatedOutput)
        return;

    QSize size = designatedOutput->geometry().size() / designatedOutput->scaleFactor();
    LipstickCompositorWindow *window = surfaceWindow(xdgShellSurface->xdgSurface()->surface());
    if (window) {
        size = window->rotatedSize(size);
    }
    xdgShellSurface->sendFullscreen(size);
}

static void sendFrameCallbacks(QQuickItem *item)
{
    QWaylandQuickItem *waylandItem = qobject_cast<QWaylandQuickItem *>(item);
    if (waylandItem && waylandItem->surface()) {
        waylandItem->surface()->sendFrameCallbacks();
    }
    const QList<QQuickItem *> children = item->childItems();
    for (QQuickItem *child : children) {
        sendFrameCallbacks(child);
    }
}

void LipstickCompositor::windowSwapped()
{
    // Only windows that are on screen, directly or as a thumbnail, get frame callbacks, so hidden clients stop
    // drawing; their callbacks wait until they are shown again. Subsurfaces and popups are child items of their
    // window. Called after a frame, never while Wayland requests are dispatched: wl_display_flush_clients() may
    // destroy a client that is gone.
    for (LipstickCompositorWindow *window : std::as_const(m_windows)) {
        if (window->isShown()) {
            sendFrameCallbacks(window);
        }
    }
    wl_display_flush_clients(display());
}

void LipstickCompositor::windowObjectDestroyed()
{
    m_totalWindowCount--;
    emit ghostWindowCountChanged();
}

void LipstickCompositor::windowPropertyChanged(const QString &property)
{
    qWarning() << "NOT IMPLEMENTED: Window properties changed:" << property;
    QWaylandSurface *surface = qobject_cast<QWaylandSurface *>(sender());
    LipstickCompositorWindow *window = surfaceWindow(surface);
    if(window) {
        if (property == QLatin1String("MOUSE_REGION")) {
            window->refreshMouseRegion();
        } else if (property == QLatin1String("GRABBED_KEYS")) {
            window->refreshGrabbedKeys();
        }
    }

}

void LipstickCompositor::surfaceUnmapped(QWaylandSurface *surface)
{
    LipstickCompositorWindow *window = surfaceWindow(surface);
    if (window)
        surfaceUnmapped(window);
}

void LipstickCompositor::surfaceUnmapped(LipstickCompositorWindow *item)
{
    int id = item->windowId();

    if (m_mappedSurfaces.remove(id) == 0) {
        // It was unmapped already so nothing to do
        return;
    }
    item->m_mapped = false;

    emit windowCountChanged();
    emit windowRemoved(item);

    emit ghostWindowCountChanged();

    windowRemoved(id);

    emit availableWinIdsChanged();
}

void LipstickCompositor::windowAdded(int id)
{
    for (int ii = 0; ii < m_windowModels.count(); ++ii)
        m_windowModels.at(ii)->addItem(id);
}

void LipstickCompositor::windowRemoved(int id)
{
    for (int ii = 0; ii < m_windowModels.count(); ++ii)
        m_windowModels.at(ii)->remItem(id);
}

void LipstickCompositor::setTopmostWindowOrientation(Qt::ScreenOrientation topmostWindowOrientation)
{
    if (m_topmostWindowOrientation != topmostWindowOrientation) {
        m_topmostWindowOrientation = topmostWindowOrientation;
        emit topmostWindowOrientationChanged();
    }
}

void LipstickCompositor::setScreenOrientation(Qt::ScreenOrientation screenOrientation)
{
    if (m_screenOrientation != screenOrientation) {
        if (debug())
            qCDebug(lcLipstickCoreLog) << "Setting screen orientation on QWaylandCompositor";

        QSize physSize = m_output->physicalSize();
        // Without a physical size (e.g. a virtual machine) the panel shape comes from its pixel size.
        if (physSize.isEmpty())
            physSize = m_output->geometry().size();
        switch(screenOrientation) {
        case Qt::PrimaryOrientation:
            m_output->setTransform(QWaylandOutput::TransformNormal);
            break;
        case Qt::LandscapeOrientation:
            if(physSize.width() > physSize.height())
                m_output->setTransform(QWaylandOutput::TransformNormal);
            else
                m_output->setTransform(QWaylandOutput::Transform90);
            break;
        case Qt::PortraitOrientation:
            if(physSize.width() > physSize.height())
                m_output->setTransform(QWaylandOutput::Transform90);
            else
                m_output->setTransform(QWaylandOutput::TransformNormal);
            break;
        case Qt::InvertedLandscapeOrientation:
            if(physSize.width() > physSize.height())
                m_output->setTransform(QWaylandOutput::Transform180);
            else
                m_output->setTransform(QWaylandOutput::Transform270);
            break;
        case Qt::InvertedPortraitOrientation:
            if(physSize.width() > physSize.height())
                m_output->setTransform(QWaylandOutput::Transform270);
            else
                m_output->setTransform(QWaylandOutput::Transform180);
            break;
        }
        QWindowSystemInterface::handleScreenOrientationChange(qApp->primaryScreen(),screenOrientation);

        m_screenOrientation = screenOrientation;
        emit screenOrientationChanged();
    }
}

bool LipstickCompositor::displayDimmed() const
{
    HomeApplication *app = HomeApplication::instance();
    if (!app || !app->touchScreen())
        return false;
    return app->touchScreen()->currentDisplayState() == TouchScreen::DisplayDimmed;
}

void LipstickCompositor::reactOnDisplayStateChanges(TouchScreen::DisplayState oldState, TouchScreen::DisplayState newState)
{
    bool oldOn = displayStateIsOn(oldState);
    bool newOn = displayStateIsOn(newState);

    if (oldOn != newOn) {
        if (newOn) {
            emit displayOn();
        } else  {
            QCoreApplication::postEvent(this, new QTouchEvent(QEvent::TouchCancel));
            emit displayOff();
        }
    }

    bool oldDimmed = displayStateIsDimmed(oldState);
    bool newDimmed = displayStateIsDimmed(newState);

    if (oldDimmed != newDimmed) {
        emit displayDimmedChanged();
    }
}

void LipstickCompositor::setScreenOrientationFromSensor()
{
    QOrientationReading* reading = m_orientationSensor->reading();

    if (debug())
        qCDebug(lcLipstickCoreLog) << "Screen orientation changed " << reading->orientation();

    Qt::ScreenOrientation sensorOrientation = m_sensorOrientation;
    switch (reading->orientation()) {
    case QOrientationReading::TopUp:
        sensorOrientation = Qt::PortraitOrientation;
        break;
    case QOrientationReading::TopDown:
        sensorOrientation = Qt::InvertedPortraitOrientation;
        break;
    case QOrientationReading::LeftUp:
        sensorOrientation = Qt::InvertedLandscapeOrientation;
        break;
    case QOrientationReading::RightUp:
        sensorOrientation = Qt::LandscapeOrientation;
        break;
    case QOrientationReading::FaceUp:
    case QOrientationReading::FaceDown:
        /* Keep screen orientation at previous state */
        break;
    case QOrientationReading::Undefined:
    default:
        sensorOrientation = Qt::PrimaryOrientation;
        break;
    }

    if (sensorOrientation != m_sensorOrientation) {
        m_sensorOrientation = sensorOrientation;
        emit sensorOrientationChanged();
    }
}

void LipstickCompositor::clipboardDataChanged()
{
    const QMimeData *mimeData = QGuiApplication::clipboard()->mimeData();
    if (mimeData && mimeData != m_retainedSelection)
        overrideSelection(const_cast<QMimeData *>(mimeData));
}

bool LipstickCompositor::ambientSupported() const
{
    return QGuiApplication::platformNativeInterface()->nativeResourceForIntegration("AmbientSupported") != nullptr;
}

void LipstickCompositor::setAmbientEnabled(bool enabled)
{
    if (!ambientSupported()) {
        return;
    }

    if (m_ambientModeEnabled == enabled) {
        return;
    }

    m_ambientModeEnabled = enabled;
    if (m_ambientModeEnabled) {
        QGuiApplication::platformNativeInterface()->nativeResourceForIntegration("AmbientEnable");
    } else {
        QGuiApplication::platformNativeInterface()->nativeResourceForIntegration("AmbientDisable");
    }
    emit ambientEnabledChanged();
}

void LipstickCompositor::scheduleAmbientUpdate()
{
    if (!ambientEnabled()) {
        return;
    }
    QMap<QString,QVariant> match;
    match.insert("type", QVariant(QString("wakeup")));
    QDBusReply< QList<QVariant> > reply = m_timedDbus->query_sync(match);

    if( !reply.isValid() ) {
        qWarning() << "'query' call failed:" << m_timedDbus->lastError();
        return;
    }

    uint cookie = 0;
    QList<QVariant> cookies = reply.value();
    // Cancel all wakeup cookies except one.
    while (!cookies.isEmpty()) {
        bool ok = true;
        cookie = cookies.takeFirst().toUInt(&ok);
        if (!ok) {
            cookie = 0;
            continue;
        }
        // If the current cookie isn't the last one in the list.
        if (!cookies.isEmpty()) {
            QDBusReply<bool> res = m_timedDbus->cancel_sync(cookie);
            if (!res.isValid()) {
                qWarning() << "'cancel' call failed:" << m_timedDbus->lastError();
            } else {
                qWarning() << "cookie " << cookie << " deleted " << res.value();
            }
        }
    }

    // Add new wakeup event
    Maemo::Timed::Event wakeupEvent;

    time_t currentTime;
    struct tm* timeinfo;
    time(&currentTime);
    // We don't want to update the screen 60 seconds after the screen is off.
    // The screen should be updated when the minute digit changes.
    timeinfo = localtime(&currentTime);
    timeinfo->tm_sec = 0;

    time_t wakeupTime = mktime(timeinfo);
    if (wakeupTime == -1) {
        wakeupTime = currentTime;
    }
    wakeupTime += 60;
    wakeupEvent.setTicker(wakeupTime);
    wakeupEvent.setAttribute(QLatin1String("APPLICATION"), QLatin1String("wakeup_alarm"));
    wakeupEvent.setAttribute(QLatin1String("type"), QLatin1String("wakeup"));
    wakeupEvent.setBootFlag();
    wakeupEvent.setKeepAliveFlag();
    wakeupEvent.setReminderFlag();
    wakeupEvent.setAlarmFlag();
    wakeupEvent.setSingleShotFlag();

    if (cookie) {
        QDBusReply<uint> res = m_timedDbus->replace_event_sync(wakeupEvent, cookie);
    } else {
        QDBusReply<uint> res = m_timedDbus->add_event_sync(wakeupEvent);
    }
}

void LipstickCompositor::setAmbientUpdatesEnabled(bool enabled)
{
    HomeApplication *app = HomeApplication::instance();
    if (enabled) {
        if (app && app->touchScreen() && app->touchScreen()->currentDisplayState() == TouchScreen::DisplayOn) {
            return;
        }
        if (!ambientEnabled()) {
            return;
        }
    }
    setUpdatesEnabled(enabled, true);
    if (enabled) {
        emit displayAmbientUpdate();
    }
}

bool LipstickCompositor::displayAmbient() const
{
    HomeApplication *app = HomeApplication::instance();
    if (!app || !app->touchScreen())
        return false;
    return app->touchScreen()->currentDisplayState() == TouchScreen::DisplayDimmed;
}

void LipstickCompositor::setUpdatesEnabledNow(bool enabled, bool inAmbientMode)
{
    if ((m_updatesEnabled != enabled) || inAmbientMode) {
        if (!inAmbientMode) {
            m_updatesEnabled = enabled;
        }
        const bool vkKhrDisplay = QGuiApplication::platformName() == QLatin1String("vkkhrdisplay");
        if (!enabled) {
            emit displayAboutToBeOff();
            LipstickCompositorWindow *topmostWindow = qobject_cast<LipstickCompositorWindow *>(windowForId(topmostWindowId()));
            if (topmostWindow != 0 && topmostWindow->hasFocus()) {
                m_onUpdatesDisabledUnfocusedWindowId = topmostWindow->windowId();
                clearKeyboardFocus();
            }
            // vkkhrdisplay (VK_KHR_display) owns the display; hiding/showing the window
            // recreates the Vulkan swapchain and triggers driver crashes in the WSI.
            if (!vkKhrDisplay && m_window->isVisible())
                m_window->hide();
            if (m_window->handle() && !inAmbientMode) {
                QGuiApplication::primaryScreen()->handle()->setPowerState(QPlatformScreen::PowerStateOff);
            }
            // trigger frame callbacks which are pending already at this time
            surfaceCommitted();

            scheduleAmbientUpdate();
        } else {
            if (m_window->handle() && !inAmbientMode) {
                QGuiApplication::primaryScreen()->handle()->setPowerState(QPlatformScreen::PowerStateOn);
            }
            emit displayAboutToBeOn();
            if (!m_window->isVisible()) {
                if (vkKhrDisplay)
                    m_window->show();
                else
                    m_window->showFullScreen();
            }
            if (m_onUpdatesDisabledUnfocusedWindowId > 0) {
                if (!LipstickSettings::instance()->lockscreenVisible()) {
                    LipstickCompositorWindow *topmostWindow = qobject_cast<LipstickCompositorWindow *>(windowForId(topmostWindowId()));
                    if (topmostWindow != 0 && topmostWindow->windowId() == m_onUpdatesDisabledUnfocusedWindowId) {
                        topmostWindow->takeFocus();
                    }
                }
                m_onUpdatesDisabledUnfocusedWindowId = 0;
            }
        }
    }

    if (enabled && !m_completed) {
        m_completed = true;
        emit completedChanged();
    }
}

void LipstickCompositor::setUpdatesEnabled(bool enabled, bool inAmbientMode)
{
    if (!calledFromDBus()) {
        setUpdatesEnabledNow(enabled, inAmbientMode);
    } else {
        if (message().isReplyRequired())
            setDelayedReply(true);
        m_queuedSetUpdatesEnabledCalls.append(QueuedSetUpdatesEnabledCall(connection(), message(), enabled));
        QMetaObject::invokeMethod(this, "processQueuedSetUpdatesEnabledCalls", Qt::QueuedConnection);
    }
}

void LipstickCompositor::processQueuedSetUpdatesEnabledCalls()
{
    if (m_mceNameOwner->valid()) {
        while (!m_queuedSetUpdatesEnabledCalls.isEmpty()) {
            QueuedSetUpdatesEnabledCall queued(m_queuedSetUpdatesEnabledCalls.takeFirst());
            if (queued.m_message.service() != m_mceNameOwner->nameOwner()) {
                if (queued.m_message.isReplyRequired()) {
                    QDBusMessage reply(queued.m_message.createErrorReply(DBUS_ERROR_ACCESS_DENIED,
                                                                         "Only mce is allowed to call this method"));
                    queued.m_connection.send(reply);
                }
            } else {
                setUpdatesEnabledNow(queued.m_enable);
                if (queued.m_message.isReplyRequired()) {
                    QDBusMessage reply(queued.m_message.createReply());
                    queued.m_connection.send(reply);
                }
            }
        }
    }
}

void LipstickCompositor::surfaceCommitted()
{
    if (!m_window->isVisible() && !m_fakeRepaintTriggered) {
        startTimer(1000);
        m_fakeRepaintTriggered = true;
    }
}

void LipstickCompositor::timerEvent(QTimerEvent *e)
{
    Q_UNUSED(e)

    m_output->frameStarted();
    m_output->sendFrameCallbacks();
    killTimer(e->timerId());
}

bool LipstickCompositor::event(QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonRelease) {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent *>(event);

        if (m_synthesizeBackEvent && mouseEvent->button() == Qt::RightButton) {
            // see xkeyboard-config/keycodes/evdev: Map to <I166> = 166; #define KEY_BACK
            int scanCode = 166;
            if (mouseEvent->type() == QEvent::MouseButtonPress) {
                sendKeyEvent(QEvent::KeyPress, Qt::Key_Back, scanCode);
            } else {
                sendKeyEvent(QEvent::KeyRelease, Qt::Key_Back, scanCode);
            }
            return true;
        }
    }
    return QObject::event(event);
}

void LipstickCompositor::sendKeyEvent(QEvent::Type type, Qt::Key key, quint32 nativeScanCode)
{
    QKeyEvent event(type, key, Qt::NoModifier, nativeScanCode, 0, 0);

    // Not all Lipstick windows are real windows
    LipstickCompositorWindow *topmostWindow = qobject_cast<LipstickCompositorWindow *>(windowForId(topmostWindowId()));
    if (topmostWindow && topmostWindow->isInProcess()) {
        QCoreApplication::sendEvent(m_window->activeFocusItem(), &event);
    } else {
        seatFor(&event)->sendFullKeyEvent(&event);
    }
}

LipstickKeymap *LipstickCompositor::keymap() const
{
    return m_keymap;
}

void LipstickCompositor::setKeymap(LipstickKeymap *keymap)
{
    if (m_keymap == keymap)
        return;

    bool update = true;

    if (m_keymap && keymap)
        update = (*m_keymap != *keymap);

    if (m_keymap)
        disconnect(m_keymap, nullptr, this, nullptr);

    m_keymap = keymap;

    if (m_keymap) {
        connect(m_keymap, &LipstickKeymap::rulesChanged, this, &LipstickCompositor::updateKeymap);
        connect(m_keymap, &LipstickKeymap::modelChanged, this, &LipstickCompositor::updateKeymap);
        connect(m_keymap, &LipstickKeymap::layoutChanged, this, &LipstickCompositor::updateKeymap);
        connect(m_keymap, &LipstickKeymap::variantChanged, this, &LipstickCompositor::updateKeymap);
        connect(m_keymap, &LipstickKeymap::optionsChanged, this, &LipstickCompositor::updateKeymap);
    }

    if (update)
        updateKeymap();

    emit keymapChanged();
}

void LipstickCompositor::updateKeymap()
{
    QWaylandSeat *seat = defaultSeat();
    if (!seat)
        return;

    QWaylandKeymap *seatKeymap = seat->keymap();
    if (!seatKeymap)
        return;

    if (m_keymap) {
        seatKeymap->setLayout(m_keymap->layout());
        seatKeymap->setVariant(m_keymap->variant());
        seatKeymap->setOptions(m_keymap->options());
        seatKeymap->setRules(m_keymap->rules());
        seatKeymap->setModel(m_keymap->model());
    } else {
        QWaylandKeymap defaults;
        seatKeymap->setLayout(defaults.layout());
        seatKeymap->setVariant(defaults.variant());
        seatKeymap->setOptions(defaults.options());
        seatKeymap->setRules(defaults.rules());
        seatKeymap->setModel(defaults.model());
    }
}
