#include <QtTest/QtTest>
#include <QSignalSpy>

#include "bluetoothagent.h"
#include "bluezqt/device.h"
#include "bluezqt/request.h"

#include "ut_bluetoothagent.h"

static BluezQt::DevicePtr makeDevice(const QString &address, const QString &name)
{
    BluezQt::DevicePtr device(new BluezQt::Device(address));
    device->setName(name);
    return device;
}

void Ut_BluetoothAgent::init()
{
}

void Ut_BluetoothAgent::cleanup()
{
}

void Ut_BluetoothAgent::testInitialState()
{
    BluetoothAgent agent;
    QVERIFY(!agent.connected());
    QVERIFY(!agent.available());
    QVERIFY(!agent.windowVisible());
    QCOMPARE(agent.deviceAddress(), QString());
    QCOMPARE(agent.deviceName(), QString());
    QCOMPARE(agent.devicePassKey(), QString());
}

void Ut_BluetoothAgent::testObjectPathAndCapability()
{
    BluetoothAgent agent;
    QCOMPARE(agent.objectPath().path(), QStringLiteral("/org/nemomobile/lipstick/agent"));
    QCOMPARE(agent.capability(), BluezQt::Agent::DisplayYesNo);
}

void Ut_BluetoothAgent::testRequestConfirmationShowsDialog()
{
    BluetoothAgent agent;
    agent.createWindow();

    QSignalSpy changedSpy(&agent, &BluetoothAgent::deviceChanged);
    QSignalSpy showSpy(&agent, &BluetoothAgent::showRequiesDialog);
    QSignalSpy showAliasSpy(&agent, &BluetoothAgent::showRequestDialog);
    QSignalSpy visibleSpy(&agent, &BluetoothAgent::windowVisibleChanged);

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<> request(state);
    BluezQt::DevicePtr device = makeDevice(QStringLiteral("AA:BB:CC:DD:EE:FF"), QStringLiteral("Test Device"));

    agent.requestConfirmation(device, QStringLiteral("123456"), request);

    QCOMPARE(agent.deviceAddress(), QStringLiteral("AA:BB:CC:DD:EE:FF"));
    QCOMPARE(agent.deviceName(), QStringLiteral("Test Device"));
    QCOMPARE(agent.devicePassKey(), QStringLiteral("123456"));
    QCOMPARE(changedSpy.count(), 1);
    QCOMPARE(showSpy.count(), 1);
    QCOMPARE(showAliasSpy.count(), 1);
    QVERIFY(agent.windowVisible());
    QVERIFY(visibleSpy.count() >= 1);
}

void Ut_BluetoothAgent::testAcceptConfirmation()
{
    BluetoothAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<> request(state);
    agent.requestConfirmation(makeDevice(QStringLiteral("11:22:33:44:55:66"), QStringLiteral("Phone")),
                              QStringLiteral("654321"), request);

    agent.acceptRequest();

    QVERIFY(state->accepted);
    QVERIFY(!state->rejected);
    QVERIFY(!agent.windowVisible());
}

void Ut_BluetoothAgent::testRejectConfirmation()
{
    BluetoothAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<> request(state);
    agent.requestConfirmation(makeDevice(QStringLiteral("11:22:33:44:55:66"), QStringLiteral("Phone")),
                              QStringLiteral("654321"), request);

    agent.rejectRequest();

    QVERIFY(state->rejected);
    QVERIFY(!state->accepted);
    QVERIFY(!agent.windowVisible());
}

void Ut_BluetoothAgent::testCancelClearsPendingRequest()
{
    BluetoothAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<> request(state);
    agent.requestConfirmation(makeDevice(QStringLiteral("11:22:33:44:55:66"), QStringLiteral("Phone")),
                              QStringLiteral("000000"), request);

    agent.cancel();

    QVERIFY(!agent.windowVisible());
    QVERIFY(!state->accepted);
    QVERIFY(!state->rejected);

    agent.acceptRequest();
    QVERIFY(!state->accepted);
}

void Ut_BluetoothAgent::testReleaseClearsPendingRequest()
{
    BluetoothAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<> request(state);
    agent.requestConfirmation(makeDevice(QStringLiteral("11:22:33:44:55:66"), QStringLiteral("Phone")),
                              QStringLiteral("000000"), request);

    agent.release();

    QVERIFY(!agent.windowVisible());
    agent.acceptRequest();
    QVERIFY(!state->accepted);
}

void Ut_BluetoothAgent::testSecondRequestRejectedWhilePending()
{
    BluetoothAgent agent;
    agent.createWindow();

    auto state1 = QSharedPointer<BluezQt::RequestState>::create();
    auto state2 = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<> request1(state1);
    BluezQt::Request<> request2(state2);

    agent.requestConfirmation(makeDevice(QStringLiteral("11:22:33:44:55:66"), QStringLiteral("Phone1")),
                              QStringLiteral("111111"), request1);
    agent.requestConfirmation(makeDevice(QStringLiteral("AA:BB:CC:DD:EE:FF"), QStringLiteral("Phone2")),
                              QStringLiteral("222222"), request2);

    QVERIFY(!state1->accepted);
    QVERIFY(!state1->rejected);
    QVERIFY(state2->rejected);
    QCOMPARE(agent.deviceName(), QStringLiteral("Phone1"));
}

