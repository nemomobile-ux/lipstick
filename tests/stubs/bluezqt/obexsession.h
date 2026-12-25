#ifndef BLUEZQT_OBEXSESSION_H
#define BLUEZQT_OBEXSESSION_H

#include <QObject>
#include <QSharedPointer>
#include <QString>
#define BLUEZQT_EXPORT

namespace BluezQt {
class ObexSession : public QObject
{
    Q_OBJECT
public:
    explicit ObexSession(QObject *parent = nullptr) : QObject(parent) { }
    QString destination() const { return m_destination; }
    void setDestination(const QString &d) { m_destination = d; }
private:
    QString m_destination;
};
typedef QSharedPointer<ObexSession> ObexSessionPtr;
}
#endif
