#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

// The radio and one connection over it. BluezLink is the real one and
// SimulatedLink a printer made of code.
class Link : public QObject {
    Q_OBJECT

public:
    enum class Radio { Missing, Off, On };

    using QObject::QObject;

    virtual Radio radio() const = 0;
    virtual void turnRadioOn() = 0;
    virtual void startScan() = 0;
    virtual void stopScan() = 0;
    // Ends in opened() or failed().
    virtual void open(const QString &address) = 0;
    virtual void close() = 0;
    // One write at a time; written() follows when the bytes are on their way.
    virtual void write(const QByteArray &bytes) = 0;

signals:
    void radioChanged();
    void found(const QString &address, const QString &name, int rssi);
    void opened();
    // Before it opened: "not-found", "refused", "no-service", "radio-off".
    void failed(const QByteArray &problem);
    // An open connection went away by itself.
    void lost();
    void written();
    void received(const QByteArray &bytes);
};
