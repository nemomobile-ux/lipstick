#ifndef BLUEZQT_OBEXAGENT_H
#define BLUEZQT_OBEXAGENT_H

#include <QObject>
#include <QDBusObjectPath>
#include "obextransfer.h"
#include "obexsession.h"
#include "request.h"

#define BLUEZQT_EXPORT

namespace BluezQt {
class ObexAgent : public QObject
{
    Q_OBJECT
public:
    explicit ObexAgent(QObject *parent = nullptr) : QObject(parent) { }
    virtual ~ObexAgent() = default;
    virtual QDBusObjectPath objectPath() const = 0;
    virtual void authorizePush(ObexTransferPtr, ObexSessionPtr, const Request<QString> &) { }
    virtual void cancel() { }
    virtual void release() { }
};
}
#endif
