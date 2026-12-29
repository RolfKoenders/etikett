#include "bluezlink.h"

#include "protocol.h"

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace {

const QString kBluez = "org.bluez";
const QString kAdapter = "org.bluez.Adapter1";
const QString kDevice = "org.bluez.Device1";
const QString kLowEnergy = "org.bluez.Bearer.LE1";
const QString kCharacteristic = "org.bluez.GattCharacteristic1";
const QString kProperties = "org.freedesktop.DBus.Properties";
const QString kManager = "org.freedesktop.DBus.ObjectManager";

QString uuid(const char *shortened) {
    return QString("0000%1-0000-1000-8000-00805f9b34fb").arg(shortened);
}

// The printer offers the same serial line under several services. Each pair is
// where to write and where answers come in, the one everybody uses first.
const QList<QPair<QString, QString>> &lines() {
    static const QList<QPair<QString, QString>> pairs{
        {uuid("2af1"), uuid("2af0")},
        {uuid("ff02"), uuid("ff01")},
        {"49535343-8841-43f4-a8d4-ecbe34729bb3", "49535343-1e4d-4bd9-ba61-23c647249616"},
    };
    return pairs;
}

constexpr int kFindTimeout = 15000;
constexpr int kConnectTimeout = 25000;
constexpr int kResolveTimeout = 15000;
constexpr int kChunkPause = 20;
constexpr int kLargestChunk = 200;

} // namespace

BluezLink::BluezLink(const QDBusConnection &bus, QObject *parent)
    : Link(parent), m_bus(bus), m_watcher(kBluez, bus, QDBusServiceWatcher::WatchForOwnerChange) {
    qDBusRegisterMetaType<BluezInterfaces>();
    qDBusRegisterMetaType<BluezObjects>();
    m_bus.connect(kBluez, {}, kManager, "InterfacesAdded", this, SLOT(interfacesAdded(QDBusMessage)));
    m_bus.connect(kBluez, {}, kManager, "InterfacesRemoved", this, SLOT(interfacesRemoved(QDBusMessage)));
    m_bus.connect(kBluez, {}, kProperties, "PropertiesChanged", this, SLOT(propertiesChanged(QDBusMessage)));
    connect(&m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &, const QString &owner) {
                m_objects.clear();
                m_scanning = false;
                if (m_stage == Stage::Open) {
                    reset();
                    emit lost();
                }
                if (owner.isEmpty())
                    merge({}, {});
                else
                    loadObjects();
            });
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, [this] { giveUp("not-found"); });
    loadObjects();
}

BluezLink::~BluezLink() {
    // Without a wait: the messages leave with the connection's next flush.
    if (m_scanning)
        m_bus.send(QDBusMessage::createMethodCall(kBluez, adapter(), kAdapter, "StopDiscovery"));
    if (m_stage != Stage::Closed && !m_device.isEmpty())
        m_bus.send(QDBusMessage::createMethodCall(kBluez, m_device, kDevice, "Disconnect"));
}

void BluezLink::call(const QString &path, const QString &interface, const QString &method, const QVariantList &arguments,
                     int timeout, std::function<void(const QDBusMessage &)> then) {
    QDBusMessage message = QDBusMessage::createMethodCall(kBluez, path, interface, method);
    message.setArguments(arguments);
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(message, timeout), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, then] {
        watcher->deleteLater();
        if (then)
            then(watcher->reply());
    });
}

void BluezLink::loadObjects() {
    call("/", kManager, "GetManagedObjects", {}, 5000, [this](const QDBusMessage &reply) {
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            const auto objects = qdbus_cast<BluezObjects>(reply.arguments().constFirst());
            for (auto it = objects.begin(); it != objects.end(); ++it)
                merge(it.key().path(), it.value());
        }
        // Tells that the radio is known now, also when there is none.
        emit radioChanged();
    });
}

void BluezLink::merge(const QString &path, const BluezInterfaces &interfaces) {
    for (auto it = interfaces.begin(); it != interfaces.end(); ++it) {
        QVariantMap &properties = m_objects[path][it.key()];
        for (auto p = it.value().begin(); p != it.value().end(); ++p)
            properties[p.key()] = p.value();
    }
    if (const Radio now = radio(); now != m_lastRadio) {
        m_lastRadio = now;
        if (now != Radio::On) {
            m_scanning = false;
            if (m_stage == Stage::Open) {
                reset();
                emit lost();
            } else if (m_stage != Stage::Closed) {
                giveUp("radio-off");
            }
        }
        emit radioChanged();
        updateScan();
    }
    if (interfaces.contains(kDevice))
        report(path);
}

QString BluezLink::adapter() const {
    QString first;
    for (auto it = m_objects.begin(); it != m_objects.end(); ++it) {
        if (!it->contains(kAdapter))
            continue;
        if (it->value(kAdapter).value("Powered").toBool())
            return it.key();
        if (first.isEmpty())
            first = it.key();
    }
    return first;
}

Link::Radio BluezLink::radio() const {
    const QString path = adapter();
    if (path.isEmpty())
        return Radio::Missing;
    return m_objects[path][kAdapter].value("Powered").toBool() ? Radio::On : Radio::Off;
}

