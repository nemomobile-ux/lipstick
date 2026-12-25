#ifndef UT_BLUETOOTHAGENT_H
#define UT_BLUETOOTHAGENT_H

#include <QObject>

class Ut_BluetoothAgent : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void testInitialState();
    void testObjectPathAndCapability();
    void testRequestConfirmationShowsDialog();
    void testAcceptConfirmation();
    void testRejectConfirmation();
    void testCancelClearsPendingRequest();
    void testReleaseClearsPendingRequest();
    void testSecondRequestRejectedWhilePending();
    void testRequestPinCode();
    void testProvidePinCode();
    void testRequestPasskey();
    void testProvidePasskey();
    void testDisplayPinCode();
    void testDisplayPasskey();
    void testRejectPinCodeRequest();
    void testWindowVisibleRejectsPendingRequest();
    void testNoOpWhenNoPendingRequest();
    void testMissingDeviceCommands();
};

#endif
