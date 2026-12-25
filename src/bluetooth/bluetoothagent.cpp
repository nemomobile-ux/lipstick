/*
 * Copyright (C) 2021-2026 Chupligin Sergey <neochapay@gmail.com>
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 *
 * You should have received a copy of the GNU Library General Public License
 * along with this library; see the file COPYING.LIB.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301, USA.
 */

#include "bluetoothagent.h"
#include "logging.h"
#include "homewindow.h"
#include "lipstickqmlpath.h"
#include "utilities/closeeventeater.h"


#include <bluezqt/device.h>
#include <bluezqt/initmanagerjob.h>

#include <QScreen>
#include <QGuiApplication>
#include <QPoint>
#include <QTimer>

BluetoothAgent::BluetoothAgent(QObject *parent)
    : BluezQt::Agent(parent)
    , m_device(nullptr)
    , m_manager(new BluezQt::Manager(this))
    , m_usableAdapter(nullptr)
    , m_connected(false)
    , m_available(false)
    , m_registerAgent(false)
    , m_requestDialogWindow(nullptr)
    , m_pendingRequest(PendingRequest::None)
{
    BluezQt::InitManagerJob *job = m_manager->init();
    job->start();

    connect(job, &BluezQt::InitManagerJob::result,
            this, &BluetoothAgent::initManagerJobResult);

    connect(m_manager, &BluezQt::Manager::usableAdapterChanged,
            this, &BluetoothAgent::usableAdapterChanged);

    connect(m_manager, &BluezQt::Manager::adapterAdded,
            this, &BluetoothAgent::calcAvailable);

    connect(m_manager, &BluezQt::Manager::adapterRemoved,
            this, &BluetoothAgent::calcAvailable);

    connect(this, &BluetoothAgent::requestConfirmationAccept,
            this, &BluetoothAgent::acceptRequest);
    connect(this, &BluetoothAgent::requestConfirmationReject,
            this, &BluetoothAgent::rejectRequest);

    usableAdapterChanged(m_usableAdapter);
    QTimer::singleShot(0, this, SLOT(createWindow()));
}

BluetoothAgent::~BluetoothAgent()
{
    if (m_manager) {
        m_manager->unregisterAgent(this);
    }
    delete m_requestDialogWindow;
}

QDBusObjectPath BluetoothAgent::objectPath() const
{
    return QDBusObjectPath(QStringLiteral("/org/nemomobile/lipstick/agent"));
}

BluezQt::Agent::Capability BluetoothAgent::capability() const
{
    return DisplayYesNo;
}

void BluetoothAgent::setCurrentDevice(BluezQt::DevicePtr device)
{
    m_device = device;
    if (m_device) {
        m_deviceAddress = m_device->address();
        m_deviceName = m_device->name();
    } else {
        m_deviceAddress.clear();
        m_deviceName.clear();
    }
}

void BluetoothAgent::showDialog()
{
    if (m_requestDialogWindow && !m_requestDialogWindow->isVisible()) {
        m_requestDialogWindow->show();
        emit windowVisibleChanged();
    }
}

void BluetoothAgent::hideDialog()
{
    if (m_requestDialogWindow && m_requestDialogWindow->isVisible()) {
        m_requestDialogWindow->hide();
        emit windowVisibleChanged();
    }
}

void BluetoothAgent::clearPendingRequest()
{
    m_pendingRequest = PendingRequest::None;
    m_confirmationRequest = BluezQt::Request<>();
    m_authorizationRequest = BluezQt::Request<>();
    m_authorizeServiceRequest = BluezQt::Request<>();
    m_pinCodeRequest = BluezQt::Request<QString>();
    m_passkeyRequest = BluezQt::Request<quint32>();
}

void BluetoothAgent::requestPinCode(BluezQt::DevicePtr device,
                                    const BluezQt::Request<QString> &request)
{
    if (m_pendingRequest != PendingRequest::None) {
        request.reject();
        return;
    }

    m_pendingRequest = PendingRequest::PinCode;
    m_pinCodeRequest = request;
    setCurrentDevice(device);
    m_devicePassKey.clear();
    emit deviceChanged();
    emit showRequiesDialog();
    emit showRequestDialog();
    showDialog();
}

