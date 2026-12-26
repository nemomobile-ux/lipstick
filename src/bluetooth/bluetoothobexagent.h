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


#ifndef BLUETOOTHOBEXAGENT_H
#define BLUETOOTHOBEXAGENT_H

#include <BluezQt/ObexAgent>
#include <BluezQt/ObexTransfer>
#include <BluezQt/PendingCall>
#include <BluezQt/InitObexManagerJob>
#include <BluezQt/Request>
#include <BluezQt/InitManagerJob>
#include <BluezQt/Manager>

#include "lipstickglobal.h"

class HomeWindow;

class LIPSTICK_EXPORT BluetoothObexAgent : public BluezQt::ObexAgent {
    Q_OBJECT
    Q_PROPERTY(bool windowVisible READ windowVisible WRITE setWindowVisible NOTIFY windowVisibleChanged)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY transferChanged)
    Q_PROPERTY(QString fileName READ fileName NOTIFY transferChanged)
    Q_PROPERTY(QString transferStatus READ transferStatus NOTIFY transferProgressChanged)
    Q_PROPERTY(quint64 bytesTransferred READ bytesTransferred NOTIFY transferProgressChanged)
    Q_PROPERTY(quint64 bytesTotal READ bytesTotal NOTIFY transferProgressChanged)

public:
    explicit BluetoothObexAgent(QObject* parent = nullptr);
    ~BluetoothObexAgent();

    QDBusObjectPath objectPath() const override;
    void authorizePush(BluezQt::ObexTransferPtr transfer, BluezQt::ObexSessionPtr session, const BluezQt::Request<QString>& request) override;
    void cancel() override;
    void release() override;

    Q_INVOKABLE void acceptTransfer();
    Q_INVOKABLE void rejectTransfer();
    Q_INVOKABLE void cancelActiveTransfer();

    bool windowVisible() const;
    void setWindowVisible(bool visible);

    QString deviceName() const;
    QString fileName() const;
    QString transferStatus() const;
    quint64 bytesTransferred() const;
    quint64 bytesTotal() const;

signals:
    void showRequiesDialog();
    void showRequestDialog();
    void requestConfirmationAccept();
    void requestConfirmationReject();
    void transferError();
    void transferFinished(QString resultPath);

    void windowVisibleChanged();
    void transferChanged();
    void transferProgressChanged();

public slots:
    void createWindow();

private slots:
    void startServiceFinished(BluezQt::PendingCall *call);
    void obexManagerStartResult(BluezQt::InitObexManagerJob *job);
    void obexDataTransferFinished(BluezQt::ObexTransfer::Status status);

private:
    void showDialog();
    void hideDialog();
    void clearPendingRequest();
    void updateTransferProgress();
    void updateProgressNotification();
    void closeProgressNotification();
    void cleanupTemporaryFile();
    QString statusToString(BluezQt::ObexTransfer::Status status) const;

    HomeWindow *m_requestODialogWindow;

    BluezQt::ObexManager *m_obexManager;
    BluezQt::Manager *m_manager;
    QString m_temporaryPath;
    QString m_transferName;

    QString m_deviceName;
    QString m_fileName;
    QString m_transferStatus;
    quint64 m_bytesTransferred;
    quint64 m_bytesTotal;

    BluezQt::Request<QString> m_pendingRequest;
    BluezQt::ObexTransferPtr m_pendingTransfer;
    bool m_requestPending;
    uint m_progressNotificationId;
};

#endif // BLUETOOTHOBEXAGENT_H