void BluezLink::turnRadioOn() {
    const QString path = adapter();
    if (!path.isEmpty())
        call(path, kProperties, "Set", {kAdapter, "Powered", QVariant::fromValue(QDBusVariant(true))}, 5000,
             [this](const QDBusMessage &reply) {
                 if (reply.type() == QDBusMessage::ErrorMessage)
                     emit failed("radio-blocked");
             });
}

QString BluezLink::devicePath(const QString &address) const {
    for (auto it = m_objects.begin(); it != m_objects.end(); ++it)
        if (it->value(kDevice).value("Address").toString().compare(address, Qt::CaseInsensitive) == 0)
            return it.key();
    return {};
}

void BluezLink::report(const QString &path) {
    const QVariantMap device = m_objects.value(path).value(kDevice);
    const QString name = device.value("Name", device.value("Alias")).toString();
    if (!Protocol::isPrinterName(name.toUtf8()))
        return;
    const QString address = device.value("Address").toString();
    // BlueZ also remembers printers that are off. One with a signal is there.
    const bool here = device.contains("RSSI") || device.value("Connected").toBool();
    if (here && m_scanWanted)
        emit found(address, name, device.value("RSSI", -50).toInt());
    if (m_stage == Stage::Finding && here && address.compare(m_address, Qt::CaseInsensitive) == 0) {
        m_device = path;
        connectDevice();
    }
}

void BluezLink::startScan() {
    m_scanWanted = true;
    for (const QString &path : m_objects.keys())
        report(path);
    updateScan();
}

void BluezLink::stopScan() {
    m_scanWanted = false;
    updateScan();
}

void BluezLink::updateScan() {
    // Connecting while the radio also listens around often fails.
    const bool wanted = m_stage == Stage::Finding || (m_scanWanted && m_stage == Stage::Closed);
    const QString path = adapter();
    if (path.isEmpty() || radio() != Radio::On || wanted == m_scanning)
        return;
    m_scanning = wanted;
    if (wanted) {
        call(path, kAdapter, "SetDiscoveryFilter", {QVariantMap{{"Transport", "le"}}}, 5000);
        call(path, kAdapter, "StartDiscovery", {}, 10000, [this](const QDBusMessage &reply) {
            if (reply.type() == QDBusMessage::ErrorMessage && !reply.errorName().endsWith("InProgress"))
                m_scanning = false;
        });
    } else {
        call(path, kAdapter, "StopDiscovery", {}, 5000);
    }
}

void BluezLink::open(const QString &address) {
    reset();
    if (radio() != Radio::On) {
        // Let the caller's own bookkeeping finish first.
        QMetaObject::invokeMethod(this, [this] { emit failed("radio-off"); }, Qt::QueuedConnection);
        return;
    }
    m_address = address;
    m_retries = 0;
    m_stage = Stage::Finding;
    m_device = devicePath(address);
    const QVariantMap device = m_objects.value(m_device).value(kDevice);
    if (device.contains("RSSI") || device.value("Connected").toBool()) {
        connectDevice();
    } else {
        m_timeout.start(kFindTimeout);
        updateScan();
    }
}

void BluezLink::connectDevice() {
    m_stage = Stage::Connecting;
    m_timeout.stop();
    updateScan();
    const int attempt = ++m_attempt;
    // The printer speaks classic Bluetooth as well, and BlueZ tries that first
    // when it may choose. Older versions can't be told which.
    const QString bearer = m_objects.value(m_device).contains(kLowEnergy) ? kLowEnergy : kDevice;
    call(m_device, bearer, "Connect", {}, kConnectTimeout, [this, attempt](const QDBusMessage &reply) {
        if (attempt != m_attempt || m_stage != Stage::Connecting)
            return;
        if (reply.type() == QDBusMessage::ErrorMessage && !reply.errorName().endsWith("AlreadyConnected")) {
            tryAgain();
            return;
        }
        m_stage = Stage::Resolving;
        m_timeout.start(kResolveTimeout);
        subscribe();
    });
}

// The first try after the printer woke up often fails. And BlueZ takes two
// seconds to hang up, in which it calls the printer connected and refuses to
// talk to it, so the tries together outlast that.
void BluezLink::tryAgain() {
    if (++m_retries > 5) {
        giveUp("refused");
        return;
    }
    m_stage = Stage::Connecting;
    m_timeout.stop();
    const int attempt = ++m_attempt;
    QTimer::singleShot(600, this, [this, attempt] {
        if (attempt == m_attempt && m_stage == Stage::Connecting)
            connectDevice();
    });
}