void BluetoothAgent::displayPinCode(BluezQt::DevicePtr device,
                                    const QString &pinCode)
{
    setCurrentDevice(device);
    m_devicePassKey = pinCode;
    emit deviceChanged();
    emit showPinCode(pinCode);
    emit showRequiesDialog();
    emit showRequestDialog();
    showDialog();
}

void BluetoothAgent::requestPasskey(BluezQt::DevicePtr device, const BluezQt::Request<quint32> &request)
{
    if (m_pendingRequest != PendingRequest::None) {
        request.reject();
        return;
    }

    m_pendingRequest = PendingRequest::Passkey;
    m_passkeyRequest = request;
    setCurrentDevice(device);
    m_devicePassKey.clear();
    emit deviceChanged();
    emit showRequiesDialog();
    emit showRequestDialog();
    showDialog();
}

void BluetoothAgent::displayPasskey(BluezQt::DevicePtr device, const QString &passkey, const QString &entered)
{
    Q_UNUSED(entered)
    setCurrentDevice(device);
    m_devicePassKey = passkey;
    emit deviceChanged();
    emit showPasskey(passkey, entered);
    emit showRequiesDialog();
    emit showRequestDialog();
    showDialog();
}

void BluetoothAgent::registerAgent()
{
    if (m_registerAgent) {
        return;
    }

    BluezQt::PendingCall *call = m_manager->registerAgent(this);

    qCDebug(lcLipstickBtAgentLog) << "BT: bt agent registring";

    connect(call, &BluezQt::PendingCall::finished,
            this, &BluetoothAgent::registerAgentFinished);

}

void BluetoothAgent::createWindow()
{
    m_requestDialogWindow = new HomeWindow();
    m_requestDialogWindow->setGeometry(QRect(QPoint(), QGuiApplication::primaryScreen()->size()));
    m_requestDialogWindow->setCategory(QLatin1String("notification"));
    m_requestDialogWindow->setWindowTitle(tr("Bluetooth confirmation"));
    m_requestDialogWindow->setContextProperty("initialSize", QGuiApplication::primaryScreen()->size());
    m_requestDialogWindow->setContextProperty("bluetoothAgent", this);
    m_requestDialogWindow->setSource(QmlPath::to("bluetooth/RequestConfirmationDialog.qml"));
    m_requestDialogWindow->installEventFilter(new CloseEventEater(this));
}

void BluetoothAgent::pair(const QString &btMacAddress)
{
    m_device = m_manager->deviceForAddress(btMacAddress);
    if (!m_device) {
        qCWarning(lcLipstickBtAgentLog) << "BT: Device not found";
        return;
    }

    BluezQt::PendingCall *pcall = m_device->pair();
    pcall->setUserData(btMacAddress);

    connect(pcall, &BluezQt::PendingCall::finished,
            this, &BluetoothAgent::pairFinished);
}

void BluetoothAgent::connectDevice(const QString &btMacAddress)
{
    m_device = m_manager->deviceForAddress(btMacAddress);
    if (!m_device) {
        qCWarning(lcLipstickBtAgentLog) << "BT: Device not found";
        return;
    }

    m_device->connectToDevice();
}

void BluetoothAgent::disconnectDevice(const QString &btMacAddress)
{
    BluezQt::DevicePtr device = m_manager->deviceForAddress(btMacAddress);
    if (!device) {
        qCWarning(lcLipstickBtAgentLog) << "BT: Device not found";
        return;
    }

    device->disconnectFromDevice();
}

