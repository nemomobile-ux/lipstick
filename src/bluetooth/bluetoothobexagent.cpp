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

#include "bluetoothobexagent.h"
#include "homewindow.h"
#include "lipstickqmlpath.h"
#include "logging.h"
#include "notifications/lipsticknotification.h"
#include "notifications/notificationmanager.h"
#include "utilities/closeeventeater.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScreen>
#include <QDBusObjectPath>
#include <QStandardPaths>
#include <QTimer>
#include <QGuiApplication>

#include <BluezQt/ObexManager>
#include <BluezQt/ObexSession>
#include <BluezQt/Device>

BluetoothObexAgent::BluetoothObexAgent(QObject *parent)
    : BluezQt::ObexAgent(parent)
    , m_requestODialogWindow(nullptr)
    , m_obexManager(nullptr)
    , m_manager(nullptr)
    , m_transferStatus(QStringLiteral("idle"))
    , m_bytesTransferred(0)
    , m_bytesTotal(0)
    , m_requestPending(false)
    , m_progressNotificationId(0)
{
    BluezQt::PendingCall* startCall = BluezQt::ObexManager::startService();

    connect(startCall, &BluezQt::PendingCall::finished, this, &BluetoothObexAgent::startServiceFinished);

    m_manager = new BluezQt::Manager(this);
    BluezQt::InitManagerJob *managerJob = m_manager->init();
    connect(managerJob, &BluezQt::InitManagerJob::result, this, [this](BluezQt::InitManagerJob *job) {
        if (job->error()) {
            qCDebug(lcLipstickBtAgentLog) << "BT: obex bluetooth manager init failed:" << job->errorText();
        }
    });
    managerJob->start();

    connect(this, &BluetoothObexAgent::requestConfirmationAccept,
            this, &BluetoothObexAgent::acceptTransfer);
    connect(this, &BluetoothObexAgent::requestConfirmationReject,
            this, &BluetoothObexAgent::rejectTransfer);

    QTimer::singleShot(0, this, SLOT(createWindow()));
}

BluetoothObexAgent::~BluetoothObexAgent()
{
    if (m_obexManager) {
        m_obexManager->unregisterAgent(this);
    }
    delete m_requestODialogWindow;
}

QDBusObjectPath BluetoothObexAgent::objectPath() const
{
    return QDBusObjectPath(QStringLiteral("/org/nemomobile/lipstick/obexagent"));
}

void BluetoothObexAgent::authorizePush(BluezQt::ObexTransferPtr transfer, BluezQt::ObexSessionPtr session, const BluezQt::Request<QString> &request)
{
    if (m_requestPending) {
        request.reject();
        return;
    }

    m_requestPending = true;
    m_pendingRequest = request;
    m_pendingTransfer = transfer;
    m_fileName = transfer->name();
    m_deviceName = session->destination();
    if (m_manager) {
        BluezQt::DevicePtr device = m_manager->deviceForAddress(session->destination());
        if (device && !device->name().isEmpty()) {
            m_deviceName = device->name();
        }
    }
    m_transferName = transfer->name();
    m_temporaryPath.clear();
    m_transferStatus = QStringLiteral("pending");
    m_bytesTransferred = 0;
    m_bytesTotal = transfer ? transfer->size() : 0;

    emit transferChanged();
    emit transferProgressChanged();
    emit showRequiesDialog();
    emit showRequestDialog();
    showDialog();
}

void BluetoothObexAgent::acceptTransfer()
{
    if (!m_requestPending) {
        return;
    }

    QString cachePath = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/obexd");
    QString transferName = m_transferName;

    if (!QDir(cachePath).exists()) {
        QDir(cachePath).mkpath(cachePath);
    }

    QString temporaryPath = QDir(cachePath).filePath(transferName);
    int number = 0;

    while (QFile::exists(temporaryPath)) {
        temporaryPath = cachePath + QLatin1Char('/') + transferName + QStringLiteral("_") + QString::number(number);
        number++;
    }
    m_temporaryPath = temporaryPath;

    if (m_pendingTransfer) {
        connect(m_pendingTransfer.data(), &BluezQt::ObexTransfer::statusChanged,
                this, &BluetoothObexAgent::obexDataTransferFinished);
        connect(m_pendingTransfer.data(), &BluezQt::ObexTransfer::transferredChanged,
                this, &BluetoothObexAgent::updateTransferProgress);
        m_bytesTotal = m_pendingTransfer->size();
    }

    m_transferStatus = QStringLiteral("active");
    emit transferProgressChanged();

    m_pendingRequest.accept(m_temporaryPath);
    m_requestPending = false;
    m_pendingRequest = BluezQt::Request<QString>();
    updateProgressNotification();
    hideDialog();
}

