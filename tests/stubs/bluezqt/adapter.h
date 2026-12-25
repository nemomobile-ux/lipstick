#ifndef BLUEZQT_ADAPTER_H
#define BLUEZQT_ADAPTER_H

#include <QObject>
#include <QList>
#include <QSharedPointer>
#include "device.h"
#include "pendingcall.h"

#define BLUEZQT_EXPORT

namespace BluezQt {

class Adapter : public QObject
{
    Q_OBJECT
public:
    explicit Adapter(QObject *parent = nullptr) : QObject(parent) { }
    QList<DevicePtr> devices() const { return m_devices; }
    void addDevice(const DevicePtr &device) { m_devices.append(device); }
    PendingCall *removeDevice(const DevicePtr &device) { m_devices.removeAll(device); return new PendingCall(this); }

Q_SIGNALS:
    void deviceChanged(const BluezQt::DevicePtr &device);

private:
    QList<DevicePtr> m_devices;
};

typedef QSharedPointer<Adapter> AdapterPtr;
}
#endif
