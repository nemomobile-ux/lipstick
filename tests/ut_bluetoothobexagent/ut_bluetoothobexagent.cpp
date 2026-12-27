#include <QtTest/QtTest>
#include <QSignalSpy>
#include <QDir>
#include <QFile>
#include <QStandardPaths>

#include "bluetoothobexagent.h"
#include "bluezqt/obextransfer.h"
#include "bluezqt/obexsession.h"
#include "bluezqt/request.h"
#include "notificationmanager_stub.h"

#include "ut_bluetoothobexagent.h"

static BluezQt::ObexTransferPtr makeTransfer(const QString &name, quint64 size = 1024)
{
    BluezQt::ObexTransferPtr transfer(new BluezQt::ObexTransfer());
    transfer->setName(name);
    transfer->setSize(size);
    return transfer;
}

static BluezQt::ObexSessionPtr makeSession(const QString &destination)
{
    BluezQt::ObexSessionPtr session(new BluezQt::ObexSession());
    session->setDestination(destination);
    return session;
}

void Ut_BluetoothObexAgent::init()
{
    QDir().mkpath(QStringLiteral("/tmp/lipstick-obex-test/cache"));
    QDir().mkpath(QStringLiteral("/tmp/lipstick-obex-test/downloads"));
    qputenv("XDG_CACHE_HOME", "/tmp/lipstick-obex-test/cache");
    qputenv("XDG_DOWNLOAD_DIR", "/tmp/lipstick-obex-test/downloads");
    gNotificationManagerStub->stubReset();
}

void Ut_BluetoothObexAgent::cleanup()
{
    QDir(QStringLiteral("/tmp/lipstick-obex-test")).removeRecursively();
}

void Ut_BluetoothObexAgent::testInitialState()
{
    BluetoothObexAgent agent;
    QVERIFY(!agent.windowVisible());
    QCOMPARE(agent.deviceName(), QString());
    QCOMPARE(agent.fileName(), QString());
    QCOMPARE(agent.transferStatus(), QStringLiteral("idle"));
    QCOMPARE(agent.bytesTransferred(), quint64(0));
    QCOMPARE(agent.bytesTotal(), quint64(0));
}

void Ut_BluetoothObexAgent::testObjectPath()
{
    BluetoothObexAgent agent;
    QCOMPARE(agent.objectPath().path(), QStringLiteral("/org/nemomobile/lipstick/obexagent"));
}

void Ut_BluetoothObexAgent::testAuthorizePushShowsDialog()
{
    BluetoothObexAgent agent;
    agent.createWindow();

    QSignalSpy changedSpy(&agent, &BluetoothObexAgent::transferChanged);
    QSignalSpy progressSpy(&agent, &BluetoothObexAgent::transferProgressChanged);
    QSignalSpy showSpy(&agent, &BluetoothObexAgent::showRequiesDialog);
    QSignalSpy showAliasSpy(&agent, &BluetoothObexAgent::showRequestDialog);

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<QString> request(state);

    agent.authorizePush(makeTransfer(QStringLiteral("photo.jpg"), 2048),
                        makeSession(QStringLiteral("AA:BB:CC:DD:EE:FF")),
                        request);

    QCOMPARE(agent.fileName(), QStringLiteral("photo.jpg"));
    QCOMPARE(agent.deviceName(), QStringLiteral("AA:BB:CC:DD:EE:FF"));
    QCOMPARE(agent.transferStatus(), QStringLiteral("pending"));
    QCOMPARE(agent.bytesTotal(), quint64(2048));
    QVERIFY(agent.windowVisible());
    QVERIFY(changedSpy.count() >= 1);
    QVERIFY(progressSpy.count() >= 1);
    QCOMPARE(showSpy.count(), 1);
    QCOMPARE(showAliasSpy.count(), 1);
}

void Ut_BluetoothObexAgent::testAcceptTransfer()
{
    BluetoothObexAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<QString> request(state);
    BluezQt::ObexTransferPtr transfer = makeTransfer(QStringLiteral("photo.jpg"), 100);

    agent.authorizePush(transfer, makeSession(QStringLiteral("AA:BB:CC:DD:EE:FF")), request);
    agent.acceptTransfer();

    QVERIFY(state->accepted);
    QVERIFY(!state->stringValue.isEmpty());
    QVERIFY(state->stringValue.contains(QStringLiteral("photo.jpg")));
    QVERIFY(!agent.windowVisible());
    QCOMPARE(agent.transferStatus(), QStringLiteral("active"));
}

void Ut_BluetoothObexAgent::testRejectTransfer()
{
    BluetoothObexAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<QString> request(state);

    agent.authorizePush(makeTransfer(QStringLiteral("photo.jpg")), makeSession(QStringLiteral("AA:BB:CC:DD:EE:FF")), request);
    agent.rejectTransfer();

    QVERIFY(state->rejected);
    QVERIFY(!agent.windowVisible());
}

void Ut_BluetoothObexAgent::testCancelClearsPendingRequest()
{
    BluetoothObexAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<QString> request(state);
    agent.authorizePush(makeTransfer(QStringLiteral("photo.jpg")), makeSession(QStringLiteral("AA:BB:CC:DD:EE:FF")), request);

    agent.cancel();

    QVERIFY(!agent.windowVisible());
    agent.acceptTransfer();
    QVERIFY(!state->accepted);
}

void Ut_BluetoothObexAgent::testReleaseClearsPendingRequest()
{
    BluetoothObexAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<QString> request(state);
    agent.authorizePush(makeTransfer(QStringLiteral("photo.jpg")), makeSession(QStringLiteral("AA:BB:CC:DD:EE:FF")), request);

    agent.release();

    QVERIFY(!agent.windowVisible());
}

