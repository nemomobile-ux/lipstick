#ifndef BLUEZQT_INITOBEXMANAGERJOB_H
#define BLUEZQT_INITOBEXMANAGERJOB_H

#include <QObject>
#include <QString>
#define BLUEZQT_EXPORT

namespace BluezQt {
class ObexManager;
class InitObexManagerJob : public QObject
{
    Q_OBJECT
public:
    explicit InitObexManagerJob(QObject *parent = nullptr) : QObject(parent) { }
    void start() { }
    bool error() const { return m_error; }
    QString errorText() const { return m_errorText; }
Q_SIGNALS:
    void result(BluezQt::InitObexManagerJob *job);
private:
    bool m_error = false;
    QString m_errorText;
};
}
#endif