void BluetoothAgent::cancelPairing(const QString &btMacAddress)
{
    BluezQt::DevicePtr device = m_manager->deviceForAddress(btMacAddress);
    if (!device) {
        qCWarning(lcLipstickBtAgentLog) << "BT: Device not found";
        return;
    }

    BluezQt::PendingCall *call = device->cancelPairing();
    connect(call, &BluezQt::PendingCall::finished, this, [this](BluezQt::PendingCall *pendingCall) {
        if (pendingCall->error()) {
            qCWarning(lcLipstickBtAgentLog) << "BT: cancelPairing failed" << pendingCall->errorText();
            emit error(pendingCall->errorText());
        }
    });
}

void BluetoothAgent::pairFinished(BluezQt::PendingCall *call)
{
    if (call->error()) {
        qCWarning(lcLipstickBtAgentLog) << "BT: pairFinished error" << call->errorText();
        emit error(call->errorText());
    } else {
        QString btMacAddress = call->userData().toString();
        m_device = m_manager->deviceForAddress(btMacAddress);
        if (m_device) {
            m_device->connectToDevice();
        }
    }

}

void BluetoothAgent::unPair(const QString &btMacAddress)
{
    m_device = m_manager->deviceForAddress(btMacAddress);
    if (!m_device) {
        return;
    }

    if (m_usableAdapter) {
        m_usableAdapter->removeDevice(m_device);
    }
}

void BluetoothAgent::usableAdapterChanged(BluezQt::AdapterPtr adapter)
{
    if (adapter && m_usableAdapter != adapter) {
        if (m_usableAdapter) {
            disconnect(m_usableAdapter.data(), nullptr, this, nullptr);
        }

        m_usableAdapter = adapter;

        connect(m_usableAdapter.data(), &BluezQt::Adapter::deviceChanged,
                this, &BluetoothAgent::updateConnectedStatus);
        updateConnectedStatus();
        emit adapterAdded(adapter);
        if (!m_registerAgent) {
            registerAgent();
        }
    }
}

void BluetoothAgent::requestConfirmation(BluezQt::DevicePtr device,
                                         const QString &passkey,
                                         const BluezQt::Request<> &request)
{
    if (m_pendingRequest != PendingRequest::None) {
        request.reject();
        return;
    }

    m_pendingRequest = PendingRequest::Confirmation;
    m_confirmationRequest = request;
    setCurrentDevice(device);
    m_devicePassKey = passkey;
    emit deviceChanged();
    emit showRequiesDialog();
    emit showRequestDialog();
    showDialog();
}

void BluetoothAgent::requestAuthorization(BluezQt::DevicePtr device,
                                          const BluezQt::Request<> &request)
{
    if (device && (device->isTrusted() || device->isPaired())) {
        request.accept();
        return;
    }

    qCWarning(lcLipstickBtAgentLog) << "BT: rejecting authorization for untrusted device"
                                    << (device ? device->address() : QString());
    request.reject();
}

void BluetoothAgent::authorizeService(BluezQt::DevicePtr device,
                                      const QString &uuid,
                                      const BluezQt::Request<> &request)
{
    if (device && (device->isTrusted() || device->isPaired())) {
        request.accept();
        return;
    }

    qCWarning(lcLipstickBtAgentLog) << "BT: rejecting service authorization for untrusted device"
                                    << (device ? device->address() : QString())
                                    << "service" << uuid;
    request.reject();
}

void BluetoothAgent::cancel()
{
    qCDebug(lcLipstickBtAgentLog) << "BT: agent request canceled by BlueZ";
    clearPendingRequest();
    hideDialog();
}

void BluetoothAgent::release()
{
    qCDebug(lcLipstickBtAgentLog) << "BT: agent released by BlueZ";
    clearPendingRequest();
    hideDialog();
    m_registerAgent = false;
}

void BluetoothAgent::acceptRequest()
{
    switch (m_pendingRequest) {
    case PendingRequest::Confirmation:
        m_confirmationRequest.accept();
        break;
    case PendingRequest::Authorization:
        m_authorizationRequest.accept();
        break;
    case PendingRequest::AuthorizeService:
        m_authorizeServiceRequest.accept();
        break;
    case PendingRequest::PinCode:
    case PendingRequest::Passkey:
    case PendingRequest::None:
        return;
    }

    clearPendingRequest();
    hideDialog();
}