void BluetoothObexAgent::rejectTransfer()
{
    if (!m_requestPending) {
        return;
    }

    m_pendingRequest.reject();
    clearPendingRequest();
    hideDialog();
}

void BluetoothObexAgent::cancel()
{
    qCDebug(lcLipstickBtAgentLog) << "BT: obex agent request canceled";
    if (m_requestPending) {
        clearPendingRequest();
    }
    hideDialog();
}

void BluetoothObexAgent::release()
{
    qCDebug(lcLipstickBtAgentLog) << "BT: obex agent released";
    clearPendingRequest();
    hideDialog();
}

void BluetoothObexAgent::clearPendingRequest()
{
    closeProgressNotification();
    m_requestPending = false;
    m_pendingRequest = BluezQt::Request<QString>();
    m_pendingTransfer = BluezQt::ObexTransferPtr();
    m_temporaryPath.clear();
    m_transferName.clear();
    m_transferStatus = QStringLiteral("idle");
    m_bytesTransferred = 0;
    m_bytesTotal = 0;
    emit transferProgressChanged();
}

void BluetoothObexAgent::startServiceFinished(BluezQt::PendingCall *call)
{
    if (call->error()) {
        qCDebug(lcLipstickBtAgentLog) << Q_FUNC_INFO << call->errorText();
        return;
    }

    m_obexManager = new BluezQt::ObexManager(this);
    BluezQt::InitObexManagerJob* initObexManagerJob = m_obexManager->init();

    connect(initObexManagerJob, &BluezQt::InitObexManagerJob::result, this, &BluetoothObexAgent::obexManagerStartResult);
    initObexManagerJob->start();
}

void BluetoothObexAgent::obexManagerStartResult(BluezQt::InitObexManagerJob *job)
{
    if (job->error()) {
        qCDebug(lcLipstickBtAgentLog) << Q_FUNC_INFO << job->errorText();
        return;
    }
    m_obexManager->registerAgent(this);
}

void BluetoothObexAgent::cancelActiveTransfer()
{
    if (m_requestPending) {
        rejectTransfer();
        return;
    }

    if (m_pendingTransfer && m_transferStatus == QStringLiteral("active")) {
        m_pendingTransfer->cancel();
    }
}

void BluetoothObexAgent::updateTransferProgress()
{
    if (!m_pendingTransfer) {
        return;
    }

    m_bytesTransferred = m_pendingTransfer->transferred();
    m_bytesTotal = m_pendingTransfer->size();
    m_transferStatus = statusToString(m_pendingTransfer->status());
    updateProgressNotification();
    emit transferProgressChanged();
}

void BluetoothObexAgent::updateProgressNotification()
{
    NotificationManager *nm = NotificationManager::instance();
    if (!nm || m_transferName.isEmpty()) {
        return;
    }

    QVariantHash hints;
    hints.insert(LipstickNotification::HINT_PROGRESS,
        m_bytesTotal > 0 ? qBound<qreal>(0.0, qreal(m_bytesTransferred) / qreal(m_bytesTotal), 1.0) : -1.0);
    hints.insert(LipstickNotification::HINT_RESIDENT, true);

    m_progressNotificationId = nm->Notify(QStringLiteral("Bluetooth file transfer"),
        m_progressNotificationId,
        QStringLiteral("icon-system-bluetooth"),
        tr("%1 from %2").arg(m_transferName, m_deviceName),
        tr("Receiving file"),
        QStringList(),
        hints,
        0);
}

