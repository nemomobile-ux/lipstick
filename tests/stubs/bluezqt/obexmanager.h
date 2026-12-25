#ifndef BLUEZQT_OBEXMANAGER_H
#define BLUEZQT_OBEXMANAGER_H

#include <QObject>
#include "initobexmanagerjob.h"
#include "pendingcall.h"
#include "obexagent.h"

#define BLUEZQT_EXPORT

namespace BluezQt {
class ObexManager : public QObject
{
    Q_OBJECT
public:
    explicit ObexManager(QObject *parent = nullptr) : QObject(parent) { }
    InitObexManagerJob *init() { return new InitObexManagerJob(this); }
    PendingCall *registerAgent(ObexAgent *) { return new PendingCall(this); }
    PendingCall *unregisterAgent(ObexAgent *) { return new PendingCall(this); }
    static PendingCall *startService() { return new PendingCall(); }
};
}
#endif