void BluetoothAgent::rejectRequest()
{
    switch (m_pendingRequest) {
    case PendingRequest::Confirmation:
        m_confirmationRequest.reject();
        break;
    case PendingRequest::Authorization:
        m_authorizationRequest.reject();
        break;
    case PendingRequest::AuthorizeService:
        m_authorizeServiceRequest.reject();
        break;
    case PendingRequest::PinCode:
        m_pinCodeRequest.reject();
        break;
    case PendingRequest::Passkey:
        m_passkeyRequest.reject();
        break;
    case PendingRequest::None:
        return;
    }

    clearPendingRequest();
    hideDialog();
}

void BluetoothAgent::providePinCode(const QString &pinCode)
{
    if (m_pendingRequest != PendingRequest::PinCode) {
        return;
    }

    m_pinCodeRequest.accept(pinCode);
    clearPendingRequest();
    hideDialog();
}

void BluetoothAgent::providePasskey(quint32 passkey)
{
    if (m_pendingRequest != PendingRequest::Passkey) {
        return;
    }

    m_passkeyRequest.accept(passkey);
    clearPendingRequest();
    hideDialog();
}

void BluetoothAgent::initManagerJobResult(BluezQt::InitManagerJob *job)
{
    if (job->error()) {
        qCWarning(lcLipstickBtAgentLog) << "Error initializing Bluetooth manager:" << job->errorText();
    }
}

void BluetoothAgent::registerAgentFinished(BluezQt::PendingCall *call)
{
    if (call->error()) {
        qCWarning(lcLipstickBtAgentLog) << "BT: registerAgent() call failed:" << call->errorText();
        m_registerAgent = false;
        return;
    }

    BluezQt::PendingCall *pcall = m_manager->requestDefaultAgent(this);
    connect(pcall, &BluezQt::PendingCall::finished,
            this, &BluetoothAgent::requestDefaultAgentFinished);

}

void BluetoothAgent::requestDefaultAgentFinished(BluezQt::PendingCall *call)
{
    if (call->error()) {
        qCWarning(lcLipstickBtAgentLog) << "BT: requestDefaultAgent() call failed:" << call->errorText();
        emit error(call->errorText());
        m_registerAgent = false;
        return;
    }
    qCDebug(lcLipstickBtAgentLog) << "BT: bt agent registered as default" << objectPath().path();
    m_registerAgent = true;
}

void BluetoothAgent::updateConnectedStatus()
{
    bool isSomebodyConnected = false;
    if (m_usableAdapter) {
        const QList<QSharedPointer<BluezQt::Device>> devices = m_usableAdapter->devices();
        for (const QSharedPointer<BluezQt::Device> &device : devices) {
            if (device->isConnected()) {
                isSomebodyConnected = true;
                break;
            }
        }
    }

    if (m_connected != isSomebodyConnected) {
        m_connected = isSomebodyConnected;
        emit connectedChanged();
    }
}

void BluetoothAgent::calcAvailable(BluezQt::AdapterPtr adapter)
{
    Q_UNUSED(adapter)
    bool available = !m_manager->adapters().isEmpty();

    if (available != m_available) {
        m_available = available;
        emit availableChanged();
    }

}

bool BluetoothAgent::connected()
{
    return m_connected;
}

bool BluetoothAgent::available()
{
    return m_available;
}

bool BluetoothAgent::windowVisible() const
{
    return m_requestDialogWindow != 0 && m_requestDialogWindow->isVisible();
}

void BluetoothAgent::setWindowVisible(bool visible)
{
    if (visible) {
        showDialog();
    } else {
        if (m_pendingRequest != PendingRequest::None) {
            rejectRequest();
        } else {
            hideDialog();
        }
    }
}

QString BluetoothAgent::deviceAddress() const
{
    return m_deviceAddress;
}

QString BluetoothAgent::devicePassKey() const
{
    return m_devicePassKey;
}

QString BluetoothAgent::deviceName() const
{
    return m_deviceName;
}