void Ut_BluetoothObexAgent::testSecondRequestRejectedWhilePending()
{
    BluetoothObexAgent agent;
    agent.createWindow();

    auto state1 = QSharedPointer<BluezQt::RequestState>::create();
    auto state2 = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<QString> request1(state1);
    BluezQt::Request<QString> request2(state2);

    agent.authorizePush(makeTransfer(QStringLiteral("a.jpg")), makeSession(QStringLiteral("AA:AA:AA:AA:AA:AA")), request1);
    agent.authorizePush(makeTransfer(QStringLiteral("b.jpg")), makeSession(QStringLiteral("BB:BB:BB:BB:BB:BB")), request2);

    QVERIFY(!state1->rejected);
    QVERIFY(state2->rejected);
    QCOMPARE(agent.fileName(), QStringLiteral("a.jpg"));
}

void Ut_BluetoothObexAgent::testCancelActiveTransfer()
{
    BluetoothObexAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<QString> request(state);
    BluezQt::ObexTransferPtr transfer = makeTransfer(QStringLiteral("photo.jpg"));

    agent.authorizePush(transfer, makeSession(QStringLiteral("AA:BB:CC:DD:EE:FF")), request);
    agent.acceptTransfer();
    agent.cancelActiveTransfer();

    QVERIFY(transfer->cancelCalled());
}

void Ut_BluetoothObexAgent::testTransferProgress()
{
    BluetoothObexAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<QString> request(state);
    BluezQt::ObexTransferPtr transfer = makeTransfer(QStringLiteral("photo.jpg"), 1000);

    agent.authorizePush(transfer, makeSession(QStringLiteral("AA:BB:CC:DD:EE:FF")), request);
    agent.acceptTransfer();

    QSignalSpy progressSpy(&agent, &BluetoothObexAgent::transferProgressChanged);
    transfer->setTransferred(500);
    transfer->setStatus(BluezQt::ObexTransfer::Active);

    QVERIFY(progressSpy.count() >= 1);
    QCOMPARE(agent.bytesTransferred(), quint64(500));
    QCOMPARE(agent.bytesTotal(), quint64(1000));
}

void Ut_BluetoothObexAgent::testTransferErrorCleansUp()
{
    BluetoothObexAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<QString> request(state);
    BluezQt::ObexTransferPtr transfer = makeTransfer(QStringLiteral("photo.jpg"), 1000);

    agent.authorizePush(transfer, makeSession(QStringLiteral("AA:BB:CC:DD:EE:FF")), request);
    agent.acceptTransfer();

    QString tempPath = state->stringValue;
    QFile f(tempPath);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("data");
    f.close();
    QVERIFY(QFile::exists(tempPath));

    QSignalSpy errorSpy(&agent, &BluetoothObexAgent::transferError);
    transfer->setStatus(BluezQt::ObexTransfer::Error);

    QCOMPARE(errorSpy.count(), 1);
    QVERIFY(!QFile::exists(tempPath));
    QCOMPARE(agent.transferStatus(), QStringLiteral("error"));
}

void Ut_BluetoothObexAgent::testWindowVisibleRejectsPendingRequest()
{
    BluetoothObexAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<QString> request(state);
    agent.authorizePush(makeTransfer(QStringLiteral("photo.jpg")), makeSession(QStringLiteral("AA:BB:CC:DD:EE:FF")), request);
    QVERIFY(agent.windowVisible());

    agent.setWindowVisible(false);

    QVERIFY(state->rejected);
    QVERIFY(!agent.windowVisible());
}

void Ut_BluetoothObexAgent::testProgressNotification()
{
    gNotificationManagerStub->stubSetReturnValue("Notify", uint(42));
    BluetoothObexAgent agent;
    agent.createWindow();

    QSharedPointer<BluezQt::RequestState> state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<QString> request(state);
    BluezQt::ObexTransferPtr transfer = makeTransfer(QStringLiteral("photo.jpg"), 1000);

    agent.authorizePush(transfer, makeSession(QStringLiteral("AA:BB:CC:DD:EE:FF")), request);
    QCOMPARE(gNotificationManagerStub->stubCallCount("Notify"), 0);

    agent.acceptTransfer();
    QCOMPARE(gNotificationManagerStub->stubCallCount("Notify"), 1);
    QVariantHash hints = gNotificationManagerStub->stubLastCallTo("Notify").parameter<QVariantHash>(6);
    QCOMPARE(hints.value(LipstickNotification::HINT_PROGRESS).toReal(), 0.0);
    QVERIFY(hints.value(LipstickNotification::HINT_RESIDENT).toBool());

    transfer->setTransferred(500);
    QCOMPARE(gNotificationManagerStub->stubCallCount("Notify"), 2);
    QCOMPARE(gNotificationManagerStub->stubLastCallTo("Notify").parameter<uint>(1), uint(42));
    hints = gNotificationManagerStub->stubLastCallTo("Notify").parameter<QVariantHash>(6);
    QCOMPARE(hints.value(LipstickNotification::HINT_PROGRESS).toReal(), 0.5);

    QFile file(state->stringValue);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();
    transfer->setStatus(BluezQt::ObexTransfer::Complete);

    QCOMPARE(gNotificationManagerStub->stubCallCount("CloseNotification"), 1);
    QCOMPARE(gNotificationManagerStub->stubLastCallTo("CloseNotification").parameter<uint>(0), uint(42));
    QCOMPARE(gNotificationManagerStub->stubLastCallTo("Notify").parameter<QString>(3), QStringLiteral("File received"));
}

QTEST_MAIN(Ut_BluetoothObexAgent)