void BluetoothObexAgent::closeProgressNotification()
{
    if (m_progressNotificationId == 0) {
        return;
    }

    if (NotificationManager *nm = NotificationManager::instance()) {
        nm->CloseNotification(m_progressNotificationId);
    }
    m_progressNotificationId = 0;
}

void BluetoothObexAgent::cleanupTemporaryFile()
{
    if (!m_temporaryPath.isEmpty() && QFile::exists(m_temporaryPath)) {
        QFile::remove(m_temporaryPath);
    }
}

QString BluetoothObexAgent::statusToString(BluezQt::ObexTransfer::Status status) const
{
    switch (status) {
    case BluezQt::ObexTransfer::Queued:
        return QStringLiteral("queued");
    case BluezQt::ObexTransfer::Active:
        return QStringLiteral("active");
    case BluezQt::ObexTransfer::Suspended:
        return QStringLiteral("suspended");
    case BluezQt::ObexTransfer::Complete:
        return QStringLiteral("complete");
    case BluezQt::ObexTransfer::Error:
        return QStringLiteral("error");
    default:
        return QStringLiteral("unknown");
    }
}

void BluetoothObexAgent::obexDataTransferFinished(BluezQt::ObexTransfer::Status status)
{
    if (m_transferName.isEmpty() && m_temporaryPath.isEmpty()) {
        return;
    }

    qCWarning(lcLipstickBtAgentLog) << "BT: obex transfer status changed to" << statusToString(status)
                                    << "name" << m_transferName << "temp" << m_temporaryPath
                                    << "bytes" << (m_pendingTransfer ? m_pendingTransfer->transferred() : 0)
                                    << "/" << (m_pendingTransfer ? m_pendingTransfer->size() : 0);

    if (m_pendingTransfer) {
        m_bytesTransferred = m_pendingTransfer->transferred();
        m_bytesTotal = m_pendingTransfer->size();
    }
    m_transferStatus = statusToString(status);

    if (status != BluezQt::ObexTransfer::Complete && status != BluezQt::ObexTransfer::Error) {
        updateProgressNotification();
        emit transferProgressChanged();
        return;
    }

    closeProgressNotification();
    emit transferProgressChanged();

    if (status == BluezQt::ObexTransfer::Complete) {
        QString downloadsDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + QStringLiteral("/bluetooth");
        if (!QDir(downloadsDir).exists()) {
            QDir().mkpath(downloadsDir);
        }

        QString resultPath = QDir(downloadsDir).absoluteFilePath(m_transferName);
        int number = 1;
        while (QFile::exists(resultPath)) {
            resultPath = QDir(downloadsDir).absoluteFilePath(QStringLiteral("%1 (%2)").arg(m_transferName, QString::number(number)));
            number++;
        }

        if (QFile::rename(m_temporaryPath, resultPath)) {
            emit transferFinished(resultPath);
            if (NotificationManager *nm = NotificationManager::instance()) {
                nm->Notify(QStringLiteral("Bluetooth file transfer"),
                           0,
                           QStringLiteral("icon-system-bluetooth"),
                           tr("File received"),
                           tr("%1 was received from %2").arg(m_transferName, m_deviceName),
                           QStringList(),
                           QVariantHash(),
                           -1);
            }
        } else {
            qCWarning(lcLipstickBtAgentLog) << "BT: failed to move received file to" << resultPath;
            cleanupTemporaryFile();
            emit transferError();
            if (NotificationManager *nm = NotificationManager::instance()) {
                nm->Notify(QStringLiteral("Bluetooth file transfer"),
                           0,
                           QStringLiteral("icon-system-bluetooth"),
                           tr("File transfer failed"),
                           tr("Could not save %1 from %2").arg(m_transferName, m_deviceName),
                           QStringList(),
                           QVariantHash(),
                           -1);
            }
        }
        m_pendingTransfer = BluezQt::ObexTransferPtr();
        m_temporaryPath.clear();
        m_transferName.clear();
    } else if (status == BluezQt::ObexTransfer::Error) {
        const bool transferLooksComplete = m_bytesTotal > 0
            && m_bytesTransferred >= m_bytesTotal
            && !m_temporaryPath.isEmpty()
            && QFile::exists(m_temporaryPath)
            && QFileInfo(m_temporaryPath).size() == static_cast<qint64>(m_bytesTotal);

        if (transferLooksComplete) {
            qCWarning(lcLipstickBtAgentLog) << "BT: obex transfer reported error after complete payload, saving file";
            QString downloadsDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + QStringLiteral("/bluetooth");
            if (!QDir(downloadsDir).exists()) {
                QDir().mkpath(downloadsDir);
            }

            QString resultPath = QDir(downloadsDir).absoluteFilePath(m_transferName);
            int number = 1;
            while (QFile::exists(resultPath)) {
                resultPath = QDir(downloadsDir).absoluteFilePath(QStringLiteral("%1 (%2)").arg(m_transferName, QString::number(number)));
                number++;
            }

            if (QFile::rename(m_temporaryPath, resultPath)) {
                emit transferFinished(resultPath);
                if (NotificationManager *nm = NotificationManager::instance()) {
                    nm->Notify(QStringLiteral("Bluetooth file transfer"),
                               0,
                               QStringLiteral("icon-system-bluetooth"),
                               tr("File received"),
                               tr("%1 was received from %2").arg(m_transferName, m_deviceName),
                               QStringList(),
                               QVariantHash(),
                               -1);
                }
                m_pendingTransfer = BluezQt::ObexTransferPtr();
                m_temporaryPath.clear();
                m_transferName.clear();
                return;
            }
        }

        cleanupTemporaryFile();
        const QString failedName = m_transferName;
        const QString failedDevice = m_deviceName;
        m_pendingTransfer = BluezQt::ObexTransferPtr();
        m_temporaryPath.clear();
        m_transferName.clear();
        emit transferError();
        if (NotificationManager *nm = NotificationManager::instance()) {
            nm->Notify(QStringLiteral("Bluetooth file transfer"),
                       0,
                       QStringLiteral("icon-system-bluetooth"),
                       tr("File transfer failed"),
                       tr("Transfer of %1 from %2 failed").arg(failedName, failedDevice),
                       QStringList(),
                       QVariantHash(),
                       -1);
        }
    }
}

