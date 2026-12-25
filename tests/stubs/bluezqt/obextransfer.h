#ifndef BLUEZQT_OBEXTRANSFER_H
#define BLUEZQT_OBEXTRANSFER_H

#include <QObject>
#include <QSharedPointer>
#include <QString>

#define BLUEZQT_EXPORT

namespace BluezQt {
class ObexTransfer : public QObject
{
    Q_OBJECT
public:
    enum Status { Queued, Active, Suspended, Complete, Error };
    Q_ENUM(Status)

    explicit ObexTransfer(QObject *parent = nullptr) : QObject(parent) { }
    QString name() const { return m_name; }
    void setName(const QString &name) { m_name = name; }
    quint64 size() const { return m_size; }
    void setSize(quint64 size) { m_size = size; }
    quint64 transferred() const { return m_transferred; }
    void setTransferred(quint64 transferred) { m_transferred = transferred; emit transferredChanged(transferred); }
    Status status() const { return m_status; }
    void setStatus(Status status) { m_status = status; emit statusChanged(status); }
    void cancel() { m_cancelCalled = true; }
    bool cancelCalled() const { return m_cancelCalled; }

Q_SIGNALS:
    void statusChanged(BluezQt::ObexTransfer::Status status);
    void transferredChanged(quint64 transferred);

private:
    QString m_name;
    quint64 m_size = 0;
    quint64 m_transferred = 0;
    Status m_status = Queued;
    bool m_cancelCalled = false;
};
typedef QSharedPointer<ObexTransfer> ObexTransferPtr;
}
#endif
