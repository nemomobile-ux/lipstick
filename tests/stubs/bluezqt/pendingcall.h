#ifndef BLUEZQT_PENDINGCALL_H
#define BLUEZQT_PENDINGCALL_H

#include <QObject>
#include <QString>
#include <QVariant>

#define BLUEZQT_EXPORT

namespace BluezQt {

class PendingCall : public QObject
{
    Q_OBJECT
public:
    explicit PendingCall(QObject *parent = nullptr) : QObject(parent) { }
    bool isError() const { return m_error; }
    bool error() const { return m_error; }
    QString errorText() const { return m_errorText; }
    QVariant userData() const { return m_userData; }
    void setUserData(const QVariant &data) { m_userData = data; }
    QVariant value() const { return m_value; }
    void setError(const QString &text) { m_error = true; m_errorText = text; }
    void setValue(const QVariant &value) { m_value = value; }

Q_SIGNALS:
    void finished(BluezQt::PendingCall *call);

private:
    bool m_error = false;
    QString m_errorText;
    QVariant m_userData;
    QVariant m_value;
};

}
#endif
