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

#ifndef UT_LIPSTICKCOMPOSITOR_H
#define UT_LIPSTICKCOMPOSITOR_H

#include <QtTest/QtTest>
#include <QDBusObjectPath>

class LipstickCompositor;
class LipstickCompositorWindow;
class TouchScreen;

// Global test windows — visible to all test methods in this TU.
extern LipstickCompositorWindow *gTestWindow;
extern LipstickCompositorWindow *gGhostWindow;

// Stands in for xdg-desktop-portal: records the URIs given to org.freedesktop.portal.OpenURI.OpenURI.
class FakeOpenUriPortal : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.OpenURI")

public:
    QStringList uris;
    QStringList activationTokens;

public slots:
    QDBusObjectPath OpenURI(const QString &parentWindow, const QString &uri, const QVariantMap &options)
    {
        Q_UNUSED(parentWindow);
        uris.append(uri);
        activationTokens.append(options.value(QStringLiteral("activation_token")).toString());
        return QDBusObjectPath(QStringLiteral("/org/freedesktop/portal/desktop/request/1_1/t"));
    }
};

class Ut_LipstickCompositor : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void cleanup();

    void testInstanceAndDefaults();
    void testSetHomeActive();
    void testWindowCountAndGhostWindowCount();
    void testWindowForId();
    void testUnmappedWindowCanMapAgain();
    void testSurfaceForId();
    void testSetTopmostWindowId();
    void testTopmostWindowProcessAndPolicyApplicationId();
    void testSetTopmostWindowOrientation();
    void testSetScreenOrientation();
    void testScreenOrientationWithoutPhysicalSize();
    void testWindowContentRotation();
    void testSetSynthesizeBackEvent();
    void testReactOnDisplayStateChanges();
    void testDisplayDimmedAndDisplayAmbient();
    void testClipboard();
    void testCloseClientForWindowIdWithoutSurface();
    void testRespondSupportCheckForUnknownRequest();
    void testSetUpdatesEnabledNowCompletes();
    void testEventWithoutBackSynthesis();
    void testOpenUrlWithoutHandlerUsesPortal();
    void testOpenUrlWithHandlerEmitsSignal();
    void testDefaultOutputScale();
    void testOutputScaleFromDconf();
    // Creates the Wayland display: keep it the last test
    void testClientSeesOutputScaleAndGlobals();
    void testXdgActivationTokens();

private:
    LipstickCompositor *compositor;
};

#endif
