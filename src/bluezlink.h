#pragma once

#include "link.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusServiceWatcher>
#include <QMap>
#include <QTimer>
#include <QVariantMap>

#include <functional>

// Everything BlueZ tells about one object: interface to properties.
using BluezInterfaces = QMap<QString, QVariantMap>;
using BluezObjects = QMap<QDBusObjectPath, BluezInterfaces>;
Q_DECLARE_METATYPE(BluezInterfaces)
Q_DECLARE_METATYPE(BluezObjects)

// The printer over Bluetooth LE, through BlueZ's own D-Bus interface, so there
// is nothing to pair and nothing to install.
class BluezLink : public Link {
    Q_OBJECT

public:
    // Tests pass a private bus with a pretend BlueZ on it.
    explicit BluezLink(const QDBusConnection &bus = QDBusConnection::systemBus(), QObject *parent = nullptr);
    ~BluezLink() override;

    Radio radio() const override;
    void turnRadioOn() override;
    void startScan() override;
    void stopScan() override;
    void open(const QString &address) override;
    void close() override;
    void write(const QByteArray &bytes) override;

private slots:
    void interfacesAdded(const QDBusMessage &message);
    void interfacesRemoved(const QDBusMessage &message);
    void propertiesChanged(const QDBusMessage &message);

private:
    enum class Stage { Closed, Finding, Connecting, Resolving, Subscribing, Open };

    void loadObjects();
    void merge(const QString &path, const BluezInterfaces &interfaces);
    QString adapter() const;
    QString devicePath(const QString &address) const;
    void report(const QString &path);
    void updateScan();
    void connectDevice();
    void tryAgain();
    void subscribe();
    void giveUp(const QByteArray &problem);
    void reset();
    void writeNext();
    void call(const QString &path, const QString &interface, const QString &method, const QVariantList &arguments,
              int timeout, std::function<void(const QDBusMessage &)> then = {});

    QDBusConnection m_bus;
    QDBusServiceWatcher m_watcher;
    QMap<QString, BluezInterfaces> m_objects;
    Radio m_lastRadio = Radio::Missing;

    bool m_scanWanted = false;
    bool m_scanning = false;

    Stage m_stage = Stage::Closed;
    int m_attempt = 0;     // so a late answer to an earlier try is dropped
    int m_retries = 0;
    QString m_address;
    QString m_device;
    QString m_writer;
    QString m_notifier;
    int m_chunk = 20;
    QString m_writeType;
    QTimer m_timeout;

    QByteArray m_outgoing;
    bool m_writing = false;
};
