#ifndef BLUEZQT_REQUEST_H
#define BLUEZQT_REQUEST_H

#include <QString>
#include <QVariant>
#include <QSharedPointer>

#define BLUEZQT_EXPORT

namespace BluezQt {

enum RequestOriginatingType { OrgBluezAgent };

struct RequestState {
    bool accepted = false;
    bool rejected = false;
    QString stringValue;
    quint32 uintValue = 0;
};

template<typename T = void>
class Request
{
public:
    Request() = default;
    explicit Request(QSharedPointer<RequestState> state) : m_state(state) { }

    void accept(T returnValue) const {
        if (m_state) { m_state->accepted = true; m_state->stringValue = QString(); m_state->uintValue = 0; Q_UNUSED(returnValue); }
    }
    void reject() const { if (m_state) m_state->rejected = true; }
    void cancel() const { if (m_state) m_state->rejected = true; }
    bool isValid() const { return !m_state.isNull(); }
    QSharedPointer<RequestState> state() const { return m_state; }

private:
    QSharedPointer<RequestState> m_state;
};

template<>
class Request<void>
{
public:
    Request() = default;
    explicit Request(QSharedPointer<RequestState> state) : m_state(state) { }

    void accept() const { if (m_state) m_state->accepted = true; }
    void reject() const { if (m_state) m_state->rejected = true; }
    void cancel() const { if (m_state) m_state->rejected = true; }
    bool isValid() const { return !m_state.isNull(); }
    QSharedPointer<RequestState> state() const { return m_state; }

private:
    QSharedPointer<RequestState> m_state;
};

template<>
class Request<QString>
{
public:
    Request() = default;
    explicit Request(QSharedPointer<RequestState> state) : m_state(state) { }

    void accept(const QString &value) const { if (m_state) { m_state->accepted = true; m_state->stringValue = value; } }
    void reject() const { if (m_state) m_state->rejected = true; }
    void cancel() const { if (m_state) m_state->rejected = true; }
    bool isValid() const { return !m_state.isNull(); }
    QSharedPointer<RequestState> state() const { return m_state; }

private:
    QSharedPointer<RequestState> m_state;
};

template<>
class Request<quint32>
{
public:
    Request() = default;
    explicit Request(QSharedPointer<RequestState> state) : m_state(state) { }

    void accept(quint32 value) const { if (m_state) { m_state->accepted = true; m_state->uintValue = value; } }
    void reject() const { if (m_state) m_state->rejected = true; }
    void cancel() const { if (m_state) m_state->rejected = true; }
    bool isValid() const { return !m_state.isNull(); }
    QSharedPointer<RequestState> state() const { return m_state; }

private:
    QSharedPointer<RequestState> m_state;
};

}

#endif