void BluetoothObexAgent::createWindow()
{
    m_requestODialogWindow = new HomeWindow();
    m_requestODialogWindow->setGeometry(QRect(QPoint(), QGuiApplication::primaryScreen()->size()));
    m_requestODialogWindow->setCategory(QLatin1String("notification"));
    m_requestODialogWindow->setWindowTitle(tr("Bluetooth file transfer"));
    m_requestODialogWindow->setContextProperty("initialSize", QGuiApplication::primaryScreen()->size());
    m_requestODialogWindow->setContextProperty("bluetoothObexAgent", this);
    m_requestODialogWindow->setSource(QmlPath::to("bluetooth/RequestObexDialog.qml"));
    m_requestODialogWindow->installEventFilter(new CloseEventEater(this));
}

void BluetoothObexAgent::showDialog()
{
    if (m_requestODialogWindow && !m_requestODialogWindow->isVisible()) {
        m_requestODialogWindow->show();
        emit windowVisibleChanged();
    }
}

void BluetoothObexAgent::hideDialog()
{
    if (m_requestODialogWindow && m_requestODialogWindow->isVisible()) {
        m_requestODialogWindow->hide();
        emit windowVisibleChanged();
    }
}

bool BluetoothObexAgent::windowVisible() const
{
    return m_requestODialogWindow != 0 && m_requestODialogWindow->isVisible();
}

void BluetoothObexAgent::setWindowVisible(bool visible)
{
    if (visible) {
        showDialog();
    } else {
        if (m_requestPending) {
            rejectTransfer();
        } else {
            hideDialog();
        }
    }
}

QString BluetoothObexAgent::deviceName() const
{
    return m_deviceName;
}

QString BluetoothObexAgent::fileName() const
{
    return m_fileName;
}

QString BluetoothObexAgent::transferStatus() const
{
    return m_transferStatus;
}

quint64 BluetoothObexAgent::bytesTransferred() const
{
    return m_bytesTransferred;
}

quint64 BluetoothObexAgent::bytesTotal() const
{
    return m_bytesTotal;
}
