#ifndef BLUEZQT_INITMANAGERJOB_H
#define BLUEZQT_INITMANAGERJOB_H

#include <QObject>
#include <QString>
#define BLUEZQT_EXPORT

namespace BluezQt {
class Manager;
class InitManagerJob : public QObject
{
    Q_OBJECT
public:
    explicit InitManagerJob(QObject *parent = nullptr) : QObject(parent) { }
    void start() { }
    bool error() const { return m_error; }
    QString errorText() const { return m_errorText; }
    Manager *manager() const { return nullptr; }
    void setError(const QString &text) { m_error = true; m_errorText = text; }
Q_SIGNALS:
    void result(BluezQt::InitManagerJob *job);
private:
    bool m_error = false;
    QString m_errorText;
};
}
#endif
