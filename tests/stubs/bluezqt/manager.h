#ifndef BLUEZQT_MANAGER_H
#define BLUEZQT_MANAGER_H

#include <QObject>
#include <QList>
#include "adapter.h"
#include "device.h"
#include "pendingcall.h"
#include "initmanagerjob.h"
#include "agent.h"

#define BLUEZQT_EXPORT

namespace BluezQt {

class Manager : public QObject
{
    Q_OBJECT
public:
    explicit Manager(QObject *parent = nullptr) : QObject(parent) { }
    InitManagerJob *init() { return new InitManagerJob(this); }

    DevicePtr deviceForAddress(const QString &address) const { return m_devices.value(address); }
    QList<AdapterPtr> adapters() const { return m_adapters; }
    AdapterPtr usableAdapter() const { return m_usableAdapter; }

    PendingCall *registerAgent(Agent *) { return new PendingCall(this); }
    PendingCall *requestDefaultAgent(Agent *) { return new PendingCall(this); }
    PendingCall *unregisterAgent(Agent *) { return new PendingCall(this); }

    void addDevice(const QString &address, const DevicePtr &device) { m_devices.insert(address.toUpper(), device); m_devices.insert(address, device); }
    void addAdapter(const AdapterPtr &adapter) { m_adapters.append(adapter); }
    void setUsableAdapter(const AdapterPtr &adapter) { m_usableAdapter = adapter; }

Q_SIGNALS:
    void usableAdapterChanged(const BluezQt::AdapterPtr &adapter);
    void adapterAdded(const BluezQt::AdapterPtr &adapter);
    void adapterRemoved(const BluezQt::AdapterPtr &adapter);

private:
    QHash<QString, DevicePtr> m_devices;
    QList<AdapterPtr> m_adapters;
    AdapterPtr m_usableAdapter;
};

}
#endif
