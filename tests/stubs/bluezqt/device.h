#ifndef BLUEZQT_DEVICE_H
#define BLUEZQT_DEVICE_H

#include <QObject>
#include <QSharedPointer>
#include <QString>
#include "pendingcall.h"

#define BLUEZQT_EXPORT

namespace BluezQt {

class Device : public QObject
{
    Q_OBJECT
public:
    explicit Device(const QString &address = QString(), QObject *parent = nullptr)
        : QObject(parent), m_address(address), m_name(address) { }

    QString address() const { return m_address; }
    QString name() const { return m_name; }
    void setName(const QString &name) { m_name = name; }
    bool isConnected() const { return m_connected; }
    void setConnected(bool connected) { m_connected = connected; }
    bool isTrusted() const { return m_trusted; }
    void setTrusted(bool trusted) { m_trusted = trusted; }
    bool isPaired() const { return m_paired; }
    void setPaired(bool paired) { m_paired = paired; }

    PendingCall *pair() { return new PendingCall(this); }
    PendingCall *connectToDevice() { return new PendingCall(this); }
    PendingCall *disconnectFromDevice() { return new PendingCall(this); }
    PendingCall *cancelPairing() { return new PendingCall(this); }

private:
    QString m_address;
    QString m_name;
    bool m_connected = false;
    bool m_trusted = false;
    bool m_paired = false;
};

typedef QSharedPointer<Device> DevicePtr;
}
#endif
