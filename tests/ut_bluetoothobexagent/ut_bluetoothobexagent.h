#ifndef UT_BLUETOOTHOBEXAGENT_H
#define UT_BLUETOOTHOBEXAGENT_H

#include <QObject>

class Ut_BluetoothObexAgent : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void testInitialState();
    void testObjectPath();
    void testAuthorizePushShowsDialog();
    void testAcceptTransfer();
    void testRejectTransfer();
    void testCancelClearsPendingRequest();
    void testReleaseClearsPendingRequest();
    void testSecondRequestRejectedWhilePending();
    void testCancelActiveTransfer();
    void testTransferProgress();
    void testTransferErrorCleansUp();
    void testWindowVisibleRejectsPendingRequest();
    void testProgressNotification();
};

#endif
