#ifndef BLUEZQT_AGENT_H
#define BLUEZQT_AGENT_H

#include <QObject>
#include <QDBusObjectPath>
#include <QString>
#include "device.h"
#include "request.h"

#define BLUEZQT_EXPORT

namespace BluezQt {

class Agent : public QObject
{
    Q_OBJECT
public:
    enum Capability {
        DisplayOnly = 0,
        DisplayYesNo = 1,
        KeyboardOnly = 2,
        NoInputNoOutput = 3,
    };
    Q_ENUM(Capability)

    explicit Agent(QObject *parent = nullptr) : QObject(parent) { }
    virtual ~Agent() = default;

    virtual QDBusObjectPath objectPath() const = 0;
    virtual Capability capability() const { return DisplayYesNo; }

    virtual void requestPinCode(DevicePtr, const Request<QString> &) { }
    virtual void displayPinCode(DevicePtr, const QString &) { }
    virtual void requestPasskey(DevicePtr, const Request<quint32> &) { }
    virtual void displayPasskey(DevicePtr, const QString &, const QString &) { }
    virtual void requestConfirmation(DevicePtr, const QString &, const Request<> &) { }
    virtual void requestAuthorization(DevicePtr, const Request<> &) { }
    virtual void authorizeService(DevicePtr, const QString &, const Request<> &) { }
    virtual void cancel() { }
    virtual void release() { }
};

}
#endif