void Ut_BluetoothAgent::testRequestPinCode()
{
    BluetoothAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<QString> request(state);

    agent.requestPinCode(makeDevice(QStringLiteral("AA:BB:CC:DD:EE:FF"), QStringLiteral("Keyboard")), request);

    QCOMPARE(agent.deviceName(), QStringLiteral("Keyboard"));
    QCOMPARE(agent.devicePassKey(), QString());
    QVERIFY(agent.windowVisible());
}

void Ut_BluetoothAgent::testProvidePinCode()
{
    BluetoothAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<QString> request(state);
    agent.requestPinCode(makeDevice(QStringLiteral("AA:BB:CC:DD:EE:FF"), QStringLiteral("Keyboard")), request);

    agent.providePinCode(QStringLiteral("0000"));

    QVERIFY(state->accepted);
    QCOMPARE(state->stringValue, QStringLiteral("0000"));
    QVERIFY(!agent.windowVisible());
}

void Ut_BluetoothAgent::testRequestPasskey()
{
    BluetoothAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<quint32> request(state);

    agent.requestPasskey(makeDevice(QStringLiteral("AA:BB:CC:DD:EE:FF"), QStringLiteral("Keyboard")), request);

    QCOMPARE(agent.deviceName(), QStringLiteral("Keyboard"));
    QVERIFY(agent.windowVisible());
}

void Ut_BluetoothAgent::testProvidePasskey()
{
    BluetoothAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<quint32> request(state);
    agent.requestPasskey(makeDevice(QStringLiteral("AA:BB:CC:DD:EE:FF"), QStringLiteral("Keyboard")), request);

    agent.providePasskey(123456);

    QVERIFY(state->accepted);
    QCOMPARE(state->uintValue, quint32(123456));
    QVERIFY(!agent.windowVisible());
}

void Ut_BluetoothAgent::testDisplayPinCode()
{
    BluetoothAgent agent;
    agent.createWindow();

    QSignalSpy pinSpy(&agent, &BluetoothAgent::showPinCode);
    agent.displayPinCode(makeDevice(QStringLiteral("AA:BB:CC:DD:EE:FF"), QStringLiteral("Headset")), QStringLiteral("4321"));

    QCOMPARE(pinSpy.count(), 1);
    QCOMPARE(pinSpy.at(0).at(0).toString(), QStringLiteral("4321"));
    QCOMPARE(agent.devicePassKey(), QStringLiteral("4321"));
    QVERIFY(agent.windowVisible());
}

void Ut_BluetoothAgent::testDisplayPasskey()
{
    BluetoothAgent agent;
    agent.createWindow();

    QSignalSpy passkeySpy(&agent, &BluetoothAgent::showPasskey);
    agent.displayPasskey(makeDevice(QStringLiteral("AA:BB:CC:DD:EE:FF"), QStringLiteral("Headset")), QStringLiteral("123456"), QStringLiteral("12"));

    QCOMPARE(passkeySpy.count(), 1);
    QCOMPARE(agent.devicePassKey(), QStringLiteral("123456"));
    QVERIFY(agent.windowVisible());
}

void Ut_BluetoothAgent::testRejectPinCodeRequest()
{
    BluetoothAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<QString> request(state);
    agent.requestPinCode(makeDevice(QStringLiteral("AA:BB:CC:DD:EE:FF"), QStringLiteral("Keyboard")), request);

    agent.rejectRequest();

    QVERIFY(state->rejected);
    QVERIFY(!agent.windowVisible());
}

void Ut_BluetoothAgent::testWindowVisibleRejectsPendingRequest()
{
    BluetoothAgent agent;
    agent.createWindow();

    auto state = QSharedPointer<BluezQt::RequestState>::create();
    BluezQt::Request<> request(state);
    agent.requestConfirmation(makeDevice(QStringLiteral("11:22:33:44:55:66"), QStringLiteral("Phone")),
                              QStringLiteral("000000"), request);
    QVERIFY(agent.windowVisible());

    agent.setWindowVisible(false);

    QVERIFY(state->rejected);
    QVERIFY(!agent.windowVisible());
}

void Ut_BluetoothAgent::testNoOpWhenNoPendingRequest()
{
    BluetoothAgent agent;
    agent.createWindow();

    agent.acceptRequest();
    agent.rejectRequest();
    agent.providePinCode(QStringLiteral("1234"));
    agent.providePasskey(1234);
    QVERIFY(!agent.windowVisible());
}

void Ut_BluetoothAgent::testMissingDeviceCommands()
{
    BluetoothAgent agent;
    agent.pair(QStringLiteral("00:11:22:33:44:55"));
    agent.unPair(QStringLiteral("00:11:22:33:44:55"));
    agent.connectDevice(QStringLiteral("00:11:22:33:44:55"));
    agent.disconnectDevice(QStringLiteral("00:11:22:33:44:55"));
    agent.cancelPairing(QStringLiteral("00:11:22:33:44:55"));
    QVERIFY(true);
}

QTEST_MAIN(Ut_BluetoothAgent)