void BluezLink::subscribe() {
    if (m_stage != Stage::Resolving || !m_objects.value(m_device).value(kDevice).value("ServicesResolved").toBool())
        return;
    QMap<QString, QString> paths;
    for (auto it = m_objects.lowerBound(m_device + '/'); it != m_objects.end() && it.key().startsWith(m_device + '/'); ++it)
        if (it->contains(kCharacteristic))
            paths.insert(it->value(kCharacteristic).value("UUID").toString().toLower(), it.key());
    m_writer.clear();
    for (const auto &line : lines()) {
        if (paths.contains(line.first) && paths.contains(line.second)) {
            m_writer = paths[line.first];
            m_notifier = paths[line.second];
            break;
        }
    }
    if (m_writer.isEmpty()) {
        giveUp("no-service");
        return;
    }
    // A write without an answer has to fit in one packet, less its 3 byte head.
    const int mtu = m_objects[m_writer][kCharacteristic].value("MTU").toInt();
    m_chunk = mtu > 23 ? qMin(kLargestChunk, mtu - 3) : 20;
    const QStringList flags = m_objects[m_writer][kCharacteristic].value("Flags").toStringList();
    m_writeType = flags.contains("write") && !flags.contains("write-without-response") ? "request" : "command";
    m_stage = Stage::Subscribing;
    const int attempt = m_attempt;
    call(m_notifier, kCharacteristic, "StartNotify", {}, 10000, [this, attempt](const QDBusMessage &reply) {
        if (attempt != m_attempt || m_stage != Stage::Subscribing)
            return;
        if (reply.type() == QDBusMessage::ErrorMessage) {
            tryAgain();
            return;
        }
        m_timeout.stop();
        m_stage = Stage::Open;
        emit opened();
    });
}

void BluezLink::giveUp(const QByteArray &problem) {
    reset();
    updateScan();
    emit failed(problem);
}

void BluezLink::reset() {
    const Stage was = m_stage;
    m_stage = Stage::Closed;
    ++m_attempt;
    m_timeout.stop();
    m_outgoing.clear();
    m_writing = false;
    if (was != Stage::Closed && was != Stage::Finding && !m_device.isEmpty())
        call(m_device, kDevice, "Disconnect", {}, 5000);
    m_device.clear();
}

void BluezLink::close() {
    reset();
    updateScan();
}

void BluezLink::write(const QByteArray &bytes) {
    if (m_stage != Stage::Open)
        return;
    m_outgoing += bytes;
    if (!m_writing)
        writeNext();
}

void BluezLink::writeNext() {
    if (m_outgoing.isEmpty()) {
        m_writing = false;
        emit written();
        return;
    }
    m_writing = true;
    const QByteArray chunk = m_outgoing.left(m_chunk);
    m_outgoing.remove(0, chunk.size());
    const int attempt = m_attempt;
    call(m_writer, kCharacteristic, "WriteValue", {chunk, QVariantMap{{"type", m_writeType}}}, 10000,
         [this, attempt, last = m_outgoing.isEmpty()](const QDBusMessage &reply) {
             if (attempt != m_attempt)
                 return;
             if (reply.type() == QDBusMessage::ErrorMessage) {
                 reset();
                 updateScan();
                 emit lost();
                 return;
             }
             // The printer has little memory and says nothing when it overflows.
             QTimer::singleShot(last ? 0 : kChunkPause, this, [this, attempt] {
                 if (attempt == m_attempt)
                     writeNext();
             });
         });
}

void BluezLink::interfacesAdded(const QDBusMessage &message) {
    const QVariantList arguments = message.arguments();
    if (arguments.size() < 2)
        return;
    merge(arguments[0].value<QDBusObjectPath>().path(), qdbus_cast<BluezInterfaces>(arguments[1]));
}

void BluezLink::interfacesRemoved(const QDBusMessage &message) {
    const QVariantList arguments = message.arguments();
    if (arguments.size() < 2)
        return;
    const QString path = arguments[0].value<QDBusObjectPath>().path();
    for (const QString &interface : arguments[1].toStringList())
        m_objects[path].remove(interface);
    if (m_objects[path].isEmpty())
        m_objects.remove(path);
    merge({}, {});
}

void BluezLink::propertiesChanged(const QDBusMessage &message) {
    const QVariantList arguments = message.arguments();
    if (arguments.size() < 2)
        return;
    const QString path = message.path();
    const QString interface = arguments[0].toString();
    const QVariantMap changed = qdbus_cast<QVariantMap>(arguments[1]);
    if (interface == kCharacteristic) {
        if (path == m_notifier && changed.contains("Value") && m_stage >= Stage::Subscribing)
            emit received(changed.value("Value").toByteArray());
        else if (changed.contains("MTU"))
            m_objects[path][interface]["MTU"] = changed.value("MTU");
        return;
    }
    if (interface != kAdapter && interface != kDevice)
        return;
    if (arguments.size() > 2)
        for (const QString &gone : arguments[2].toStringList())
            m_objects[path][interface].remove(gone);
    merge(path, {{interface, changed}});
    if (path != m_device || interface != kDevice)
        return;
    if (changed.contains("Connected") && !changed.value("Connected").toBool()
        && (m_stage == Stage::Open || m_stage == Stage::Subscribing || m_stage == Stage::Resolving)) {
        const bool wasOpen = m_stage == Stage::Open;
        if (wasOpen) {
            reset();
            updateScan();
            emit lost();
        } else {
            tryAgain();
        }
    } else if (changed.value("ServicesResolved").toBool()) {
        subscribe();
    }
}
