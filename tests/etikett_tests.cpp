#include <QDBusConnection>
#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusVirtualObject>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QClipboard>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMimeData>
#include <QPainter>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "app.h"
#include "bluezlink.h"
#include "codes.h"
#include "labelview.h"
#include "protocol.h"
#include "simulator.h"
#include "symbols.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

Label labelWith(const QVector<ElementMap> &elements, int length = 30) {
    Label label;
    label.length = length;
    int id = 0;
    for (ElementMap e : elements) {
        e["id"] = ++id;
        label.elements << Element::checked(e);
    }
    return label;
}

ElementMap filledBox(int x, int y, int w, int h) {
    return {{"type", "shape"}, {"form", "rectangle"}, {"filled", true}, {"x", x}, {"y", y}, {"w", w}, {"h", h}};
}

// Whether the head burns this dot of the label, as the printer reads the lines.
bool burns(const QByteArray &lines, int line, int bit) {
    return uchar(lines[line * 12 + bit / 8]) & (0x80 >> (bit % 8));
}

QVariantList onePage(int rows = 224) {
    return {QByteArray(rows * 12, char(0x0f))};
}

class FakePicker : public FilePicker {
public:
    void open(const QString &kind, const QString &purpose) override { asked << "open " + kind + " " + purpose; }
    void save(const QString &kind, const QString &purpose, const QString &name) override { asked << "save " + kind + " " + purpose + " " + name; }
    QStringList asked;
};

const QString kPrinterAddress = "AA:BB:CC:00:58:36";

// A BlueZ on a private bus, with one adapter and the pretend printer in the
// air. It keeps the order the real one does: nothing about the services until
// they are resolved, and no answers before StartNotify.
class FakeBluez : public QDBusVirtualObject {
public:
    explicit FakeBluez(const QString &address) : bus(QDBusConnection::connectToBus(address, "fake-bluez")) {
        qDBusRegisterMetaType<BluezInterfaces>();
        qDBusRegisterMetaType<BluezObjects>();
        ok = bus.registerVirtualObject("/", this, QDBusConnection::SubPath) && bus.registerService("org.bluez");
    }
    ~FakeBluez() override {
        // A call that is still queued refers to the connection, so it goes first.
        bus.unregisterObject("/", QDBusConnection::UnregisterTree);
        QCoreApplication::removePostedEvents(this);
        QDBusConnection::disconnectFromBus("fake-bluez");
    }

    QString introspect(const QString &) const override { return {}; }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &) override {
        const QString method = message.member();
        calls << method;
        if (method == "GetManagedObjects") {
            BluezObjects objects;
            objects[QDBusObjectPath(kAdapter)] = {{"org.bluez.Adapter1", {{"Powered", powered}}}};
            if (remembered)
                objects[QDBusObjectPath(kDevice)] = deviceInterfaces(false);
            return bus.send(message.createReply(QVariant::fromValue(objects)));
        }
        if (method == "Set") {
            powered = true;
            bus.send(message.createReply());
            changed(kAdapter, "org.bluez.Adapter1", {{"Powered", true}});
            return true;
        }
        if (method == "StartDiscovery") {
            bus.send(message.createReply());
            if (present)
                added(kDevice, deviceInterfaces(true));
            return true;
        }
        if (method == "Connect") {
            // The printer also speaks classic Bluetooth, which BlueZ picks
            // unless it is told not to, and which leads nowhere.
            const bool lowEnergy = message.interface() == "org.bluez.Bearer.LE1";
            if (hasBearers && !lowEnergy)
                return bus.send(message.createErrorReply("org.bluez.Error.Failed", "br-connection-not-supported"));
            if (refusals-- > 0)
                return bus.send(message.createErrorReply("org.bluez.Error.Failed", "le-connection-abort-by-local"));
            bus.send(message.createReply());
            if (hangingUp) {
                // The end of the connection before this one takes it along.
                hangingUp = false;
                changed(kDevice, "org.bluez.Device1", {{"Connected", false}, {"ServicesResolved", false}});
                return true;
            }
            changed(kDevice, "org.bluez.Device1", {{"Connected", true}});
            for (auto it = characteristics.begin(); it != characteristics.end(); ++it)
                added(kDevice + "/service0010/" + it.key(), {{"org.bluez.GattCharacteristic1", it.value()}});
            changed(kDevice, "org.bluez.Device1", {{"ServicesResolved", true}});
            return true;
        }
        if (method == "StartNotify") {
            if (deafFor-- > 0)
                return bus.send(message.createErrorReply("org.bluez.Error.NotConnected", "Not Connected"));
            notifying = message.path();
            return bus.send(message.createReply());
        }
        if (method == "WriteValue") {
            const QByteArray bytes = message.arguments().first().toByteArray();
            writtenTo = message.path();
            writeType = qdbus_cast<QVariantMap>(message.arguments().at(1)).value("type").toString();
            largest = qMax(largest, int(bytes.size()));
            bus.send(message.createReply());
            for (const auto &answer : printer.take(bytes))
                if (!notifying.isEmpty())
                    changed(notifying, "org.bluez.GattCharacteristic1", {{"Value", answer.bytes}});
            return true;
        }
        return bus.send(message.createReply());
    }

    BluezInterfaces deviceInterfaces(bool inTheAir) const {
        BluezInterfaces interfaces{{"org.bluez.Device1", device(inTheAir)}};
        if (hasBearers)
            interfaces["org.bluez.Bearer.LE1"] = {{"Connected", false}};
        return interfaces;
    }
    QVariantMap device(bool inTheAir) const {
        QVariantMap map{{"Address", kPrinterAddress}, {"Name", name}, {"Alias", name}, {"Connected", hangingUp}, {"ServicesResolved", false}};
        if (inTheAir)
            map["RSSI"] = QVariant::fromValue(short(-60));
        return map;
    }
    void added(const QString &path, const BluezInterfaces &interfaces) {
        QDBusMessage signal = QDBusMessage::createSignal("/", "org.freedesktop.DBus.ObjectManager", "InterfacesAdded");
        signal << QVariant::fromValue(QDBusObjectPath(path)) << QVariant::fromValue(interfaces);
        bus.send(signal);
    }
    void changed(const QString &path, const QString &interface, const QVariantMap &properties) {
        QDBusMessage signal = QDBusMessage::createSignal(path, "org.freedesktop.DBus.Properties", "PropertiesChanged");
        signal << interface << properties << QStringList();
        bus.send(signal);
    }

    static QVariantMap characteristic(const QString &uuid, const QStringList &flags) {
        return {{"UUID", uuid}, {"Flags", flags}, {"MTU", QVariant::fromValue(ushort(247))}};
    }

    const QString kAdapter = "/org/bluez/hci0";
    const QString kDevice = "/org/bluez/hci0/dev_AA_BB_CC_00_58_36";
    QMap<QString, QVariantMap> characteristics{
        {"char0011", characteristic("00002af0-0000-1000-8000-00805f9b34fb", {"notify"})},
        {"char0013", characteristic("00002af1-0000-1000-8000-00805f9b34fb", {"write", "write-without-response"})},
    };

    QDBusConnection bus;
    bool ok = false;
    bool powered = true, present = true, remembered = false;
    bool hangingUp = false;
    bool hasBearers = true; // older versions have none
    int refusals = 0, deafFor = 0, largest = 0;
    QString name = "FICHERO_5836_BLE", notifying, writtenTo, writeType;
    QStringList calls;
    SimulatedPrinter printer;
};

// A D-Bus daemon of the test's own, so the desktop's is never touched.
class PrivateBus {
public:
    PrivateBus() {
        m_daemon.start("dbus-daemon", {"--session", "--nofork", "--print-address"});
        if (m_daemon.waitForStarted() && m_daemon.waitForReadyRead())
            address = QString::fromUtf8(m_daemon.readLine()).trimmed();
    }
    ~PrivateBus() {
        m_daemon.kill();
        m_daemon.waitForFinished();
    }
    QString address;

private:
    QProcess m_daemon;
};

// The real window, with the pretend printer and a language and theme of the
// test's own.
class Window {
public:
    explicit Window(const char *qml = "qrc:/Main.qml", const QString &quickText = {}, const char *language = "en")
        : m_language(write(dir.filePath("language"), language)), translator(dir.filePath("language")),
          theme(dir.path()), app(&link, &picker, dir.filePath("labels"), 0) {
        QCoreApplication::installTranslator(&translator);
        QObject::connect(&engine, &QQmlEngine::warnings, &engine, [this](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        app.expose(&engine);
        engine.rootContext()->setContextProperty("quickText", quickText);
        engine.load(QUrl(qml));
        if (engine.rootObjects().isEmpty())
            return;
        auto *loaded = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        if (!loaded || !QTest::qWaitForWindowExposed(loaded))
            return;
        loaded->requestActivate();
        if (QTest::qWaitForWindowActive(loaded))
            window = loaded;
    }
    ~Window() { QCoreApplication::removeTranslator(&translator); }

    void press(Qt::Key key, Qt::KeyboardModifiers modifiers = {}) { QTest::keyClick(window, key, modifiers); }
    void type(const QString &text) {
        for (const QChar c : text)
            QTest::keyClick(window, c.toLatin1());
    }
    QObject *sheet(const QString &name) const { return window->findChild<QObject *>(name); }
    // With ETIKETT_SHOTS set to a directory, pictures of what the tests pass by.
    void shot(const QString &name) const {
        const QString folder = qEnvironmentVariable("ETIKETT_SHOTS");
        if (!folder.isEmpty())
            window->grabWindow().save(folder + '/' + name + ".png");
    }

    QTemporaryDir dir;
    QStringList warnings;
    SimulatedLink link{0};
    FakePicker picker;

private:
    bool m_language;

public:
    Translator translator;
    Theme theme;
    App app;
    QQmlApplicationEngine engine;
    QQuickWindow *window = nullptr;
};

} // namespace

class EtikettTests : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_home;

private slots:
    void initTestCase() {
        // Never the user's own settings, labels or trash.
        QVERIFY(m_home.isValid());
        QVERIFY(QDir(m_home.path()).mkpath("data"));
        qputenv("XDG_DATA_HOME", m_home.filePath("data").toUtf8());
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_home.filePath("config"));
        QCoreApplication::setOrganizationName("etikett");
        QCoreApplication::setApplicationName("etikett");
        QQuickStyle::setStyle("Material");
        QLocale::setDefault(QLocale(QLocale::English, QLocale::Netherlands));
    }
    void init() { QSettings().clear(); }

    // ---- Labels ----

    void labelSurvivesItsFile() {
        QTemporaryDir dir;
        Label label = labelWith({{{"type", "text"}, {"text", "Désk {Name}\n2"}, {"x", 20}, {"turns", 1}},
                                 {{"type", "code"}, {"text", "https://example.com"}, {"format", "Aztec"}}}, 40);
        label.id = "one";
        label.name = "Desks";
        label.named = true;
        label.tint = "yellow";
        label.columns = {"Name"};
        label.rows = {{"Anna"}, {"Bob"}};
        label.counterStart = 7;
        QVERIFY(label.saveTo(dir.filePath("a.etikett")));
        QString error;
        const Label read = Label::fromFile(dir.filePath("a.etikett"), &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(read.toJson(), label.toJson());
        QCOMPARE(read.records(), 2);
        QCOMPARE(read.name, QString("Desks"));
    }

    void labelRefusesOtherFiles() {
        QTemporaryDir dir;
        QString error;
        Label::fromFile(dir.filePath("none.etikett"), &error);
        QVERIFY(!error.isEmpty());
        QVERIFY(write(dir.filePath("x.etikett"), "{\"hello\": 1}"));
        Label::fromFile(dir.filePath("x.etikett"), &error);
        QCOMPARE(error, QString("This isn't an Etikett label"));
    }

    void labelTrustsNothingInAFile() {
        const QByteArray nasty = R"({"etikett":1,"length":1e99,"width":-4,"paper":"x","tint":7,"count":100000000,
            "elements":[{"type":"text","x":1e300,"w":-5,"size":"big","turns":77},{"type":"rocket"},7,{"type":"image","data":"%%%"},
                        {"type":"symbol","symbol":"nope"},{"type":"code","format":"nope","text":"1"}],"columns":["A"],"rows":[[],["1","2","3"],7]})";
        QString error;
        const Label label = Label::fromJson(QJsonDocument::fromJson(nasty).object(), &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(label.length, 300);
        QCOMPARE(label.width, 8);
        QCOMPARE(label.paper, 0);
        QCOMPARE(label.tint, QString("white"));
        QVERIFY(label.count <= 999);
        QCOMPARE(label.elements.size(), 4);
        const Reach reach = Reach::of(label);
        for (int record = 0; record < label.records(); ++record)
            Render::lines(Render::draw(label, record, &reach).dots, label);
    }

    void variablesAreFilledIn_data() {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("expected");
        QTest::newRow("date") << "{date:yyyy-MM-dd}" << "2026-12-29";
        QTest::newRow("plain date") << "{date}" << "29 Dec 2026";
        QTest::newRow("a week on") << "{date+7d:yyyy-MM-dd}" << "2027-01-05";
        QTest::newRow("weeks") << "{date+2w:d MMM}" << "12 Jan";
        QTest::newRow("months") << "{date + 2m : yyyy-MM-dd}" << "2027-02-28";
        QTest::newRow("back") << "{date-1y:yyyy}" << "2025";
        QTest::newRow("time") << "{time}" << "14:05";
        QTest::newRow("hours") << "{time+2h}" << "16:05";
        QTest::newRow("number") << "{n}" << "11";
        QTest::newRow("padded") << "ETK-{n:0000}" << "ETK-0011";
        QTest::newRow("column") << "{name} {NAME}!" << "Bob Bob!";
        QTest::newRow("unknown") << "{what} {} {" << "{what} {} {";
    }
    void variablesAreFilledIn() {
        QFETCH(QString, text);
        QFETCH(QString, expected);
        Label label;
        label.columns = {"Name"};
        label.rows = {{"Anna"}, {"Bob"}};
        label.counterStart = 10;
        QCOMPARE(label.expand(text, 1, QDateTime(QDate(2026, 12, 29), QTime(14, 5))), expected);
    }

    void tablesAreRead() {
        QStringList columns;
        QVector<QStringList> rows;
        QVERIFY(Label::parseTable("Name,Note\r\n\"Vries, Anna\",\"say \"\"hi\"\"\"\r\nBob\r\n\r\n", &columns, &rows));
        QCOMPARE(columns, QStringList({"Name", "Note"}));
        QCOMPARE(rows, QVector<QStringList>({{"Vries, Anna", "say \"hi\""}, {"Bob", ""}}));
        QVERIFY(Label::parseTable("A;B\n1,5;2", &columns, &rows));
        QCOMPARE(rows, QVector<QStringList>({{"1,5", "2"}}));
        QVERIFY(Label::parseTable("A\tB\n1\t2", &columns, &rows));
        QCOMPARE(columns.size(), 2);
        QVERIFY(!Label::parseTable("only one row", &columns, &rows));
        QVERIFY(!Label::parseTable("", &columns, &rows));
    }

    void listsNeedNoNames() {
        QStringList columns;
        QVector<QStringList> rows;
        QVERIFY(Label::parseList("Salt\r\n\r\nPepper, black\n\"Vries\"\n", &columns, &rows));
        QCOMPARE(columns, QStringList{"1"});
        QCOMPARE(rows, QVector<QStringList>({{"Salt"}, {"Pepper, black"}, {"Vries"}}));
        QVERIFY(Label::parseList("Salt", &columns, &rows));
        QVERIFY(!Label::parseList("\n \n", &columns, &rows));

        const Label label = labelWith({{{"type", "text"}, {"text", "{Name} {1}"}}});
        QVERIFY(!label.startsWithNames(""));
        QVERIFY(!label.startsWithNames("Salt\nPepper"));
        QVERIFY(!label.startsWithNames("1\n2\n3"));
        QVERIFY(label.startsWithNames("name\nAnna"));
        QVERIFY(label.startsWithNames("Who, Desk\nAnna, 12"));
    }

    // ---- What comes out of the head ----

    void linesPutTheLabelTheRightWayUp() {
        // A box in the top left corner of what the printer reaches: the first
        // lines, and the last bits, as the head's first dot is the lowest.
        const Label label = labelWith({filledBox(14, 4, 8, 16)});
        const Reach reach = Reach::of(label);
        QCOMPARE(reach.printable, QRect(14, 4, 240 - 14 - 16, 96));
        const QByteArray lines = Render::lines(Render::draw(label, 0, &reach).dots, label);
        QCOMPARE(lines.size(), 210 * 12);
        for (int line = 0; line < 12; ++line)
            for (int bit = 0; bit < 96; ++bit)
                QCOMPARE(burns(lines, line, bit), line < 8 && bit >= 80);
    }

    void aNudgeMovesThePrint() {
        const Label label = labelWith({filledBox(100, 50, 1, 1)});
        const auto place = [&](const QPoint &nudge) {
            const Reach reach = Reach::of(label, nudge);
            const QByteArray lines = Render::lines(Render::draw(label, 0, &reach).dots, label, nudge);
            for (int line = 0; line < lines.size() / 12; ++line)
                for (int bit = 0; bit < 96; ++bit)
                    if (burns(lines, line, bit))
                        return QPoint(line, 95 - bit);
            return QPoint(-1, -1);
        };
        // The smallest thing there is is 4 dots; its first corner tells enough.
        const QPoint at = place({});
        QCOMPARE(place({5, 0}).x() - at.x(), 5);
        const QPoint down = place({0, 3});
        QCOMPARE(down.x(), at.x());
        QCOMPARE(down.y() - at.y(), 3);
    }

    void thePrintNeverRunsIntoTheGap() {
        for (int length : {10, 30, 50, 300}) {
            const Label label = labelWith({filledBox(-50, -50, 4000, 4000)}, length);
            for (const QPoint nudge : {QPoint(0, 0), QPoint(24, 24), QPoint(-24, -24)}) {
                const Reach reach = Reach::of(label, nudge);
                const QByteArray lines = Render::lines(Render::draw(label, 0, &reach).dots, label, nudge);
                QCOMPARE(lines.size() % 12, 0);
                QVERIFY(lines.size() / 12 <= length * 8 - 30 + 24);
                QVERIFY(lines.size() / 12 < 65536);
            }
        }
    }

    void whatFallsOffIsSaid() {
        const Label label = labelWith({filledBox(0, 20, 60, 20), filledBox(60, 20, 60, 20)});
        const Reach reach = Reach::of(label);
        const auto problems = Render::draw(label, 0, &reach).problems;
        QCOMPARE(problems.keys(), QList<int>{1});
    }

    void textFillsItsBoxAndStaysInside_data() {
        QTest::addColumn<QString>("text");
        QTest::newRow("word") << "Router";
        QTest::newRow("lines") << "Winter\nclothes";
        QTest::newRow("long") << "A longer note about what is in this box and why";
        QTest::newRow("deep") << "gjpqy";
    }
    void textFillsItsBoxAndStaysInside() {
        QFETCH(QString, text);
        if (QFontDatabase::families().isEmpty())
            QFAIL("No fonts are installed");
        const Label label = labelWith({{{"type", "text"}, {"text", text}, {"x", 40}, {"y", 30}, {"w", 150}, {"h", 50}}});
        const Render::Drawing drawing = Render::draw(label);
        QVERIFY(drawing.problems.isEmpty());
        QRect ink;
        for (int y = 0; y < drawing.dots.height(); ++y)
            for (int x = 0; x < drawing.dots.width(); ++x)
                if (drawing.dots.constScanLine(y)[x] == 0)
                    ink |= QRect(x, y, 1, 1);
        QVERIFY2(QRect(40, 30, 150, 50).contains(ink), qPrintable(QString("%1,%2 %3x%4").arg(ink.x()).arg(ink.y()).arg(ink.width()).arg(ink.height())));
        QVERIFY(ink.width() > 100 || ink.height() > 30);
    }

    void typedLinesStayWhole_data() {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QSize>("size");
        QTest::addColumn<int>("rows");
        QTest::newRow("larger in three") << "USB-C kabel\n100 W, 2 meter" << QSize(208, 88) << 2;
        QTest::newRow("tall box") << "USB-C kabel\n100 W, 2 meter" << QSize(208, 300) << 2;
        QTest::newRow("too small to read") << "one two three four\nfive six seven" << QSize(80, 300) << 0;
        QTest::newRow("no line break") << "USB-C kabel 100 W, 2 meter" << QSize(208, 88) << 0;
    }
    void typedLinesStayWhole() {
        QFETCH(QString, text);
        QFETCH(QSize, size);
        QFETCH(int, rows);
        const ElementMap e = labelWith({{{"type", "text"}, {"text", text}, {"w", size.width()}, {"h", size.height()}}}).elements.first();
        QString problem;
        const QImage dots = Render::element({}, e, 0, &problem);
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
        // Rows of letters, with white between them.
        int found = 0;
        bool inside = false;
        for (int y = 0; y < dots.height(); ++y) {
            const uchar *row = dots.constScanLine(y);
            const bool ink = std::find(row, row + dots.width(), uchar(0)) != row + dots.width();
            found += ink && !inside;
            inside = ink;
        }
        if (rows)
            QCOMPARE(found, rows);
        else // broken up, for larger letters
            QVERIFY2(found > text.count('\n') + 1, qPrintable(QString::number(found)));
    }

    void theSameLabelGivesTheSameDots() {
        // Whatever the window has drawn in the meantime, in any size.
        const Label label = labelWith({{{"type", "text"}, {"text", "Tea q"}, {"x", 16}, {"y", 12}, {"w", 208}, {"h", 88}}});
        const QImage before = Render::draw(label).dots;
        for (int size : {9, 13, 31, 77, 200}) {
            QFont font(QFontDatabase::systemFont(QFontDatabase::GeneralFont).family());
            font.setBold(true);
            font.setPixelSize(size);
            QImage image(400, 300, QImage::Format_ARGB32_Premultiplied);
            QPainter painter(&image);
            painter.setFont(font);
            painter.drawText(10, 200, QString("Aeq%1").arg(size));
            painter.end();
            QCOMPARE(Render::draw(label).dots, before);
        }
    }

    void turnsAndInverts() {
        const auto count = [](const QImage &image) {
            int black = 0;
            for (int y = 0; y < image.height(); ++y)
                for (int x = 0; x < image.width(); ++x)
                    black += image.constScanLine(y)[x] == 0;
            return black;
        };
        ElementMap e{{"type", "symbol"}, {"symbol", "plug"}, {"x", 20}, {"y", 20}, {"w", 64}, {"h", 64}};
        const int upright = count(Render::draw(labelWith({e})).dots);
        QVERIFY(upright > 100);
        e["turns"] = 1;
        QVERIFY(qAbs(count(Render::draw(labelWith({e})).dots) - upright) < upright / 20);
        e["turns"] = 0;
        e["invert"] = true;
        QCOMPARE(count(Render::draw(labelWith({e})).dots), 64 * 64 - upright);
    }

    void picturesAreDithered() {
        QImage gray(200, 100, QImage::Format_RGB32);
        for (int x = 0; x < 200; ++x)
            for (int y = 0; y < 100; ++y)
                gray.setPixel(x, y, qRgb(x * 255 / 199, x * 255 / 199, x * 255 / 199));
        const QString data = Render::packImage(gray);
        QCOMPARE(Render::unpackImage(data).size(), QSize(200, 100));
        for (const char *mode : {"photo", "atkinson", "pattern"}) {
            const Label label = labelWith({{{"type", "image"}, {"data", data}, {"mode", mode}, {"x", 0}, {"y", 0}, {"w", 200}, {"h", 100}}});
            const QImage dots = Render::draw(label).dots;
            int left = 0, right = 0;
            for (int y = 0; y < 100; ++y)
                for (int x = 0; x < 100; ++x) {
                    left += dots.constScanLine(y)[x] == 0;
                    right += dots.constScanLine(y)[x + 100] == 0;
                }
            // Dark on the left and light on the right, with dots in both.
            QVERIFY2(left > right * 2 && right > 100, qPrintable(QString("%1: %2 %3").arg(mode).arg(left).arg(right)));
        }
        QVERIFY(!Render::draw(labelWith({{{"type", "image"}, {"data", "junk"}}})).problems.isEmpty());
    }

    void codesReadBack_data() {
        QTest::addColumn<QString>("format");
        QTest::addColumn<QString>("text");
        QTest::addColumn<int>("width");
        QTest::newRow("QR") << "QRCode" << "https://example.com/ünïcode" << 90;
        QTest::newRow("Data Matrix") << "DataMatrix" << "ETK-0042" << 90;
        QTest::newRow("Aztec") << "Aztec" << "ticket 12" << 90;
        QTest::newRow("PDF417") << "PDF417" << "etikett" << 300;
        QTest::newRow("Code 128") << "Code128" << "SKU-1042" << 300;
        QTest::newRow("Code 39") << "Code39" << "TEST 1" << 300;
        QTest::newRow("EAN-13") << "EAN13" << "871125212345" << 300;
        QTest::newRow("EAN-8") << "EAN8" << "1234567" << 300;
        QTest::newRow("UPC-A") << "UPCA" << "01234567890" << 300;
        QTest::newRow("ITF") << "ITF" << "123456" << 300;
    }
    void codesReadBack() {
        QFETCH(QString, format);
        QFETCH(QString, text);
        QFETCH(int, width);
        const Label label = labelWith({{{"type", "code"}, {"format", format}, {"text", text}, {"x", 16}, {"y", 8}, {"w", width}, {"h", 90}}}, 40);
        const Render::Drawing drawing = Render::draw(label);
        QVERIFY2(drawing.problems.isEmpty(), qPrintable(drawing.problems.value(1)));
        const QStringList found = Code::read(drawing.dots);
        QVERIFY2(!found.isEmpty() && found.first().contains(text), qPrintable(found.join('|')));
        QVERIFY(Render::scan(label, 0, drawing.dots).isEmpty());
    }

    void unreadableCodesAreSaid() {
        const ElementMap code{{"type", "code"}, {"text", "https://example.com/desk"}, {"x", 16}, {"y", 12}, {"w", 88}, {"h", 88}};
        const Label covered = labelWith({code, filledBox(30, 30, 60, 60)});
        QCOMPARE(Render::scan(covered, 0, Render::draw(covered).dots).keys(), QList<int>{1});
        ElementMap small = code;
        small["w"] = small["h"] = 16;
        QVERIFY(!Render::draw(labelWith({small})).problems.isEmpty());
        QVERIFY(!Code::make("EAN13", "12", "M").problem.isEmpty());
        QVERIFY(!Code::make("QRCode", "", "M").problem.isEmpty());
        QVERIFY(!Code::make("QRCode", QString(9000, 'x'), "M").problem.isEmpty());
    }

    void everyIconExists() {
        // Names in the sources that no longer match an icon show as nothing.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        static const QRegularExpression named("\\b(?:glyph|symbol\"|Glyph \\{[^}\\n]*\\bname)[:,][^\\n;}]*");
        static const QRegularExpression word("\"([a-z][a-z0-9]*(?:-[a-z0-9]+)*)\"");
        // Words in the same expressions that are no icons.
        const QStringList others{"off", "missing", "add", "rounded", "text", "symbol", "line", "picture"};
        QStringList missing;
        int seen = 0;
        for (const QFileInfo &info : QDir(sources).entryInfoList({"*.qml", "library.cpp"}, QDir::Files)) {
            QFile file(info.filePath());
            QVERIFY(file.open(QIODevice::ReadOnly));
            const QString code = QString::fromUtf8(file.readAll());
            for (auto it = named.globalMatch(code); it.hasNext();)
                for (auto w = word.globalMatch(it.next().captured()); w.hasNext();) {
                    const QString name = w.next().captured(1);
                    ++seen;
                    if (!Symbols::has(name) && !others.contains(name))
                        missing << info.fileName() + ": " + name;
                }
        }
        QVERIFY(seen > 50);
        QVERIFY2(missing.isEmpty(), qPrintable(missing.join('\n')));
        // The ones put first in the symbol list are all there too.
        QVERIFY(Symbols::search("").size() > 2000);
        QCOMPARE(Symbols::search("trash").first(), QString("trash"));
        QVERIFY(Symbols::search("winter").contains("snowflake"));
        QVERIFY(!Symbols::image("plug", QSize(48, 48), Qt::black).isNull());
    }

    void everySuggestedSymbolExists() {
        const auto groups = Symbols::groups();
        QVERIFY(groups.size() > 8);
        for (const auto &[name, symbols] : groups) {
            QCOMPARE(QSet<QString>(symbols.begin(), symbols.end()).size(), symbols.size());
            for (const QString &symbol : symbols)
                QVERIFY2(Symbols::has(symbol), qPrintable(name + ": " + symbol));
        }
        // This nut is a hazelnut: food, not something for a bolt.
        for (const auto &[name, symbols] : groups)
            QCOMPARE(symbols.contains("nut"), name == "Food and drink");
    }

    void symbolsAreFoundInDutchToo() {
        for (const auto &[word, symbol] : {std::pair{"koffie", "coffee"}, {"kabel", "cable"}, {"kerstmis", "tree-pine"}, {"Kat", "cat"}, {"ei", "egg"}})
            QVERIFY2(Symbols::search(word, "nl").mid(0, 5).contains(symbol), word);
        QCOMPARE(Symbols::search("stekker", "nl").first(), QString("plug"));
        QCOMPARE(Symbols::search("harde schijf", "nl").first(), QString("hard-drive"));
        QVERIFY(Symbols::search("koffie").isEmpty());
        QVERIFY(Symbols::search("koffie", "de").isEmpty());
        // A region takes the words of its language.
        QCOMPARE(Symbols::search("koffie", "nl-BE"), Symbols::search("koffie", "nl"));
        // English finds what it did, and an exact name stays on top.
        for (const char *word : {"plug", "cat", "winter", "christmas", "map", "coffee cup"}) {
            const QStringList english = Symbols::search(word), dutch = Symbols::search(word, "nl");
            QVERIFY(!english.isEmpty());
            if (Symbols::has(word))
                QCOMPARE(dutch.first(), QString(word));
            for (const QString &name : english)
                QVERIFY2(dutch.contains(name), qPrintable(word + (": " + name)));
        }
    }

    void everyLanguageNamesTheSuggestedSymbols() {
        QSet<QString> suggested;
        for (const auto &[name, symbols] : Symbols::groups())
            suggested += QSet<QString>(symbols.begin(), symbols.end());
        const QDir folder(QFileInfo(QFINDTESTDATA("../src/i18n/symbols/nl.json")).absolutePath());
        QStringList problems;
        for (const QFileInfo &file : folder.entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject words = readCatalog(file.filePath());
            for (const QString &symbol : suggested)
                if (words.value(symbol).toString().isEmpty())
                    problems << code + ": no words for " + symbol;
            for (auto it = words.begin(); it != words.end(); ++it) {
                if (!Symbols::has(it.key()))
                    problems << code + ": there is no symbol " + it.key();
                for (const QString &word : it.value().toString().split(' '))
                    if (word != word.toLower() || !Symbols::search(word, code).contains(it.key()))
                        problems << code + ": " + word + " does not find " + it.key();
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void everyTemplatePrintsWell() {
        int number = 0;
        QSet<QString> names;
        for (const auto &[group, name, label] : Library::starters()) {
            // The terminal finds them by name.
            QVERIFY2(!names.contains(name.toLower()), qPrintable(name));
            names << name.toLower();
            const QString folder = qEnvironmentVariable("ETIKETT_SHOTS");
            if (!folder.isEmpty() && QDir(folder).mkpath("templates"))
                EtikettImages::picture(label, 2).save(folder + "/templates/" + QString::number(++number).rightJustified(2, '0') + ".png");
            const Reach reach = Reach::of(label);
            for (int record = 0; record < label.records(); ++record) {
                const Render::Drawing drawing = Render::draw(label, record, &reach);
                QVERIFY2(drawing.problems.isEmpty(), qPrintable(name + ": " + QStringList(drawing.problems.values()).join("; ")));
                QVERIFY2(Render::scan(label, record, drawing.dots).isEmpty(), qPrintable(name));
            }
        }
    }

    // Those people share in sets/, and what the library makes of a set.
    void everySharedSetPrintsWell_data() {
        QTest::addColumn<QString>("font");
        QTest::newRow("the font of the desktop") << QString();
        // Labels without a font of their own get that of the desktop, which can be a wide one.
        QTest::newRow("DejaVu Sans") << "DejaVu Sans";
        QTest::newRow("JetBrains Mono") << "JetBrains Mono";
    }

    void everySharedSetPrintsWell() {
        QFETCH(QString, font);
        if (!font.isEmpty() && !QFontDatabase::hasFamily(font))
            QSKIP("This font isn't installed");
        const QStringList files = QDir(ETIKETT_SETS).entryList({"*.etikett"}, QDir::Files);
        QVERIFY(files.size() >= 3);
        for (const QString &file : files) {
            QString error;
            const LabelSet set = LabelSet::fromFile(QDir(ETIKETT_SETS).filePath(file), &error);
            QVERIFY2(error.isEmpty(), qPrintable(file + ": " + error));
            for (Label label : set.labels) {
                const QString where = file + ", " + label.name + ": ";
                for (ElementMap &e : label.elements) {
                    if (e["type"] == "text" && e["font"].toString().isEmpty())
                        e["font"] = font;
                }
                QVERIFY2(label.named, qPrintable(where + "has no name"));
                QVERIFY2(!label.hasPassword() || label.uses("Password"), qPrintable(where + "has a Wi-Fi password"));
                const Reach reach = Reach::of(label);
                for (int record = 0; record < label.records(); ++record) {
                    const Render::Drawing drawing = Render::draw(label, record, &reach);
                    QVERIFY2(drawing.problems.isEmpty(), qPrintable(where + QStringList(drawing.problems.values()).join("; ")));
                    QVERIFY2(Render::scan(label, record, drawing.dots).isEmpty(), qPrintable(where + "a code doesn't scan"));
                }
            }
        }
    }

    void setsGoOutAndComeIn() {
        QTemporaryDir mine, theirs, between;
        const QUrl file = QUrl::fromLocalFile(between.filePath("Jars.etikett"));
        {
            Editor editor;
            Library library(&editor, mine.path());
            for (const char *text : {"Salt", "Sugar"}) {
                editor.newLabel();
                editor.add("text", {{"text", text}});
                library.save();
            }
            editor.newLabel();
            editor.add("code", {{"text", "WIFI:T:WPA;S:Home;P:secret;;"}});
            library.save();
            int passwords = 0;
            for (const QVariant &label : library.labels())
                passwords += label.toMap()["password"].toBool();
            QCOMPARE(passwords, 1);
            QVERIFY(library.share({library.find("Salt"), library.find("Sugar")}, " Jars ", file));
            QVERIFY(!library.share({"gone"}, "Jars", QUrl::fromLocalFile(between.filePath("no.etikett"))));
            QVERIFY(!QFile::exists(between.filePath("no.etikett")));
        }
        Editor editor;
        Library library(&editor, theirs.path());
        const auto builtIn = library.templates().size();
        QVERIFY(!library.importFile(file));
        QCOMPARE(library.error(), QString());
        QVERIFY(!library.arrived().isEmpty());
        QCOMPARE(library.labels().size(), 0); // among the templates, not one's own
        QCOMPARE(library.templates().size(), builtIn + 2);
        QCOMPARE(library.templates().first().toMap()["group"].toString(), QString("Jars"));
        // The same one again changes nothing, another by that name stands beside it.
        library.importFile(file);
        QCOMPARE(library.sets().size(), 1);
        QString error;
        LabelSet other = LabelSet::fromFile(file.toLocalFile(), &error);
        other.labels.removeLast();
        const QString second = library.addSet(other);
        QCOMPARE(library.sets().size(), 2);
        QCOMPARE(library.sets()[1].set.name, QString("Jars 2"));
        library.useFromSet(second, 0);
        QCOMPARE(editor.name(), QString("Salt"));
        editor.setName("Sea salt");
        library.save();
        QCOMPARE(library.sets()[1].set.labels.first().name, QString("Salt"));
        library.removeSet(second);
        QCOMPARE(library.sets().size(), 1);
        QCOMPARE(library.removedName(), QString("Jars 2"));
        library.restore();
        QCOMPARE(library.sets().size(), 2);
        // What isn't right leaves everything as it is.
        for (const char *bad : {R"({"etikett":1,"labels":[]})", R"({"labels":[{"etikett":1,"elements":[]}]})", R"({"etikett":1,"labels":[5]})"}) {
            QVERIFY(write(between.filePath("bad.etikett"), bad));
            QVERIFY(!library.importFile(QUrl::fromLocalFile(between.filePath("bad.etikett"))));
            QVERIFY(!library.error().isEmpty());
        }
        QCOMPARE(library.sets().size(), 2);
    }

    void onlyRealPasswordsAreSecret() {
        const auto secret = [](const QString &text) { return labelWith({{{"type", "code"}, {"text", text}}}).hasPassword(); };
        QVERIFY(secret("WIFI:T:WPA;S:Home;P:secret;;"));
        QVERIFY(secret("wifi:P:secret;S:Home;;"));
        QVERIFY(!secret("WIFI:T:nopass;S:Cafe;;"));
        QVERIFY(!secret("https://example.com/?P:x"));
    }

    // ---- The printer ----

    void printsWhatItIsGiven() {
        SimulatedLink link(0);
        Printer printer(&link, nullptr, 0);
        QSignalSpy finished(&printer, &Printer::finished), printed(&printer, &Printer::labelPrinted);
        printer.setDensity(1);
        const QVariantList pages{QByteArray(120, char(1)), QByteArray(240, char(2))};
        printer.print(pages, 2, Label::BlackMark);
        QVERIFY(finished.wait());
        QCOMPARE(printed.size(), 4);
        QCOMPARE(link.printer.prints.size(), 4);
        // Whole sets, one after the other.
        QCOMPARE(link.printer.prints[0].lines, pages[0].toByteArray());
        QCOMPARE(link.printer.prints[1].lines, pages[1].toByteArray());
        QCOMPARE(link.printer.prints[2].lines, pages[0].toByteArray());
        QCOMPARE(link.printer.prints[0].density, 1);
        QCOMPARE(link.printer.prints[0].paper, int(Label::BlackMark));
        QVERIFY2(link.printer.unknown.isEmpty(), link.printer.unknown.toHex().constData());
        QTRY_COMPARE(printer.state(), QString("ready"));
        QCOMPARE(printer.battery(), 86);
        QCOMPARE(printer.firmware(), QString("2.4.6"));
        QCOMPARE(printer.autoOff(), 20);
        QCOMPARE(link.opens, 1);
        // A second print uses the same connection.
        printer.print(onePage(), 1, 0);
        QVERIFY(finished.wait());
        QCOMPARE(link.opens, 1);
    }

    void endlessPaperIsRefused() {
        SimulatedLink link(0);
        Printer printer(&link, nullptr, 0);
        QSignalSpy failed(&printer, &Printer::failed), finished(&printer, &Printer::finished);
        printer.print(onePage(), 1, Label::Continuous);
        QCOMPARE(failed.size(), 1);
        QCOMPARE(printer.problemName(), QByteArray("endless"));
        QVERIFY(printer.problem().contains("endless paper"));
        QCOMPARE(printer.remaining(), 0);
        QCOMPARE(link.opens, 0);
        // On other paper it goes on as always.
        printer.print(onePage(), 1, Label::Gap);
        QVERIFY(finished.wait());
        QCOMPARE(link.printer.prints.size(), 1);
        QVERIFY(printer.problem().isEmpty());
    }

    void aNewRollGoesOnWithTheLabelThatFailed() {
        SimulatedLink link(0);
        link.printer.stock = 2;
        Printer printer(&link, nullptr, 0);
        QSignalSpy failed(&printer, &Printer::failed), finished(&printer, &Printer::finished);
        printer.print(onePage(), 5, 0);
        QVERIFY(failed.wait());
        QCOMPARE(printer.problemName(), QByteArray("no-paper"));
        QCOMPARE(printer.done(), 2);
        QCOMPARE(printer.remaining(), 3);
        QCOMPARE(printer.state(), QString("ready"));
        // Still empty: the same again.
        printer.resume();
        QVERIFY(failed.wait());
        QCOMPARE(printer.remaining(), 3);
        link.printer.stock = 10;
        link.printer.status = 0;
        printer.resume();
        QVERIFY(finished.wait());
        QCOMPARE(link.printer.prints.size(), 5);
        QVERIFY(printer.problem().isEmpty());
    }

    void anOpenCoverStopsBeforeAnythingIsPrinted() {
        SimulatedLink link(0);
        link.printer.status = Protocol::CoverOpen;
        Printer printer(&link, nullptr, 0);
        QSignalSpy failed(&printer, &Printer::failed);
        printer.print(onePage(), 1, 0);
        QVERIFY(failed.wait());
        QCOMPARE(printer.problemName(), QByteArray("cover-open"));
        QVERIFY(link.printer.prints.isEmpty());
        printer.dismissProblem();
        QVERIFY(printer.problem().isEmpty());
        QCOMPARE(printer.remaining(), 0);
    }

    void cancelStopsAfterTheLabelInHand() {
        SimulatedLink link(0);
        Printer printer(&link, nullptr, 0);
        QSignalSpy finished(&printer, &Printer::finished);
        connect(&printer, &Printer::labelStarted, &printer, [&](int index) { if (index == 1) printer.cancel(); });
        printer.print(onePage(), 9, 0);
        QVERIFY(finished.wait());
        QCOMPARE(link.printer.prints.size(), 2);
    }

    void aLostConnectionCanBePickedUp() {
        SimulatedLink link(0);
        Printer printer(&link, nullptr, 0);
        QSignalSpy failed(&printer, &Printer::failed), finished(&printer, &Printer::finished);
        const auto cut = connect(&printer, &Printer::labelStarted, &printer, [&](int index) {
            if (index == 1)
                QMetaObject::invokeMethod(&link, [&] { link.drop(); }, Qt::QueuedConnection);
        });
        printer.print(onePage(), 3, 0);
        QVERIFY(failed.wait());
        disconnect(cut);
        QCOMPARE(printer.problemName(), QByteArray("lost"));
        QCOMPARE(printer.state(), QString("off"));
        link.printer = SimulatedPrinter();
        printer.resume();
        QVERIFY(finished.wait());
        QCOMPARE(link.printer.prints.size(), 2);
    }

    void turningItselfOffIsNoProblem() {
        SimulatedLink link(0);
        Printer printer(&link, nullptr, 0);
        printer.connectPrinter();
        QTRY_COMPARE(printer.state(), QString("ready"));
        link.drop();
        QCOMPARE(printer.state(), QString("off"));
        QVERIFY(printer.problem().isEmpty());
    }

    void noRadioNoPrinterNothingToPrint() {
        SimulatedLink link(0);
        Printer printer(&link, nullptr, 0);
        QSignalSpy failed(&printer, &Printer::failed);
        printer.print({QByteArray(1200, '\0')}, 1, 0);
        QCOMPARE(printer.problemName(), QByteArray("nothing"));
        link.radioState = Link::Radio::Off;
        printer.connectPrinter();
        QCOMPARE(printer.problemName(), QByteArray("radio-off"));
        printer.turnRadioOn();
        QCOMPARE(printer.radio(), QString("on"));
        QVERIFY(printer.problem().isEmpty());
        link.present = false;
        printer.connectTo("00:00:00:00:58:36", "FICHERO_5836_BLE");
        QTRY_COMPARE(printer.problemName(), QByteArray("not-found"));
        QCOMPARE(printer.state(), QString("off"));
    }

    void autoOffIsSet() {
        SimulatedLink link(0);
        Printer printer(&link, nullptr, 0);
        printer.connectPrinter();
        QTRY_COMPARE(printer.state(), QString("ready"));
        printer.setAutoOff(300);
        QTRY_COMPARE(printer.autoOff(), 300);
        QCOMPARE(link.printer.autoOff, 300);
    }

    // ---- Bluetooth, against a BlueZ on a bus of its own ----

    void bluetoothFindsConnectsAndPrints() {
        PrivateBus bus;
        QVERIFY2(!bus.address.isEmpty(), "dbus-daemon didn't start");
        FakeBluez bluez(bus.address);
        QVERIFY(bluez.ok);
        bluez.refusals = 1; // the first try after waking up often fails
        {
            BluezLink link(QDBusConnection::connectToBus(bus.address, "etikett"));
            Printer printer(&link, nullptr, 0);
            QSignalSpy finished(&printer, &Printer::finished);
            // Right away, before BlueZ said what there is.
            printer.print({QByteArray(210 * 12, char(0x5a))}, 2, 0);
            QVERIFY(finished.wait(20000));
            QCOMPARE(printer.name(), QString("FICHERO_5836_BLE"));
            QCOMPARE(printer.address(), kPrinterAddress);
        }
        QCOMPARE(bluez.printer.prints.size(), 2);
        QCOMPARE(bluez.printer.prints[0].lines, QByteArray(210 * 12, char(0x5a)));
        QVERIFY(bluez.printer.unknown.isEmpty());
        QCOMPARE(bluez.calls.count("Connect"), 2);
        QCOMPARE(bluez.writeType, QString("command"));
        QVERIFY(bluez.writtenTo.endsWith("char0013"));
        QVERIFY2(bluez.largest > 100 && bluez.largest <= 200, qPrintable(QString::number(bluez.largest)));
        // It stopped listening before it connected, and let go at the end.
        QVERIFY(bluez.calls.indexOf("StopDiscovery") < bluez.calls.indexOf("Connect"));
        QTRY_VERIFY(bluez.calls.contains("Disconnect"));
        // Next time it knows which one.
        QCOMPARE(QSettings().value("printer/address").toString(), kPrinterAddress);
        QDBusConnection::disconnectFromBus("etikett");
    }

    void bluetoothFindsTheOneItKnows() {
        PrivateBus bus;
        FakeBluez bluez(bus.address);
        QVERIFY(bluez.ok);
        bluez.remembered = true; // in BlueZ's list, but not known to be near
        QSettings().setValue("printer/address", kPrinterAddress);
        QSettings().setValue("printer/name", "FICHERO_5836_BLE");
        {
            BluezLink link(QDBusConnection::connectToBus(bus.address, "etikett"));
            Printer printer(&link, nullptr, 0);
            printer.connectPrinter();
            QTRY_COMPARE_WITH_TIMEOUT(printer.state(), QString("ready"), 10000);
            QVERIFY(bluez.calls.contains("StartDiscovery"));
            // It walks out of range.
            bluez.changed(bluez.kDevice, "org.bluez.Device1", {{"Connected", false}});
            QTRY_COMPARE(printer.state(), QString("off"));
            QVERIFY(printer.problem().isEmpty());
        }
        QDBusConnection::disconnectFromBus("etikett");
    }

    void bluetoothConnectsRightAfterHangingUp() {
        PrivateBus bus;
        FakeBluez bluez(bus.address);
        QVERIFY(bluez.ok);
        bluez.remembered = bluez.hangingUp = true;
        bluez.deafFor = 2;
        QSettings().setValue("printer/address", kPrinterAddress);
        QSettings().setValue("printer/name", "FICHERO_5836_BLE");
        {
            BluezLink link(QDBusConnection::connectToBus(bus.address, "etikett"));
            Printer printer(&link, nullptr, 0);
            printer.connectPrinter();
            QTRY_COMPARE_WITH_TIMEOUT(printer.state(), QString("ready"), 10000);
        }
        QCOMPARE(bluez.calls.count("Connect"), 4);
        QDBusConnection::disconnectFromBus("etikett");
    }

    void bluetoothTurnsTheRadioOn() {
        PrivateBus bus;
        FakeBluez bluez(bus.address);
        QVERIFY(bluez.ok);
        bluez.powered = false;
        {
            BluezLink link(QDBusConnection::connectToBus(bus.address, "etikett"));
            Printer printer(&link, nullptr, 0);
            QTRY_COMPARE(printer.radio(), QString("off"));
            printer.turnRadioOn();
            QTRY_COMPARE(printer.radio(), QString("on"));
        }
        QDBusConnection::disconnectFromBus("etikett");
    }

    void bluetoothSaysWhenItIsAnotherDevice() {
        PrivateBus bus;
        FakeBluez bluez(bus.address);
        QVERIFY(bluez.ok);
        bluez.characteristics = {{"char0011", FakeBluez::characteristic("0000abcd-0000-1000-8000-00805f9b34fb", {"read"})}};
        {
            BluezLink link(QDBusConnection::connectToBus(bus.address, "etikett"));
            Printer printer(&link, nullptr, 0);
            printer.connectPrinter();
            QTRY_COMPARE_WITH_TIMEOUT(printer.problemName(), QByteArray("no-service"), 10000);
        }
        QDBusConnection::disconnectFromBus("etikett");
    }

    void bluetoothUsesTheOtherServiceAndPlainWrites() {
        PrivateBus bus;
        FakeBluez bluez(bus.address);
        QVERIFY(bluez.ok);
        bluez.characteristics = {{"char0021", FakeBluez::characteristic("0000ff01-0000-1000-8000-00805f9b34fb", {"notify"})},
                                 {"char0023", FakeBluez::characteristic("0000ff02-0000-1000-8000-00805f9b34fb", {"write"})}};
        bluez.hasBearers = false; // and an older BlueZ
        bluez.characteristics["char0023"]["MTU"] = QVariant::fromValue(ushort(23));
        {
            BluezLink link(QDBusConnection::connectToBus(bus.address, "etikett"));
            Printer printer(&link, nullptr, 0);
            printer.connectPrinter();
            QTRY_COMPARE_WITH_TIMEOUT(printer.state(), QString("ready"), 10000);
        }
        QVERIFY(bluez.writtenTo.endsWith("char0023"));
        QCOMPARE(bluez.writeType, QString("request"));
        QVERIFY(bluez.largest <= 20);
        QDBusConnection::disconnectFromBus("etikett");
    }

    void bluetoothWithoutBluez() {
        PrivateBus bus;
        {
            BluezLink link(QDBusConnection::connectToBus(bus.address, "etikett"));
            Printer printer(&link, nullptr, 0);
            printer.connectPrinter();
            QTRY_COMPARE(printer.radio(), QString("missing"));
            QTRY_VERIFY(!printer.problem().isEmpty());
        }
        QDBusConnection::disconnectFromBus("etikett");
    }

    // ---- The editor and the library ----

    void editsAreUndone() {
        Editor editor;
        editor.newLabel();
        const int id = editor.add("text", {{"text", "a"}});
        QCOMPARE(editor.elementCount(), 1);
        for (const char *text : {"ab", "abc", "abcd"})
            editor.set("text", text);
        editor.set("invert", true);
        editor.undo();
        QCOMPARE(editor.current()["invert"].toBool(), false);
        QCOMPARE(editor.current()["text"].toString(), QString("abcd"));
        editor.undo(); // the typing, as one
        QCOMPARE(editor.current()["text"].toString(), QString("a"));
        editor.redo();
        QCOMPARE(editor.current()["text"].toString(), QString("abcd"));
        editor.select(id);
        editor.removeSelection();
        QCOMPARE(editor.elementCount(), 0);
        editor.undo();
        QCOMPARE(editor.elementCount(), 1);
        QCOMPARE(editor.name(), QString("abcd"));
    }

    void dragsSnapAndUndoAsOne() {
        Editor editor;
        editor.newLabel();
        editor.add("shape", {{"form", "rectangle"}, {"x", 60}, {"y", 30}, {"w", 40}, {"h", 40}});
        const QRect before = editor.selectionBox();
        const QRect safe = editor.safe();
        editor.beginGesture();
        editor.dragBy(safe.x() - before.x() + 2, 0, true);
        QCOMPARE(editor.selectionBox().x(), safe.x());
        QVERIFY(!editor.guides().isEmpty());
        editor.dragBy(safe.x() - before.x() + 2, 0, false);
        QCOMPARE(editor.selectionBox().x(), safe.x() + 2);
        editor.dragBy(30, 11, false);
        editor.endGesture();
        QCOMPARE(editor.selectionBox(), before.translated(30, 11));
        QVERIFY(editor.guides().isEmpty());
        editor.undo();
        QCOMPARE(editor.selectionBox(), before);
        editor.beginGesture();
        editor.resizeBy("rb", 20, 10, false, false);
        QCOMPARE(editor.selectionBox().size(), QSize(60, 50));
        editor.cancelGesture();
        QCOMPARE(editor.selectionBox(), before);
    }

    void lockedThingsStay() {
        Editor editor;
        editor.newLabel();
        editor.add("shape", {{"form", "rectangle"}, {"x", 60}, {"y", 30}, {"w", 40}, {"h", 40}});
        editor.set("locked", true);
        const QRect before = editor.selectionBox();
        editor.beginGesture();
        editor.dragBy(20, 20, false);
        editor.endGesture();
        editor.nudgeSelection(5, 5);
        QCOMPARE(editor.selectionBox(), before);
    }

    void pastesThingsPicturesAndText() {
        Editor editor;
        editor.newLabel();
        editor.add("symbol", {{"symbol", "plug"}});
        editor.copy();
        editor.paste();
        QCOMPARE(editor.elementCount(), 2);
        QCOMPARE(editor.current()["symbol"].toString(), QString("plug"));
        QGuiApplication::clipboard()->setText("from elsewhere");
        editor.paste();
        QCOMPARE(editor.current()["text"].toString(), QString("from elsewhere"));
        QImage picture(60, 30, QImage::Format_RGB32);
        picture.fill(Qt::darkGray);
        QGuiApplication::clipboard()->setImage(picture);
        editor.paste();
        QCOMPARE(editor.current()["type"].toString(), QString("image"));
        QCOMPARE(editor.elementCount(), 4);
    }

    void newThingsGetRoom() {
        Editor editor;
        editor.newLabel();
        editor.add("text", {{"text", "Hello"}});
        QCOMPARE(editor.selectionBox(), editor.safe());
        const auto box = [&](int i) { return Element::box(editor.label().elements[i]); };
        const auto apart = [&] {
            for (int i = 0; i < editor.elementCount(); ++i) {
                if (!editor.safe().contains(box(i)))
                    return false;
                for (int j = 0; j < i; ++j)
                    if (box(i).intersects(box(j)))
                        return false;
            }
            return true;
        };
        // The text moves aside for a code, which still scans.
        editor.add("code", {{"text", "https://omarchy.org"}});
        QVERIFY(apart());
        QCOMPARE(editor.selectionBox().size(), QSize(88, 88));
        QTest::qWait(300);
        QVERIFY2(editor.problems().isEmpty(), qPrintable(editor.problems().join(';')));
        editor.undo();
        QCOMPARE(box(0), editor.safe()); // in one step
        // And up for a second line.
        editor.add("text", {{"text", "world"}});
        QVERIFY(apart());
        QVERIFY(box(1).top() > box(0).bottom());
        editor.add("symbol", {{"symbol", "star"}});
        QVERIFY(apart());
        // Not when it is locked.
        editor.newLabel();
        editor.add("text", {{"text", "Hello"}, {"locked", true}});
        editor.add("text", {{"text", "over it"}});
        QCOMPARE(box(0), editor.safe());
        // An empty strip below is used, whatever its shape.
        editor.newLabel();
        editor.add("text", {{"text", "top"}});
        editor.set("h", 40);
        editor.add("text", {{"text", "below"}});
        QCOMPARE(box(0).height(), 40);
        QVERIFY(apart());
        QCOMPARE(editor.selectionBox().width(), editor.safe().width());
    }

    void copiesLandNextToEachOther() {
        Editor editor;
        editor.newLabel();
        editor.add("symbol", {{"symbol", "plug"}});
        editor.set("x", editor.safe().right() + 1 - editor.selectionBox().width());
        editor.set("y", editor.safe().bottom() + 1 - editor.selectionBox().height());
        const QRect first = editor.selectionBox();
        editor.copy();
        editor.duplicateSelection();
        QVERIFY(editor.safe().contains(editor.selectionBox()));
        editor.paste();
        editor.paste();
        QSet<QPair<int, int>> places;
        for (const ElementMap &e : editor.label().elements)
            places << qMakePair(e["x"].toInt(), e["y"].toInt());
        QCOMPARE(places.size(), 4);
        // Cut and pasted, it is back where it was.
        editor.newLabel();
        QVERIFY(editor.paste());
        QCOMPARE(editor.selectionBox(), first);
        QGuiApplication::clipboard()->clear();
        QVERIFY(!editor.paste());
        // A copy can be dragged off, as one step.
        editor.beginGesture(true);
        editor.dragBy(-40, 0, false);
        editor.endGesture();
        QCOMPARE(editor.elementCount(), 2);
        QCOMPARE(editor.selectionBox(), first.translated(-40, 0));
        editor.undo();
        QCOMPARE(editor.elementCount(), 1);
        editor.beginGesture(true);
        editor.dragBy(-40, 0, false);
        editor.cancelGesture();
        QCOMPARE(editor.elementCount(), 1);
        QCOMPARE(editor.selectionBox(), first);
    }

    void severalAreChangedTogether() {
        Editor editor;
        editor.newLabel();
        for (int x : {20, 45, 180}) {
            editor.add("text", {{"text", QString::number(x)}});
            for (const auto &[key, value] : {std::pair{"x", x}, {"y", 40}, {"w", 20}, {"h", 20}})
                editor.set(key, value);
        }
        editor.toggle("italic");
        editor.selectAll();
        QCOMPARE(editor.current()["type"].toString(), QString("text"));
        QCOMPARE(editor.current()["bold"].toBool(), true);
        QVERIFY(!editor.current().contains("x") && !editor.current().contains("italic"));
        // Mixed becomes on for all, and then off for all.
        editor.toggle("italic");
        QCOMPARE(editor.current()["italic"].toBool(), true);
        editor.toggle("italic");
        QCOMPARE(editor.current().value("italic", true).toBool(), false);
        editor.toggle("invert");
        editor.toggle("invert");
        QCOMPARE(editor.current().value("invert", true).toBool(), false);
        editor.spaceOut(false);
        QCOMPARE(editor.label().elements[0]["x"].toInt(), 20);
        QCOMPARE(editor.label().elements[1]["x"].toInt(), 100);
        QCOMPARE(editor.label().elements[2]["x"].toInt(), 180);
        editor.add("symbol", {{"symbol", "star"}});
        editor.selectAll();
        QVERIFY(!editor.current().contains("type"));
    }

    void aBatchIsCheckedAsAWhole() {
        Editor editor;
        editor.newLabel();
        // On a label with nothing yet, the table is seen to work.
        QVERIFY(editor.setTable("Code\n12345\nwith small letters\n678"));
        QCOMPARE(editor.elementCount(), 1);
        QCOMPARE(editor.records(), 3);
        QVERIFY(editor.batchProblems().isEmpty());
        editor.newLabel();
        editor.add("code", {{"format", "Code39"}, {"text", "{Code}"}});
        QVERIFY(editor.setTable("Code\n12\nä\n67"));
        QCOMPARE(editor.elementCount(), 1);
        QVERIFY(editor.problems().isEmpty());
        QCOMPARE(editor.batchProblems().size(), 1);
        QVERIFY(editor.batchProblems().first().startsWith("Label 2: "));
    }

    void aListGivesOneLabelForEachLine() {
        QTemporaryDir dir;
        Editor editor;
        editor.newLabel();
        QVERIFY(editor.setTable("Name\nSalt, fine\nPepper", false));
        QVERIFY(editor.isList());
        QCOMPARE(editor.records(), 3);
        QCOMPARE(editor.tableText(), QString("Name\nSalt, fine\nPepper"));
        QCOMPARE(editor.label().elements[0]["text"].toString(), QString("{1}"));
        QCOMPARE(editor.label().suggestedName(), QString("Name"));
        // The first line was a name after all, and the label follows.
        QVERIFY(editor.setTable("Name\nSalt\nPepper", true));
        QVERIFY(!editor.isList());
        QCOMPARE(editor.records(), 2);
        QCOMPARE(editor.label().elements[0]["text"].toString(), QString("{Name}"));
        QCOMPARE(editor.tableText(), QString("Name\nSalt\nPepper"));

        // A text file can be a list. A CSV file has names.
        for (const char *name : {"spices.txt", "spices.csv"})
            QVERIFY(write(dir.filePath(name), "Salt\nPepper\nPaprika\n"));
        editor.newLabel();
        QVERIFY(editor.loadTable(QUrl::fromLocalFile(dir.filePath("spices.txt"))));
        QCOMPARE(editor.records(), 3);
        editor.newLabel();
        QVERIFY(editor.loadTable(QUrl::fromLocalFile(dir.filePath("spices.csv"))));
        QCOMPARE(editor.columns(), QStringList{"Salt"});
        QCOMPARE(editor.records(), 2);
    }

    void aBatchGivesOnePageForEachRow() {
        Editor editor;
        editor.newLabel();
        editor.add("text", {{"text", "{Name}"}});
        QVERIFY(editor.setTable("Name\nAnna\nBob\nCeline"));
        QCOMPARE(editor.records(), 3);
        const QVariantList pages = editor.pages(true);
        QCOMPARE(pages.size(), 3);
        QVERIFY(pages[0] != pages[1]);
        editor.setRecord(1);
        QCOMPARE(editor.pages(false), QVariantList{pages[1]});
        editor.clearTable();
        QCOMPARE(editor.records(), 1);
        QCOMPARE(editor.alignmentPage().size(), 1);
    }

    void theLibrarySavesByItself() {
        QTemporaryDir dir;
        Editor editor;
        Library library(&editor, dir.path());
        editor.newLabel();
        library.save();
        QCOMPARE(library.labels().size(), 0); // nothing on it, nothing to keep
        editor.add("text", {{"text", "Soup"}});
        QTRY_COMPARE(library.labels().size(), 1);
        const QString soup = editor.labelId();
        QCOMPARE(library.find("SOUP"), soup);

        library.useTemplate(1);
        editor.setName("Second");
        library.open(soup); // what was open is saved first
        QCOMPARE(library.labels().size(), 2);
        QCOMPARE(editor.name(), QString("Soup"));

        library.remove(soup);
        QCOMPARE(library.error(), QString());
        QCOMPARE(library.labels().size(), 1);
        QVERIFY(library.canRestore());
        QVERIFY(editor.labelId() != soup);
        library.restore();
        QCOMPARE(library.labels().size(), 2);
        QVERIFY(library.open(soup));
        QCOMPARE(editor.elementCount(), 1);

        Editor later;
        Library again(&later, dir.path());
        again.openLast();
        QCOMPARE(later.name(), QString("Soup"));
    }

    void theLibraryCopiesAndBringsBack() {
        QTemporaryDir dir;
        Editor editor;
        Library library(&editor, dir.path());
        for (const char *text : {"One {n}", "Two", "Three"}) {
            editor.newLabel();
            editor.add("text", {{"text", text}});
            library.save();
        }
        QVERIFY(!library.find("One").isEmpty()); // what changes from label to label is no name
        library.duplicate(library.find("Two"));
        QCOMPARE(library.labels().size(), 4);
        QVERIFY(!library.find("Two copy").isEmpty());
        // Each of them comes back, the last one first.
        library.remove(library.find("One"));
        library.remove(library.find("Three"));
        QCOMPARE(library.labels().size(), 2);
        library.restore();
        QVERIFY(!library.find("Three").isEmpty());
        QVERIFY(library.canRestore());
        library.restore();
        QCOMPARE(library.labels().size(), 4);
        QVERIFY(!library.canRestore());
    }

    void whatWasDeletedComesBackLater() {
        QTemporaryDir dir;
        QString soup;
        {
            Editor editor;
            Library library(&editor, dir.path());
            for (const char *text : {"Soup", "Beans"}) {
                editor.newLabel();
                editor.add("text", {{"text", text}});
                library.save();
            }
            soup = library.find("Soup");
            library.remove(soup);
            QCOMPARE(library.deleted().size(), 1);
        }
        // Another day: nothing to undo, and still there.
        Editor editor;
        Library library(&editor, dir.path());
        QVERIFY(!library.canRestore());
        QCOMPARE(library.deleted().size(), 1); // and none of another folder's
        const QVariantMap gone = library.deleted().first().toMap();
        QCOMPARE(gone["name"].toString(), QString("Soup"));
        EtikettImages images(dir.path());
        QVERIFY(!images.requestImage("deleted/" + gone["id"].toString() + "?1", nullptr, {}).isNull());
        QVERIFY(library.putBack(gone["id"].toString()));
        QCOMPARE(library.find("Soup"), soup);
        QVERIFY(library.deleted().isEmpty());
        QVERIFY(!library.putBack(gone["id"].toString()));
        // One that is put back from the list is no longer there to undo, nor is
        // one that went when the trash was emptied.
        library.remove(soup);
        library.putBack(library.deleted().first().toMap()["id"].toString());
        QVERIFY(!library.canRestore());
        library.remove(soup);
        const QString id = library.deleted().first().toMap()["id"].toString();
        QVERIFY(QFile::remove(Library::trashedPath(id)));
        QVERIFY(QFile::remove(QFileInfo(Library::trashedPath(id)).path() + "/../info/" + id + ".trashinfo"));
        library.refresh();
        QVERIFY(library.deleted().isEmpty() && !library.canRestore());
    }

    void theLibrarySortsPrintsByPaper() {
        QTemporaryDir dir;
        Editor editor;
        Library library(&editor, dir.path());
        const auto keep = [&](const QString &name, int length, int paper, int count, const QString &text = "Tea") {
            Label label = labelWith({{{"type", "text"}, {"text", text}, {"x", 20}, {"y", 20}, {"w", 160}, {"h", 60}}});
            label.id = label.name = name;
            label.named = true;
            label.length = length;
            label.paper = paper;
            label.count = count;
            return label.saveTo(library.pathOf(name));
        };
        QVERIFY(keep("one", 30, Label::Gap, 1) && keep("long", 50, Label::Gap, 1) && keep("batch", 50, Label::Gap, 4, "Tea {n}")
                && keep("marked", 30, Label::BlackMark, 1) && keep("endless", 30, Label::Continuous, 1) && keep("blank", 30, Label::Gap, 1, " "));
        library.refresh();
        QCOMPARE(library.labels().size(), 6);
        const QVariantMap sorted = library.byPaper(library.labels());
        const QVariantList rolls = sorted["rolls"].toList();
        QCOMPARE(rolls.size(), 3);
        // Most labels first, and a batch counts as all of them.
        const QVariantMap first = rolls[0].toMap();
        QCOMPARE(first["length"].toInt(), 50);
        QCOMPARE(first["count"].toInt(), 5);
        QCOMPARE(first["cards"].toList().size(), 2);
        QCOMPARE(library.pages(first["cards"].toList()).size(), 5);
        const QStringList left = sorted["left"].toStringList();
        QCOMPARE(left.size(), 2);
        QVERIFY(left.filter("endless: ").value(0).contains("endless paper") && left.filter("blank: ").size() == 1);
        // The same dots as from the window.
        QVERIFY(library.open("one"));
        editor.setNudge({3, -2});
        QCOMPARE(library.pages({QVariantMap{{"id", "one"}}}), editor.pages(true));
        // What was changed a moment ago is printed too.
        editor.select(editor.label().elements.first()["id"].toInt());
        editor.set("text", "Coffee");
        library.byPaper({QVariantMap{{"id", "one"}}});
        QCOMPARE(library.pages({QVariantMap{{"id", "one"}}}), editor.pages(true));
        // A template, and one that is gone.
        QCOMPARE(library.pages({QVariantMap{{"index", 0}}}).size(), 1);
        QVERIFY(library.byPaper({QVariantMap{{"id", "gone"}}})["rolls"].toList().isEmpty());
        // Trouble comes with the name of its label.
        QVERIFY(keep("small", 30, Label::Gap, 2, QString(300, 'x')));
        const QStringList problems = library.byPaper({QVariantMap{{"id", "small"}, {"name", "small"}}})["rolls"].toList().first().toMap()["problems"].toStringList();
        QCOMPARE(problems.size(), 1);
        QVERIFY(problems.first().startsWith("small: "));
    }

    void theLibraryRenamesWithoutOpening() {
        QTemporaryDir dir;
        Editor editor;
        Library library(&editor, dir.path());
        for (const char *text : {"Soup", "Beans", "Rice"}) {
            editor.newLabel();
            editor.add("text", {{"text", text}});
            library.save();
            QTest::qWait(15); // a time of its own, to be sorted by
        }
        const auto names = [&] {
            QStringList names;
            for (const QVariant &label : library.labels())
                names << label.toMap()["name"].toString();
            return names;
        };
        QCOMPARE(names(), (QStringList{"Rice", "Beans", "Soup"}));
        const QString rice = editor.labelId(), soup = library.find("Soup");
        library.rename(soup, " Tomato  soup ");
        QCOMPARE(names(), (QStringList{"Rice", "Beans", "Tomato soup"}));
        QCOMPARE(Label::fromFile(library.pathOf(soup)).name, QString("Tomato soup"));
        QCOMPARE(editor.labelId(), rice);
        // Without one, it is called after what is on it.
        library.rename(soup, "");
        QCOMPARE(names().last(), QString("Soup"));
        QVERIFY(!Label::fromFile(library.pathOf(soup)).named);
        // The open one, with a change that wasn't saved yet.
        editor.setTint("pink");
        library.rename(rice, "Basmati");
        QCOMPARE(editor.name(), QString("Basmati"));
        const Label saved = Label::fromFile(library.pathOf(rice));
        QVERIFY(saved.name == "Basmati" && saved.tint == "pink");
        QCOMPARE(library.error(), QString());
        library.rename("gone", "Anything");
        QVERIFY(!library.error().isEmpty());
        QCOMPARE(library.labels().size(), 3);
    }

    void favoritesAndOrderAreKept() {
        QTemporaryDir dir;
        LabelSet set{"Jars", {}};
        for (const char *name : {"Box 10", "box 2", "Apple"}) {
            Label label = labelWith({{{"type", "text"}, {"text", name}}});
            label.name = name;
            label.named = true;
            set.labels << label;
        }
        const auto keyOf = [](const QVariantList &cards, const QString &name) {
            for (const QVariant &card : cards)
                if (card.toMap()["name"] == name)
                    return card.toMap()["key"].toString();
            return QString();
        };
        const auto favorites = [](const Library &library) {
            QStringList names;
            for (const QVariant &card : library.labels() + library.templates())
                if (card.toMap()["favorite"].toBool())
                    names << card.toMap()["name"].toString();
            return names;
        };
        {
            Editor editor;
            Library library(&editor, dir.path());
            editor.add("text", {{"text", "Soup"}});
            library.save();
            library.addSet(set);
            QStringList sorted;
            for (const QVariant &card : library.sorted(library.templates().mid(0, 3)))
                sorted << card.toMap()["name"].toString();
            QCOMPARE(sorted, (QStringList{"Apple", "box 2", "Box 10"}));
            QVERIFY(!library.byName() && favorites(library).isEmpty());
            library.setByName(true);
            library.setFavorite(keyOf(library.labels(), "Soup"), true);
            library.setFavorite(keyOf(library.templates(), "box 2"), true);
            library.setFavorite(keyOf(library.templates(), "Coffee"), true);
            library.setFavorite(keyOf(library.templates(), "Fragile"), true);
            library.setFavorite(keyOf(library.templates(), "Fragile"), false);
            QCOMPARE(favorites(library), (QStringList{"Soup", "box 2", "Coffee"}));
            // Deleted and taken back, it is still one.
            library.remove(library.find("Soup"));
            QCOMPARE(favorites(library).size(), 2);
            library.restore();
            QCOMPARE(favorites(library).size(), 3);
        }
        // Another day, in another language.
        QTemporaryDir config;
        QFile language(config.filePath("language"));
        QVERIFY(language.open(QIODevice::WriteOnly) && language.write("nl") == 2);
        language.close();
        Translator translator(language.fileName());
        QCoreApplication::installTranslator(&translator);
        Editor editor;
        Library library(&editor, dir.path());
        const QStringList there = favorites(library);
        QCoreApplication::removeTranslator(&translator);
        QCOMPARE(there.size(), 3);
        QCOMPARE(there.last(), translator.translate("Library", "Coffee"));
        QVERIFY(there.last() != "Coffee");
        QVERIFY(library.byName());
    }

    void openingAFileTwiceMakesOneCopy() {
        QTemporaryDir dir, elsewhere;
        Editor editor;
        Library library(&editor, dir.path());
        Label label = labelWith({{{"type", "text"}, {"text", "Mail"}}});
        const QString file = elsewhere.filePath("mail.etikett");
        QVERIFY(label.saveTo(file));
        QVERIFY(library.importFile(QUrl::fromLocalFile(file)));
        library.save();
        const QString first = editor.labelId();
        QVERIFY(library.importFile(QUrl::fromLocalFile(file)));
        library.save();
        QCOMPARE(library.labels().size(), 1);
        QCOMPARE(editor.labelId(), first);
        // Once the copy is changed, the file is another label.
        editor.setTint("pink");
        QVERIFY(library.importFile(QUrl::fromLocalFile(file)));
        library.save();
        QCOMPARE(library.labels().size(), 2);
        QVERIFY(!library.importFile(QUrl::fromLocalFile(elsewhere.filePath("gone.etikett"))));
    }

    // ---- Shared with every Omarchy app ----

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    // ---- The window ----

    void theWindowWorksFromTheKeyboard() {
        Window w;
        QVERIFY2(w.window, qPrintable(w.warnings.join('\n')));
        Editor &editor = w.app.editor;
        // T makes text, and what is typed goes into it.
        w.press(Qt::Key_T);
        QTRY_VERIFY(w.window->activeFocusItem() && w.window->activeFocusItem()->inherits("QQuickTextEdit"));
        w.type("Tea q");
        QCOMPARE(editor.current()["text"].toString(), QString("Tea q"));
        QVERIFY(w.window->isVisible());
        w.press(Qt::Key_Escape);
        w.press(Qt::Key_X);
        QVERIFY(editor.current()["invert"].toBool());
        const int x = editor.current()["x"].toInt();
        w.press(Qt::Key_Right);
        QCOMPARE(editor.current()["x"].toInt(), x + 1);
        w.press(Qt::Key_Right, Qt::ShiftModifier);
        QCOMPARE(editor.current()["x"].toInt(), x + 9);
        w.press(Qt::Key_Z, Qt::ControlModifier);
        w.press(Qt::Key_C, Qt::ControlModifier);
        w.press(Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(editor.elementCount(), 2);
        w.press(Qt::Key_Delete);
        QCOMPARE(editor.elementCount(), 1);
        // Space, Up, Enter: two of them.
        w.press(Qt::Key_Space);
        QTRY_VERIFY(w.sheet("printSheet")->property("opened").toBool());
        w.shot("print");
        w.press(Qt::Key_Up);
        w.press(Qt::Key_Return);
        QTRY_COMPARE(w.link.printer.prints.size(), 2);
        QCOMPARE(w.link.printer.prints[0].lines, editor.pages(true).first().toByteArray());
        QTRY_COMPARE(w.app.printer.state(), QString("ready"));
        QTRY_VERIFY(!w.sheet("printSheet")->property("visible").toBool());
        w.press(Qt::Key_Question);
        QTRY_VERIFY(w.sheet("helpSheet")->property("opened").toBool());
        w.press(Qt::Key_Escape);
        QTRY_VERIFY(!w.sheet("helpSheet")->property("visible").toBool());
        w.press(Qt::Key_Q);
        QTRY_VERIFY(!w.window->isVisible());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void thingsAreDraggedWithTheMouse() {
        Window w;
        QVERIFY(w.window);
        Editor &editor = w.app.editor;
        editor.add("shape", {{"form", "rectangle"}, {"filled", true}, {"w", 40}, {"h", 40}});
        editor.set("x", 60);
        editor.set("y", 30);
        QQuickItem *label = item(w.window->contentItem(), "label");
        QVERIFY(label);
        QTest::qWait(300); // the paper glides to its place
        const double dot = label->width() / editor.dotsX();
        const auto at = [&](double x, double y) { return label->mapToScene({x * dot, y * dot}).toPoint(); };
        QTest::mousePress(w.window, Qt::LeftButton, {}, at(80, 50));
        QTest::mouseMove(w.window, at(95, 55));
        QTest::mouseMove(w.window, at(118, 63));
        QTest::mouseRelease(w.window, Qt::LeftButton, {}, at(118, 63));
        const QRect moved = editor.selectionBox();
        QVERIFY2(qAbs(moved.x() - 98) <= 4 && qAbs(moved.y() - 43) <= 4, qPrintable(QString("%1 %2").arg(moved.x()).arg(moved.y())));
        QTest::mouseClick(w.window, Qt::LeftButton, {}, at(20, 100));
        QCOMPARE(editor.selectedCount(), 0);
        QTest::mouseClick(w.window, Qt::RightButton, {}, at(110, 60));
        QCOMPARE(editor.selectedCount(), 1);
        QTest::qWait(200);
        w.shot("menu");
        w.press(Qt::Key_Escape);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aSelectionSurvivesTheMouse() {
        Window w;
        QVERIFY(w.window);
        Editor &editor = w.app.editor;
        for (int x : {30, 150}) {
            editor.add("shape", {{"form", "rectangle"}, {"filled", true}, {"w", 40}, {"h", 40}});
            editor.set("x", x);
            editor.set("y", 30);
        }
        QTest::qWait(50);
        QQuickItem *label = item(w.window->contentItem(), "label");
        const auto at = [&](double x, double y) { return label->mapToScene({x * label->width() / editor.dotsX(), y * label->height() / editor.dotsY()}).toPoint(); };
        const auto drag = [&](QPoint from, QPoint to, Qt::KeyboardModifiers keys = {}) {
            QTest::mousePress(w.window, Qt::LeftButton, keys, from);
            // Qt's test mouse doesn't pass keys on with a move.
            for (int i = 1; i <= 4; ++i) {
                QMouseEvent move(QEvent::MouseMove, from + (to - from) * i / 4, w.window->mapToGlobal(from + (to - from) * i / 4), Qt::NoButton, Qt::LeftButton, keys);
                QCoreApplication::sendEvent(w.window, &move);
            }
            QTest::mouseRelease(w.window, Qt::LeftButton, keys, to);
        };
        editor.selectAll();
        QTest::mouseClick(w.window, Qt::RightButton, {}, at(50, 50));
        QCOMPARE(editor.selectedCount(), 2);
        QTest::qWait(150);
        w.press(Qt::Key_Escape);
        QTest::qWait(150);
        // Dragged by one of them, both go. Clicked, only that one is left.
        drag(at(50, 50), at(50, 60));
        QCOMPARE(editor.selectedCount(), 2);
        QTest::mouseClick(w.window, Qt::LeftButton, {}, at(50, 60));
        QCOMPARE(editor.selectedCount(), 1);
        QTest::mouseClick(w.window, Qt::LeftButton, Qt::ShiftModifier, at(170, 60));
        QCOMPARE(editor.selectedCount(), 2);
        QTest::mouseClick(w.window, Qt::LeftButton, Qt::ShiftModifier, at(170, 60));
        QCOMPARE(editor.selectedCount(), 1);
        // Straight along with Shift, and a copy with Alt.
        const int y = editor.selectionBox().y();
        editor.clearSelection();
        drag(at(50, 60), at(80, 66), Qt::ShiftModifier);
        QCOMPARE(editor.selectionBox().y(), y);
        QVERIFY(editor.selectionBox().x() > 50);
        drag(at(80, 60), at(80, 85), Qt::AltModifier);
        QCOMPARE(editor.elementCount(), 3);
        // A locked one can only be reached with the right button.
        editor.toggle("locked");
        editor.clearSelection();
        const QPoint locked = at(80, 88);
        QTest::mouseClick(w.window, Qt::RightButton, {}, locked);
        QCOMPARE(editor.selectedCount(), 1);
        QVERIFY(editor.current()["locked"].toBool());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void whatIsTypedStaysOnItsLabel() {
        Window w;
        QVERIFY(w.window);
        Editor &editor = w.app.editor;
        editor.add("text", {{"text", "Tea"}});
        QTest::qWait(50);
        QQuickItem *name = item(w.window->contentItem(), "name");
        name->forceActiveFocus();
        QMetaObject::invokeMethod(name, "selectAll");
        w.type("Mine");
        w.press(Qt::Key_N, Qt::ControlModifier);
        QCOMPARE(editor.name(), QString());
        QCOMPARE(editor.elementCount(), 0);
        QVERIFY(!w.app.library.find("Mine").isEmpty());
        // The wheel over a number only scrolls.
        QQuickItem *length = item(w.window->contentItem(), "length");
        const QPoint at = length->mapToScene({length->width() / 2, length->height() / 2}).toPoint();
        QTest::wheelEvent(w.window, at, {0, 120});
        QCOMPARE(editor.length(), 30);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aLongLabelIsSeenWhole() {
        Window w;
        QVERIFY(w.window);
        Editor &editor = w.app.editor;
        editor.setLength(300);
        editor.add("text", {{"text", "A very long label"}});
        QTest::qWait(100);
        QQuickItem *label = item(w.window->contentItem(), "label"), *bench = item(w.window->contentItem(), "bench");
        QVERIFY(label->width() <= bench->width());
        w.shot("long");
        const double whole = label->width();
        const QPoint left = label->mapToScene({4, label->height() / 2}).toPoint();
        const QPointF under = label->mapFromScene(left) / whole;
        for (int i = 0; i < 8; ++i)
            QTest::wheelEvent(w.window, left, {0, 120}, {}, Qt::ControlModifier);
        QVERIFY(label->width() > whole * 3);
        // What the mouse is on stays there, as far as the edge allows.
        QVERIFY(qAbs(label->mapFromScene(left).x() / label->width() - under.x()) < 0.05);
        QTest::qWait(100);
        w.shot("long-zoomed");
        w.press(Qt::Key_0, Qt::ControlModifier);
        QCOMPARE(label->width(), whole);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aSetIsSharedAndAddedInTheWindow() {
        Window w;
        QVERIFY(w.window);
        for (const char *text : {"Salt", "Sugar", "Guests"}) {
            w.app.editor.newLabel();
            w.app.editor.add("text", {{"text", text}});
            if (QString(text) == "Guests")
                w.app.editor.add("code", {{"text", "WIFI:T:WPA;S:Home;P:secret;;"}});
            w.app.library.save();
        }
        w.press(Qt::Key_O);
        QQuickItem *page = item(w.window->contentItem(), "libraryPage");
        QTRY_VERIFY(page->isVisible());
        const auto click = [&](QQuickItem *i) { QTest::mouseClick(w.window, Qt::LeftButton, {}, i->mapToScene({i->width() / 2, i->height() / 2}).toPoint()); };
        click(item(page, "share"));
        QObject *sheet = w.sheet("shareSheet");
        QTRY_VERIFY(sheet->property("opened").toBool());
        w.type("Jars");
        QTest::qWait(150);
        w.shot("share");
        QVERIFY(item(w.window->contentItem(), "shareWarning")->isVisible());
        QMetaObject::invokeMethod(sheet, "flip", Q_ARG(QVariant, w.app.library.find("Guests")));
        QVERIFY(!item(w.window->contentItem(), "shareWarning")->isVisible());
        w.press(Qt::Key_Return);
        QCOMPARE(w.picker.asked.last(), QString("save label set Jars.etikett"));
        const QUrl file = QUrl::fromLocalFile(w.dir.filePath("Jars.etikett"));
        emit w.picker.picked("set", file);
        QTRY_VERIFY(!sheet->property("visible").toBool());
        w.press(Qt::Key_Escape);
        QVERIFY(!page->isVisible());
        // And back in: the library opens on it.
        emit w.picker.picked("import", file);
        QVERIFY(page->isVisible());
        QCOMPARE(page->property("count").toInt(), 2);
        QTest::qWait(300);
        w.shot("set-added");
        w.press(Qt::Key_Return);
        QVERIFY(!page->isVisible());
        QCOMPARE(w.app.library.labels().size(), 3); // kept once it is changed
        w.press(Qt::Key_Escape); // out of its first text
        w.press(Qt::Key_O);
        QTest::qWait(300);
        w.shot("set-library");
        click(item(page, "removeSet"));
        QVERIFY(w.app.library.sets().isEmpty());
        QVERIFY(item(w.window->contentItem(), "removedNote")->isVisible());
        w.press(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.app.library.sets().size(), 1);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theLibraryWorksFromTheKeyboard() {
        Window w;
        QVERIFY(w.window);
        for (const char *text : {"First", "Second"}) {
            w.app.editor.newLabel();
            w.app.editor.add("text", {{"text", text}});
            w.app.library.save();
            QTest::qWait(15); // a time of its own, to be sorted by
        }
        w.press(Qt::Key_O);
        QQuickItem *page = item(w.window->contentItem(), "libraryPage");
        const auto current = [&] { return page->property("current").toInt(); };
        QTRY_VERIFY(page->isVisible());
        QTest::qWait(300);
        w.shot("library-own");
        w.press(Qt::Key_D, Qt::ControlModifier);
        QCOMPARE(w.app.library.labels().size(), 3);
        w.press(Qt::Key_Delete);
        QCOMPARE(w.app.library.labels().size(), 2);
        // It says so, and one click takes it back.
        QQuickItem *note = item(w.window->contentItem(), "removedNote");
        QTRY_VERIFY(note->isVisible());
        const QString name = w.app.library.removedName();
        QVERIFY(!name.isEmpty() && item(note, "removedText")->property("text").toString().contains(name));
        QTest::qWait(100);
        w.shot("library-removed");
        QQuickItem *undo = item(note, "undoDelete");
        QTest::mouseClick(w.window, Qt::LeftButton, {}, undo->mapToScene({undo->width() / 2, undo->height() / 2}).toPoint());
        QCOMPARE(w.app.library.labels().size(), 3);
        QVERIFY(!note->isVisible());
        w.press(Qt::Key_Delete);
        QCOMPARE(w.app.library.labels().size(), 2);
        QVERIFY(note->isVisible());
        w.press(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(w.app.library.labels().size(), 3);
        // A deleted one is at the end of the page, and Enter puts it back.
        w.press(Qt::Key_Delete);
        const int all = page->property("count").toInt();
        page->setProperty("filter", "-");
        QCOMPARE(page->property("count").toInt(), 1);
        QTest::qWait(300);
        w.shot("library-deleted");
        page->setProperty("filter", "");
        page->setProperty("current", all - 1);
        QTest::qWait(300);
        w.shot("library-deleted-end");
        w.press(Qt::Key_Return);
        QVERIFY(page->isVisible());
        QCOMPARE(w.app.library.labels().size(), 3);
        QVERIFY(w.app.library.deleted().isEmpty());
        QVERIFY(note->isVisible() && !undo->isVisible());
        QTest::qWait(300);
        w.shot("library-back");
        page->setProperty("current", 0);
        // From one group into the next, with the card in view.
        w.press(Qt::Key_Right);
        QCOMPARE(current(), 1);
        w.press(Qt::Key_Down);
        QCOMPARE(current(), 4);
        for (int i = 0; i < 12; ++i)
            w.press(Qt::Key_Down);
        QVERIFY(item(w.window->contentItem(), "libraryCards")->property("contentY").toDouble() > 500);
        for (int i = 0; i < 30; ++i)
            w.press(Qt::Key_Up);
        QVERIFY(current() < 3);
        w.type("fragile");
        QCOMPARE(page->property("count").toInt(), 1);
        w.press(Qt::Key_Return);
        QVERIFY(!page->isVisible());
        QCOMPARE(w.app.editor.elementCount(), 3);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aTemplateIsFilledInFromOneList() {
        Window w;
        QVERIFY(w.window);
        Editor &editor = w.app.editor;
        // With a label that is not saved yet: it joins the library on the way.
        editor.add("text", {{"text", "Mine"}});
        const auto focus = [&] { return w.window->activeFocusItem(); };
        const auto typing = [&] { return focus() && focus()->inherits("QQuickTextEdit"); };
        // Of the field that is typed in.
        const auto height = [&] {
            const QQuickItem *field = focus();
            while (field && field->objectName() != "field")
                field = field->parentItem();
            return field ? field->height() : 0;
        };
        const auto textOf = [&](int row) { return editor.label().elements[row]["text"].toString(); };
        const auto pick = [&](const QString &name) {
            w.press(Qt::Key_Escape);
            w.press(Qt::Key_Escape);
            w.press(Qt::Key_O);
            QQuickItem *page = item(w.window->contentItem(), "libraryPage");
            QTRY_VERIFY(page->isVisible());
            w.type(name);
            w.press(Qt::Key_Return);
            QTRY_VERIFY(!page->isVisible());
        };
        QQuickItem *panel = item(w.window->contentItem(), "inspector");
        panel->setProperty("contentY", 200);
        // A code, a title and a note, and the first one is ready to be typed over.
        pick("web page of a dev");
        QCOMPARE(editor.elementCount(), 3);
        QCOMPARE(editor.selectedCount(), 0);
        QVERIFY(typing());
        QCOMPARE(panel->property("contentY").toDouble(), 0.0);
        QCOMPARE(focus()->property("selectedText").toString(), QString("http://nas.local"));
        QTest::qWait(300);
        w.shot("fill-in");
        const double oneLine = height();
        QVERIFY(oneLine >= 30);
        const QImage before = editor.dots();
        w.type("h");
        QCOMPARE(textOf(0), QString("h"));
        QVERIFY(editor.dots() != before);
        w.type("i");
        // Tab and back, and Enter, which only makes a line with Shift.
        w.press(Qt::Key_Tab);
        QVERIFY(typing());
        QCOMPARE(focus()->property("selectedText").toString(), QString("nas"));
        w.press(Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(focus()->property("selectedText").toString(), QString("hi"));
        w.press(Qt::Key_Return);
        w.type("a");
        w.press(Qt::Key_Return, Qt::ShiftModifier);
        w.type("b");
        QCOMPARE(textOf(1), QString("a\nb"));
        QCOMPARE(focus()->property("text").toString(), QString("a\nb"));
        QTRY_VERIFY(height() > oneLine + 10);
        w.press(Qt::Key_Return);
        w.type("c");
        QCOMPARE(textOf(2), QString("c"));
        QCOMPARE(textOf(0), QString("hi"));
        QCOMPARE(editor.selectedCount(), 0);
        QTest::qWait(300);
        w.shot("filled-in");
        // The last one goes to Print, and from there it prints.
        QObject *sheet = w.sheet("printSheet");
        QVERIFY(!sheet->property("visible").toBool());
        w.press(Qt::Key_Enter);
        QTRY_VERIFY(sheet->property("opened").toBool());
        QCOMPARE(textOf(2), QString("c"));
        w.press(Qt::Key_Return);
        QTRY_COMPARE(w.link.printer.prints.size(), 1);
        QTRY_VERIFY(!sheet->property("visible").toBool());
        // Each field is a step of its own to undo, and shows what came back.
        editor.undo();
        QCOMPARE(textOf(2), QString("nas.local"));
        QCOMPARE(textOf(1), QString("a\nb"));
        // Symbols and bars are passed over.
        pick("frozen on");
        QCOMPARE(focus()->property("selectedText").toString(), QString("Soup"));
        w.press(Qt::Key_Return);
        QCOMPARE(focus()->property("selectedText").toString(), QString("{date:d MMM yyyy}"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theLibraryIsPutInOrder() {
        Window w;
        QVERIFY(w.window);
        for (const char *text : {"Box 10", "Box 2", "Apples"}) {
            w.app.editor.newLabel();
            w.app.editor.add("text", {{"text", text}});
            w.app.library.save();
            QTest::qWait(15);
        }
        auto *root = w.window->contentItem();
        QQuickItem *page = item(root, "libraryPage");
        const auto middle = [](QQuickItem *i) { return i->mapToScene({i->width() / 2, i->height() / 2}).toPoint(); };
        const auto click = [&](QQuickItem *i) { QTest::mouseClick(w.window, Qt::LeftButton, {}, middle(i)); };
        const auto names = [&](int count) {
            QStringList names;
            for (const QVariant &card : page->property("cards").toList().mid(0, count))
                names << card.toMap()["name"].toString();
            return names;
        };
        const auto current = [&] { return page->property("cards").toList().value(page->property("current").toInt()).toMap()["name"].toString(); };
        const auto sections = [&] { return page->property("sections").toList(); };
        w.press(Qt::Key_O);
        QTRY_VERIFY(page->isVisible());
        QTest::qWait(300);
        QCOMPARE(names(3), (QStringList{"Apples", "Box 2", "Box 10"}));
        w.app.library.rename(w.app.library.find("Apples"), "Cherries");
        QCOMPARE(names(3), (QStringList{"Cherries", "Box 2", "Box 10"}));
        QQuickItem *order = item(page, "libraryOrder");
        QTest::mouseClick(w.window, Qt::LeftButton, {}, order->mapToScene({order->width() - 12, order->height() / 2}).toPoint());
        QVERIFY(w.app.library.byName());
        QCOMPARE(names(3), (QStringList{"Box 2", "Box 10", "Cherries"}));

        // A favorite goes to the front, and stays the current one.
        w.press(Qt::Key_Right);
        w.press(Qt::Key_B, Qt::ControlModifier);
        QCOMPARE(names(3), (QStringList{"Box 10", "Box 2", "Cherries"}));
        QCOMPARE(current(), QString("Box 10"));
        QCOMPARE(sections().first().toMap()["items"].toList().size(), 1);
        // A template too. All that is there, once.
        const int all = page->property("count").toInt();
        w.type("fragile");
        w.press(Qt::Key_B, Qt::ControlModifier);
        for (int i = 0; i < 7; ++i)
            w.press(Qt::Key_Backspace);
        QCOMPARE(page->property("count").toInt(), all);
        QCOMPARE(page->property("cards").toList().size(), all);
        QCOMPARE(names(3), (QStringList{"Box 10", "Fragile", "Box 2"}));
        QTest::qWait(300);
        w.shot("library-favorites");
        click(item(page, "libraryGroup1"));
        QCOMPARE(page->property("filter").toString(), QString("+"));
        QCOMPARE(page->property("count").toInt(), 2);
        // Its own group has it in front.
        page->setProperty("filter", "*");
        QCOMPARE(names(3), (QStringList{"Box 10", "Box 2", "Cherries"}));
        QCOMPARE(sections().size(), 1);

        // Another name, typed on the card.
        page->setProperty("filter", "");
        QTest::qWait(100);
        w.press(Qt::Key_F2);
        QQuickItem *field = item(page, "cardName");
        QVERIFY(field->isVisible() && field->hasActiveFocus());
        QCOMPARE(field->property("text").toString(), QString("Box 10"));
        w.type("zebra");
        // These keys are not for the cards.
        w.press(Qt::Key_Delete);
        w.press(Qt::Key_Down);
        QTest::qWait(200);
        w.shot("library-rename");
        w.press(Qt::Key_Return);
        QVERIFY(!field->isVisible() && page->isVisible());
        QCOMPARE(w.app.library.labels().size(), 3);
        QCOMPARE(current(), QString("zebra"));
        QCOMPARE(names(2), (QStringList{"Fragile", "zebra"}));
        // Escape leaves the name as it was, and the page open.
        w.press(Qt::Key_F2);
        w.type("oops");
        w.press(Qt::Key_Escape);
        QVERIFY(!field->isVisible() && page->isVisible());
        QCOMPARE(current(), QString("zebra"));
        // A name nobody touched keeps following what is on the label.
        page->setProperty("current", 2);
        QCOMPARE(current(), QString("Box 2"));
        w.press(Qt::Key_F2);
        w.press(Qt::Key_Return);
        QVERIFY(!Label::fromFile(w.app.library.pathOf(w.app.library.find("Box 2"))).named);
        // With the mouse: the pencil, and a click elsewhere that opens nothing.
        const QString open = w.app.editor.labelId();
        page->setProperty("filter", "*");
        QTest::qWait(200);
        QQuickItem *pencil = item(page, "renameCard");
        QTest::mouseMove(w.window, middle(pencil->parentItem()));
        QTRY_VERIFY(pencil->isVisible());
        QTest::qWait(200);
        w.shot("library-hover");
        click(pencil);
        QVERIFY(field->isVisible());
        w.type("yak");
        QTest::qWait(600); // not a double click
        QTest::mouseClick(w.window, Qt::LeftButton, {}, {w.window->width() / 2, w.window->height() - 40});
        QVERIFY(!field->isVisible() && page->isVisible());
        QVERIFY(!w.app.library.find("yak").isEmpty());
        QCOMPARE(w.app.editor.labelId(), open);

        // Far down, a click on a star leaves the page where it is.
        page->setProperty("filter", "");
        QTest::qWait(100);
        QQuickItem *cards = item(page, "libraryCards");
        cards->setProperty("contentY", 1500);
        QTest::qWait(300);
        std::function<QQuickItem *(QQuickItem *)> inView = [&](QQuickItem *from) -> QQuickItem * {
            const double y = from->mapToItem(cards, {0, 0}).y();
            if (from->objectName() == "likeCard" && y > 200 && y < cards->height() - 50)
                return from;
            for (QQuickItem *child : from->childItems())
                if (QQuickItem *found = inView(child))
                    return found;
            return nullptr;
        };
        QQuickItem *star = inView(page);
        QVERIFY(star);
        QTest::mouseMove(w.window, middle(star->parentItem()));
        QTRY_VERIFY(star->isVisible());
        QTest::qWait(100);
        click(star);
        QTest::qWait(300);
        w.shot("library-star");
        QCOMPARE(sections().first().toMap()["items"].toList().size(), 3);
        QVERIFY2(qAbs(cards->property("contentY").toDouble() - 1500) < 250, qPrintable(cards->property("contentY").toString()));
        QCOMPARE(current(), QString("Fragile"));
        // Without any favorites left, nothing speaks of them.
        page->setProperty("filter", "+");
        for (int i = 0; i < 3; ++i) {
            page->setProperty("current", 0);
            w.press(Qt::Key_B, Qt::ControlModifier);
        }
        QCOMPARE(page->property("filter").toString(), QString());
        QCOMPARE(sections().first().toMap()["title"].toString(), QString("Your labels"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theFirstLineIsANameOrALabel() {
        Window w;
        QVERIFY(w.window);
        Editor &editor = w.app.editor;
        QObject *sheet = w.sheet("tableSheet");
        QObject *choice = w.sheet("firstLine");
        QVERIFY(sheet && choice);
        const auto open = [&] {
            QMetaObject::invokeMethod(sheet, "open");
            QTRY_VERIFY(sheet->property("opened").toBool());
        };
        const auto paste = [&](const QString &text) {
            QGuiApplication::clipboard()->setText(text);
            w.press(Qt::Key_A, Qt::ControlModifier);
            w.press(Qt::Key_V, Qt::ControlModifier);
            QTest::qWait(250);
        };
        const auto use = [&] {
            QMetaObject::invokeMethod(sheet, "done");
            QTRY_VERIFY(!sheet->property("visible").toBool());
        };
        open();
        paste("Who, Desk\nAnna, 12");
        QCOMPARE(choice->property("value").toBool(), true);
        w.shot("table");
        paste("Salt\nPepper\nPaprika");
        QCOMPARE(choice->property("value").toBool(), false);
        w.shot("list");
        use();
        QCOMPARE(editor.records(), 3);
        QTest::qWait(100);
        w.shot("list-used");
        w.press(Qt::Key_Escape);
        QTest::qWait(100);
        w.shot("list-batch");
        // It is remembered, and can be turned around.
        open();
        QCOMPARE(choice->property("value").toBool(), false);
        QMetaObject::invokeMethod(choice, "picked", Q_ARG(QVariant, true));
        QCOMPARE(choice->property("value").toBool(), true);
        use();
        QCOMPARE(editor.columns(), QStringList{"Salt"});
        QCOMPARE(editor.records(), 2);
        open();
        QCOMPARE(choice->property("value").toBool(), true);
        use();
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theLibraryPrintsWithoutOpening() {
        Window w;
        QVERIFY(w.window);
        for (const char *text : {"Salt", "Sugar", "Rice"}) {
            w.app.editor.newLabel();
            w.app.editor.setLength(QString(text) == "Rice" ? 50 : 30);
            w.app.editor.add("text", {{"text", text}});
            w.app.library.save();
            QTest::qWait(15);
        }
        const QString open = w.app.editor.labelId();
        const auto pagesOf = [&](const char *name) { return w.app.library.pages({QVariantMap{{"id", w.app.library.find(name)}}}).first().toByteArray(); };
        auto &prints = w.link.printer.prints;
        auto *root = w.window->contentItem();
        QQuickItem *page = item(root, "libraryPage");
        QObject *sheet = w.sheet("printSheet");
        auto *content = sheet->property("contentItem").value<QQuickItem *>();
        const auto middle = [](QQuickItem *i) { return i->mapToScene({i->width() / 2, i->height() / 2}).toPoint(); };
        const auto click = [&](QQuickItem *i, Qt::KeyboardModifiers with = {}) { QTest::mouseClick(w.window, Qt::LeftButton, with, middle(i)); };
        const auto picks = [&] { return page->property("picks").toList().size(); };
        const auto opened = [&] { return sheet->property("opened").toBool(); };
        const auto gone = [&] { return !sheet->property("visible").toBool() && w.app.printer.state() == "ready"; };
        w.press(Qt::Key_O);
        QTRY_VERIFY(page->isVisible());
        QTest::qWait(300);

        // The button on a card: the newest, Rice, on longer paper.
        QQuickItem *button = item(page, "printCard");
        QVERIFY(button);
        QTest::mouseMove(w.window, middle(button) + QPoint(-60, 40));
        QTRY_VERIFY(button->isVisible());
        QTest::qWait(200);
        w.shot("print-card");
        click(button);
        QTRY_VERIFY(opened());
        QCOMPARE(item(content, "printSubject")->property("text").toString(), QString("Rice"));
        QCOMPARE(item(content, "printPaper")->property("text").toString(), QString("50 × 14 mm"));
        w.shot("print-one");
        w.press(Qt::Key_Return);
        QTRY_COMPARE(prints.size(), 1);
        QCOMPARE(prints[0].lines, pagesOf("Rice"));
        QTRY_VERIFY(gone());
        QVERIFY(page->isVisible());
        QTRY_VERIFY(item(root, "removedNote")->isVisible());
        QTest::qWait(200);
        w.shot("print-done");

        // All three from the keyboard, two copies. One needs another roll.
        prints.clear();
        for (int i = 0; i < 3; ++i) {
            w.press(Qt::Key_Space, Qt::ControlModifier);
            w.press(Qt::Key_Right);
        }
        QCOMPARE(picks(), 3);
        QVERIFY(item(page, "selectionBar")->isVisible());
        QTest::qWait(300);
        w.shot("print-selected");
        w.press(Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(opened());
        QVERIFY(item(content, "paperWarning")->isVisible());
        QCOMPARE(sheet->property("labels").toInt(), 2);
        w.press(Qt::Key_Right);
        QCOMPARE(sheet->property("labels").toInt(), 1);
        w.press(Qt::Key_Left);
        w.press(Qt::Key_Up);
        QCOMPARE(sheet->property("labels").toInt(), 4);
        w.shot("print-papers");
        w.press(Qt::Key_Return);
        QTRY_COMPARE(prints.size(), 4);
        QCOMPARE(prints[0].lines, pagesOf("Sugar"));
        QCOMPARE(prints[1].lines, pagesOf("Salt"));
        QCOMPARE(prints[2].lines, prints[0].lines);
        QTRY_VERIFY(gone());
        // The other one waits for its roll.
        QCOMPARE(picks(), 1);
        w.press(Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(opened());
        QVERIFY(!item(content, "paperWarning")->isVisible());
        w.press(Qt::Key_Return);
        QTRY_COMPARE(prints.size(), 5);
        QCOMPARE(prints[4].lines, pagesOf("Rice"));
        QTRY_VERIFY(gone());
        QCOMPARE(picks(), 0);
        QCOMPARE(w.app.editor.labelId(), open);

        // With the mouse: Ctrl and a click, after which any click selects.
        page->setProperty("filter", "*");
        QTest::qWait(100);
        QQuickItem *card = item(page, "selectCard")->parentItem();
        QTest::mouseClick(w.window, Qt::LeftButton, Qt::ControlModifier, middle(card));
        QCOMPARE(picks(), 1);
        QTest::qWait(600); // not a double click
        QTest::mouseClick(w.window, Qt::LeftButton, {}, middle(card));
        QCOMPARE(picks(), 0);
        QVERIFY(page->isVisible());
        // Escape lets go of the selection first, then of the page.
        w.press(Qt::Key_Insert);
        QCOMPARE(picks(), 1);
        w.press(Qt::Key_Escape);
        QVERIFY(picks() == 0 && page->isVisible());
        w.press(Qt::Key_Escape);
        QVERIFY(!page->isVisible());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aPrintButtonThatWaitsOpensNothing() {
        Window w;
        QVERIFY(w.window);
        w.app.editor.add("text", {{"text", "Salt"}});
        w.app.library.save();
        w.press(Qt::Key_O);
        auto *root = w.window->contentItem();
        QQuickItem *page = item(root, "libraryPage");
        QTRY_VERIFY(page->isVisible());
        QTest::qWait(300);
        // A print that waits for a printer that isn't there.
        w.link.present = false;
        w.app.printer.disconnectPrinter();
        w.app.printer.print(w.app.editor.pages(true), 1, 0);
        QVERIFY(page->property("busy").toBool());
        QTest::qWait(100);
        QQuickItem *button = item(page, "printCard");
        const auto middle = [&] { return button->mapToScene({button->width() / 2, button->height() / 2}).toPoint(); };
        QTest::mouseMove(w.window, middle());
        QTRY_VERIFY(button->isVisible() && !button->isEnabled());
        QTest::mouseClick(w.window, Qt::LeftButton, {}, middle());
        QVERIFY(page->isVisible());
        QVERIFY(!w.sheet("printSheet")->property("visible").toBool());
        // Nor does it change a selection.
        w.press(Qt::Key_Insert);
        QCOMPARE(page->property("picks").toList().size(), 1);
        QTest::qWait(600); // not a double click
        for (const auto with : {Qt::NoModifier, Qt::ControlModifier}) {
            QTest::mouseClick(w.window, Qt::LeftButton, with, middle());
            QCOMPARE(page->property("picks").toList().size(), 1);
        }
        QVERIFY(page->property("busy").toBool());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void aWholeSetPrintsFromTheLibrary() {
        Window w;
        QVERIFY(w.window);
        LabelSet set{"Jars", {}};
        for (const char *name : {"Salt", "Sugar", "Rice"}) {
            Label label = labelWith({{{"type", "text"}, {"text", name}, {"x", 20}, {"y", 20}, {"w", 160}, {"h", 60}}});
            label.name = name;
            set.labels << label;
        }
        w.app.library.addSet(set);
        w.press(Qt::Key_O);
        auto *root = w.window->contentItem();
        QQuickItem *page = item(root, "libraryPage");
        QObject *sheet = w.sheet("printSheet");
        QTRY_VERIFY(page->isVisible());
        // Also with only one of them in view.
        w.type("sugar");
        QCOMPARE(page->property("count").toInt(), 1);
        QTest::qWait(300);
        w.shot("print-set");
        w.press(Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(sheet->property("opened").toBool());
        QCOMPARE(sheet->property("subject").toString(), QString("Jars"));
        QCOMPARE(sheet->property("labels").toInt(), 3);
        // Trouble is told and solved on this page too.
        w.link.printer.stock = 1;
        w.press(Qt::Key_Return);
        QQuickItem *bar = item(page, "problemBar");
        QTRY_VERIFY(bar->isVisible());
        QTest::qWait(300);
        w.shot("print-set-problem");
        w.link.printer.stock = 9;
        w.link.printer.status = 0;
        QQuickItem *resume = item(bar, "resume");
        QTest::mouseClick(w.window, Qt::LeftButton, {}, resume->mapToScene({resume->width() / 2, resume->height() / 2}).toPoint());
        QTRY_COMPARE(w.link.printer.prints.size(), 3);
        QTRY_COMPARE(w.app.printer.state(), QString("ready"));
        // And the button beside its name.
        QQuickItem *button = item(page, "printSet");
        QTest::mouseClick(w.window, Qt::LeftButton, {}, button->mapToScene({button->width() / 2, button->height() / 2}).toPoint());
        QTRY_VERIFY(sheet->property("opened").toBool());
        QCOMPARE(sheet->property("labels").toInt(), 3);
        w.press(Qt::Key_Escape);
        QTRY_VERIFY(!sheet->property("visible").toBool());
        // Escape went to the window over the page. A new print starts clean.
        QVERIFY(page->isVisible() && !sheet->property("fromLibrary").toBool());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void everySheetOpens() {
        Window w;
        QVERIFY(w.window);
        Editor &editor = w.app.editor;
        const auto look = [&](const QString &name) {
            QObject *sheet = w.sheet(name);
            QVERIFY2(sheet, qPrintable(name));
            QMetaObject::invokeMethod(sheet, "open");
            QTRY_VERIFY(sheet->property("opened").toBool());
            QTest::qWait(250);
            w.shot(name);
            QMetaObject::invokeMethod(sheet, "close");
            QTRY_VERIFY(!sheet->property("visible").toBool());
        };
        editor.add("text", {{"text", "Coffee beans"}});
        w.shot("text");
        for (const char *name : {"fontSheet", "tableSheet", "symbolSheet", "printerSheet", "helpSheet", "wifiSheet", "shareSheet"})
            look(name);
        editor.newLabel();
        editor.add("code", {{"text", "https://example.com/coffee"}});
        QTest::qWait(400);
        w.shot("code");
        editor.set("format", "EAN13");
        QTest::qWait(100);
        w.shot("wrongcode");
        editor.newLabel();
        QImage picture(300, 300, QImage::Format_RGB32);
        QPainter painter(&picture);
        QRadialGradient shade(110, 100, 220);
        shade.setColorAt(0, Qt::white);
        shade.setColorAt(1, Qt::black);
        painter.fillRect(picture.rect(), Qt::white);
        painter.setBrush(shade);
        painter.drawEllipse(10, 10, 280, 280);
        painter.end();
        QGuiApplication::clipboard()->setImage(picture);
        editor.paste();
        QTest::qWait(100);
        w.shot("picture");
        editor.newLabel();
        editor.add("symbol", {{"symbol", "cat"}});
        QTest::qWait(100);
        w.shot("symbol");
        w.press(Qt::Key_G);
        editor.add("shape", {{"form", "rounded"}});
        QTest::qWait(100);
        w.shot("shape");
        editor.selectAll();
        QTest::qWait(100);
        w.shot("several");
        w.press(Qt::Key_O);
        QTest::qWait(300);
        w.shot("library");
        w.press(Qt::Key_Escape);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void everythingFitsTheSmallestWindow() {
        Window w("qrc:/Main.qml", {}, "nl");
        QVERIFY(w.window);
        w.window->resize(w.window->minimumSize());
        w.app.editor.add("text", {{"text", "Koffie {n}"}});
        w.app.editor.add("code", {{"text", "https://example.com"}});
        w.app.editor.setCount(12);
        QTest::qWait(300);
        w.shot("small-main");
        const auto inside = [&](const char *name) {
            QQuickItem *i = item(w.window->contentItem(), name);
            return i->mapToScene({i->width(), 0}).x() <= w.window->width();
        };
        QVERIFY(inside("inspector") && inside("printButton"));
        // Nor with a long message in the bar below.
        w.app.editor.set("text", QString(300, 'x'));
        QTest::qWait(300);
        QVERIFY(!w.app.editor.problems().isEmpty() && inside("inspector") && inside("printButton"));
        w.shot("small-problem");
        w.app.editor.undo();
        // Connected, the printer's panel has the most to show.
        w.app.printer.connectPrinter();
        QTRY_COMPARE(w.app.printer.state(), QString("ready"));
        for (const char *name : {"fontSheet", "tableSheet", "symbolSheet", "printerSheet", "printSheet", "helpSheet", "wifiSheet", "shareSheet"}) {
            QObject *sheet = w.sheet(name);
            QMetaObject::invokeMethod(sheet, "open");
            QTRY_VERIFY(sheet->property("opened").toBool());
            QTest::qWait(200);
            w.shot(QString("small-") + name);
            const auto side = [&](const char *key) { return sheet->property(key).toDouble(); };
            QVERIFY2(side("implicitWidth") <= w.window->width() - 32 && side("implicitHeight") <= w.window->height() - 32,
                     qPrintable(QString("%1 %2×%3").arg(name).arg(side("implicitWidth")).arg(side("implicitHeight"))));
            QMetaObject::invokeMethod(sheet, "close");
            QTRY_VERIFY(!sheet->property("visible").toBool());
        }
        // Labels for more kinds of paper than are shown at once, each with trouble.
        for (int i = 0; i < 5; ++i) {
            Label label = labelWith({{{"type", "text"}, {"text", QString(300, 'x')}, {"x", 20}, {"y", 20}, {"w", 160}, {"h", 60}}});
            label.id = QString("long%1").arg(i);
            label.name = QString("Een lange naam voor een label %1").arg(i);
            label.length = 30 + 10 * (i % 4);
            label.elements << label.elements.first();
            QVERIFY(label.saveTo(w.app.library.pathOf(label.id)));
            label.id += "-blank";
            label.elements.clear();
            label.named = true;
            QVERIFY(label.saveTo(w.app.library.pathOf(label.id)));
        }
        w.press(Qt::Key_O);
        QQuickItem *page = item(w.window->contentItem(), "libraryPage");
        QTRY_VERIFY(page->isVisible());
        QTest::qWait(400);
        w.shot("small-library");
        for (int i = 0; i < 10; ++i) {
            w.press(Qt::Key_Space, Qt::ControlModifier);
            w.press(Qt::Key_Right);
        }
        QVERIFY(item(page, "selectionBar")->isVisible() && inside("printSelected"));
        w.press(Qt::Key_P, Qt::ControlModifier);
        QObject *sheet = w.sheet("printSheet");
        QTRY_VERIFY(sheet->property("opened").toBool());
        QTest::qWait(100);
        w.shot("small-library-print");
        QVERIFY(sheet->property("choosing").toBool() && sheet->property("troubles").toList().size() > 2);
        QVERIFY2(sheet->property("implicitHeight").toDouble() <= w.window->height() - 32, qPrintable(sheet->property("implicitHeight").toString()));
        w.press(Qt::Key_Escape);
        QTest::qWait(300);
        w.shot("small-library-selected");
        QLocale::setDefault(QLocale(QLocale::English, QLocale::Netherlands));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    // Hyprland gives a tiled window the size it wants.
    void halfALaptopScreenIsEnough() {
        Window w("qrc:/Main.qml", {}, "nl");
        QVERIFY(w.window);
        w.window->resize(690, 860);
        QTest::qWait(300);
        w.shot("half-new");
        w.app.editor.add("code", {{"text", "https://example.com"}});
        w.app.editor.add("text", {{"text", "Koffie {n}"}});
        w.app.editor.setCount(12);
        QTest::qWait(300);
        w.shot("half-main");
        QQuickItem *panel = item(w.window->contentItem(), "inspector"), *bench = item(w.window->contentItem(), "bench"),
                   *print = item(w.window->contentItem(), "printButton");
        QVERIFY(panel->mapToScene({0, 0}).y() >= bench->mapToScene({0, bench->height()}).y());
        QVERIFY(panel->mapToScene({panel->width(), panel->height()}).y() <= w.window->height());
        QVERIFY(print->mapToScene({print->width(), 0}).x() <= w.window->width());
        QVERIFY(item(w.window->contentItem(), "label")->width() > 400);
        for (const char *name : {"fontSheet", "tableSheet", "symbolSheet", "printerSheet", "printSheet", "helpSheet", "wifiSheet", "shareSheet"}) {
            QObject *sheet = w.sheet(name);
            QMetaObject::invokeMethod(sheet, "open");
            QTRY_VERIFY(sheet->property("opened").toBool());
            QTest::qWait(200);
            w.shot(QString("half-") + name);
            QVERIFY2(sheet->property("implicitWidth").toDouble() <= w.window->width() - 32, name);
            QMetaObject::invokeMethod(sheet, "close");
            QTRY_VERIFY(!sheet->property("visible").toBool());
        }
        // And back beside it.
        w.window->resize(1240, 780);
        QTRY_VERIFY(panel->mapToScene({0, 0}).x() >= bench->mapToScene({bench->width(), 0}).x());
        QLocale::setDefault(QLocale(QLocale::English, QLocale::Netherlands));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void troubleIsShownAndFixedInTheWindow() {
        Window w;
        QVERIFY(w.window);
        w.app.editor.add("text", {{"text", "Jam {n}"}});
        w.app.editor.setCount(3);
        w.link.printer.stock = 1;
        w.app.printer.print(w.app.editor.pages(true), 1, 0);
        QQuickItem *bar = item(w.window->contentItem(), "problemBar");
        QVERIFY(bar);
        QTRY_VERIFY(bar->isVisible() && !w.app.printer.problem().isEmpty());
        QTest::qWait(300);
        w.shot("problem");
        w.link.printer.stock = 9;
        w.link.printer.status = 0;
        QQuickItem *resume = item(w.window->contentItem(), "resume");
        QVERIFY(resume && resume->isVisible());
        QTest::mouseClick(w.window, Qt::LeftButton, {}, resume->mapToScene({resume->width() / 2, resume->height() / 2}).toPoint());
        QTRY_COMPARE(w.link.printer.prints.size(), 3);
        QTRY_VERIFY(!bar->isVisible());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void printingWithoutThePrinterSaysSo() {
        Window w;
        QVERIFY(w.window);
        auto *root = w.window->contentItem();
        const auto visible = [&](const char *name) { QQuickItem *i = item(root, name); return i && i->isVisible(); };
        const auto status = [&] {
            auto *sheet = w.sheet("printSheet");
            return item(sheet->property("contentItem").value<QQuickItem *>(), "printStatus")->property("text").toString();
        };
        w.link.present = false;
        // Nothing on it: it says so, and Enter does nothing.
        w.press(Qt::Key_Space);
        QTRY_VERIFY(w.sheet("printSheet")->property("opened").toBool());
        QCOMPARE(status(), QString("There is nothing on the label to print"));
        w.press(Qt::Key_Return);
        QVERIFY(w.sheet("printSheet")->property("opened").toBool());
        w.press(Qt::Key_Escape);
        QTRY_VERIFY(!w.sheet("printSheet")->property("visible").toBool());

        w.app.editor.add("text", {{"text", "Tea"}});
        w.press(Qt::Key_Space);
        QTRY_VERIFY(w.sheet("printSheet")->property("opened").toBool());
        QCOMPARE(status(), QString("Looking for the printer"));
        QTest::qWait(200);
        w.shot("print-searching");
        w.press(Qt::Key_Return);
        QTRY_VERIFY(visible("waitingBar"));
        QTRY_VERIFY(!w.sheet("printSheet")->property("visible").toBool());
        w.shot("waiting");
        // Cancelled, nothing is left behind.
        QQuickItem *button = item(root, "printButton");
        QTest::mouseClick(w.window, Qt::LeftButton, {}, button->mapToScene({button->width() / 2, button->height() / 2}).toPoint());
        QVERIFY(!visible("waitingBar"));
        QCOMPARE(w.app.printer.state(), QString("off"));
        // The printer isn't where it was: an error, and a way on.
        w.app.printer.connectTo("00:00:00:00:58:36", "FICHERO_5836_BLE");
        w.app.printer.print(w.app.editor.pages(true), 1, 0);
        QVERIFY(visible("waitingBar"));
        QTRY_VERIFY(visible("problemBar"));
        QVERIFY(!visible("waitingBar"));
        w.link.present = true;
        w.app.printer.resume();
        QTRY_COMPARE(w.link.printer.prints.size(), 1);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void thePanelWorksWithTab() {
        Window w;
        QVERIFY(w.window);
        w.app.editor.add("text", {{"text", "Tea"}});
        w.press(Qt::Key_Return); // into the text, and on from there
        QTRY_VERIFY(w.window->activeFocusItem() && w.window->activeFocusItem()->inherits("QQuickTextEdit"));
        QStringList reached;
        for (int i = 0; i < 40; ++i) {
            w.press(Qt::Key_Tab);
            if (!w.window->activeFocusItem())
                break;
            const QString hint = w.window->activeFocusItem()->property("hint").toString();
            reached << hint;
            if (hint == "Turn")
                break;
        }
        QVERIFY2(reached.contains("Turn"), qPrintable(reached.join(',')));
        // Space presses the button there, and doesn't print.
        w.press(Qt::Key_Space);
        QCOMPARE(w.app.editor.current()["turns"].toInt(), 1);
        const int y = w.app.editor.selectionBox().y();
        QVERIFY(!w.sheet("printSheet")->property("visible").toBool());
        w.press(Qt::Key_Escape);
        w.press(Qt::Key_Down);
        QCOMPARE(w.app.editor.selectionBox().y(), y + 1);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void anEmptyTextIsNothingToPrint() {
        Window w;
        QVERIFY(w.window);
        Editor &editor = w.app.editor;
        QVERIFY(editor.blank());
        editor.add("text", {}, QPointF(-1, -1));
        QVERIFY(editor.blank());
        editor.clearSelection();
        w.shot("blank");
        w.press(Qt::Key_Space);
        QTRY_VERIFY(w.sheet("printSheet")->property("opened").toBool());
        QVERIFY(!w.sheet("printSheet")->property("possible").toBool());
        editor.selectAll();
        editor.set("text", "Hi");
        QVERIFY(!editor.blank());
        QVERIFY(w.sheet("printSheet")->property("possible").toBool());
        QCOMPARE(w.warnings, QStringList());
    }

    void anEndlessLabelOpensAndSaysWhyItWontPrint() {
        Window w;
        QVERIFY(w.window);
        auto *root = w.window->contentItem();
        Label label = labelWith({{{"type", "text"}, {"text", "Tea"}, {"x", 20}, {"y", 20}, {"w", 180}, {"h", 70}}});
        w.app.editor.load(label);
        QQuickItem *note = item(root, "endlessPaper");
        QVERIFY(note && !note->isVisible());
        w.shot("paper");
        label.paper = Label::Continuous;
        w.app.editor.load(label);
        QCOMPARE(w.app.editor.paper(), int(Label::Continuous));
        QTRY_VERIFY(note->isVisible());
        w.shot("endless");
        w.press(Qt::Key_Space);
        QObject *sheet = w.sheet("printSheet");
        QTRY_VERIFY(sheet->property("opened").toBool());
        QVERIFY(!sheet->property("possible").toBool());
        const auto *status = item(sheet->property("contentItem").value<QQuickItem *>(), "printStatus");
        QVERIFY(status->property("text").toString().contains("endless paper"));
        w.shot("print-endless");
        w.press(Qt::Key_Return);
        QVERIFY(sheet->property("opened").toBool());
        // Other paper is all it takes.
        w.app.editor.setPaper(Label::Gap);
        QVERIFY(!note->isVisible());
        w.press(Qt::Key_Return);
        QTRY_COMPARE(w.link.printer.prints.size(), 1);
        // Nor does the test label print on it, and nothing of that stays behind.
        QTRY_COMPARE(w.app.printer.state(), QString("ready"));
        w.app.editor.setPaper(Label::Continuous);
        w.press(Qt::Key_P);
        QObject *printerSheet = w.sheet("printerSheet");
        QTRY_VERIFY(printerSheet->property("opened").toBool());
        auto *content = printerSheet->property("contentItem").value<QQuickItem *>();
        const QQuickItem *test = item(content, "printTestLabel"), *why = item(content, "testLabelStatus");
        QVERIFY(test && why);
        QVERIFY(!test->isEnabled() && why->isVisible());
        QTest::qWait(300);
        w.shot("test-label-endless");
        w.app.editor.setPaper(Label::Gap);
        QVERIFY(test->isEnabled() && !why->isVisible());
        QVERIFY(w.app.printer.problem().isEmpty());
        w.press(Qt::Key_Escape);
        QTRY_VERIFY(!printerSheet->property("visible").toBool());
        // A new label is on the paper of the last one, but not on endless.
        w.app.editor.setPaper(Label::Continuous);
        w.app.editor.newLabel();
        QCOMPARE(w.app.editor.paper(), int(Label::Gap));
        w.app.editor.setPaper(Label::BlackMark);
        w.app.editor.newLabel();
        QCOMPARE(w.app.editor.paper(), int(Label::BlackMark));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void oneLabelOfABatchPrintsInPlace() {
        Window w;
        QVERIFY(w.window);
        w.app.editor.add("text", {{"text", "{n}"}});
        w.app.editor.setCount(5);
        w.app.editor.setRecord(3);
        const QByteArray fourth = w.app.editor.pages(false).first().toByteArray();
        w.press(Qt::Key_Space);
        QObject *sheet = w.sheet("printSheet");
        QTRY_VERIFY(sheet->property("opened").toBool());
        sheet->setProperty("whole", false);
        w.press(Qt::Key_Return);
        QTRY_COMPARE(w.link.printer.prints.size(), 1);
        QCOMPARE(w.link.printer.prints[0].lines, fourth);
        QTRY_COMPARE(w.app.printer.state(), QString("ready"));
        QCOMPARE(w.app.editor.record(), 3);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void whatCantBeUsedIsRefused() {
        Window w;
        QVERIFY(w.window);
        QVERIFY(write(w.dir.filePath("notes.pdf"), "nothing to see"));
        QMimeData mime;
        mime.setUrls({QUrl::fromLocalFile(w.dir.filePath("notes.pdf"))});
        const QPoint at(400, 300);
        QDragEnterEvent enter(QPointF(at), Qt::CopyAction, &mime, Qt::LeftButton, {});
        QCoreApplication::sendEvent(w.window, &enter);
        QDropEvent drop(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
        QCoreApplication::sendEvent(w.window, &drop);
        QCOMPARE(w.app.editor.elementCount(), 0);
        QCOMPARE(w.window->property("note").toString(), QString("Etikett can't use notes.pdf"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void quickPrintsAndLeaves() {
        Window w("qrc:/Quick.qml", "Basil");
        QVERIFY2(w.window, qPrintable(w.warnings.join('\n')));
        QCOMPARE(w.app.editor.elementCount(), 1);
        w.type(" and mint");
        QCOMPARE(w.app.editor.label().elements.first()["text"].toString(), QString("Basil and mint"));
        w.shot("quick");
        w.press(Qt::Key_Return);
        QTRY_COMPARE(w.link.printer.prints.size(), 1);
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void quickWaitsForThePrinter() {
        Window w("qrc:/Quick.qml", "Basil");
        QVERIFY(w.window);
        w.link.present = false;
        w.app.printer.connectPrinter();
        QCOMPARE(w.app.printer.state(), QString("searching"));
        // Enter before it is there counts.
        w.press(Qt::Key_Return);
        QVERIFY(w.app.printer.waiting());
        w.press(Qt::Key_Escape);
        QVERIFY(!w.app.printer.waiting());
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
    }

    void theSymbolSheetSearchesInDutch() {
        Window w("qrc:/Main.qml", {}, "nl");
        QVERIFY(w.window);
        QObject *sheet = w.sheet("symbolSheet");
        QMetaObject::invokeMethod(sheet, "open");
        QTRY_VERIFY(sheet->property("opened").toBool());
        w.shot("symbols-nl");
        w.type("kerstmis");
        QTest::qWait(200);
        w.shot("symbols-nl-kerstmis");
        QVERIFY(w.window->findChild<QObject *>("symbolGrid")->property("model").toStringList().contains("tree-pine"));
        QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        QLocale::setDefault(QLocale(QLocale::English, QLocale::Netherlands));
    }

    void itReadsInDutchAndRightToLeft() {
        for (const char *language : {"nl", "ar"}) {
            Window w("qrc:/Main.qml", {}, language);
            QVERIFY(w.window);
            w.app.editor.add("text", {{"text", "Thee"}});
            QTest::qWait(200);
            w.shot(QString("main-") + language);
            QMetaObject::invokeMethod(w.sheet("printerSheet"), "open");
            QTest::qWait(300);
            w.shot(QString("printer-") + language);
            QVERIFY2(w.warnings.isEmpty(), qPrintable(w.warnings.join('\n')));
        }
        QLocale::setDefault(QLocale(QLocale::English, QLocale::Netherlands));
        QGuiApplication::setLayoutDirection(Qt::LeftToRight);
    }

    // ---- The command line ----

    void theCommandLinePrintsAndDraws() {
        QTemporaryDir dir;
        QByteArray input;
        const auto run = [&](const QStringList &arguments, QByteArray *out = nullptr) {
            QProcess process;
            QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
            environment.insert("XDG_DATA_HOME", dir.filePath("data"));
            environment.insert("XDG_CONFIG_HOME", dir.filePath("config"));
            environment.insert("HOME", dir.path());
            environment.remove("QT_QPA_PLATFORM");
            environment.remove("WAYLAND_DISPLAY");
            environment.remove("DISPLAY");
            process.setProcessEnvironment(environment);
            process.start(QCoreApplication::applicationDirPath() + "/etikett", arguments);
            process.write(input);
            process.closeWriteChannel();
            if (!process.waitForFinished(30000))
                return -1;
            if (out)
                *out = process.readAllStandardOutput();
            return process.exitCode();
        };
        QByteArray out;
        QCOMPARE(run({"--version"}, &out), 0);
        QVERIFY(out.startsWith("etikett "));
        QCOMPARE(run({"print", "--text", "Hi", "--simulate", "--json"}, &out), 0);
        QCOMPARE(QJsonDocument::fromJson(out)["printed"].toInt(), 1);
        QCOMPARE(run({"print", "nothere"}), 1);
        QCOMPARE(run({"prnt", "--text", "Hi"}), 1);
        QCOMPARE(run({"--nothere"}), 1);
        QCOMPARE(run({"help"}, &out), 0);
        QVERIFY(out.contains("etikett print"));
        QVERIFY(labelWith({{{"type", "text"}, {"text", "{Name}"}}}).saveTo(dir.filePath("name.etikett")));
        QVERIFY(write(dir.filePath("names.csv"), "Name\nAnna\nBob\n"));
        QCOMPARE(run({"render", dir.filePath("name.etikett"), "--table", dir.filePath("names.csv"), "-o", dir.filePath("n.png"), "--scale", "2", "--json"}, &out), 0);
        QCOMPARE(QJsonDocument::fromJson(out)["files"].toArray().size(), 2);
        QCOMPARE(QImage(dir.filePath("n-2.png")).size(), QSize(480, 224));
        // A list needs no names, and no label either.
        QVERIFY(write(dir.filePath("spices.txt"), "Salt\nPepper, black\nPaprika\n"));
        const QString spices = dir.filePath("spices.txt");
        QCOMPARE(run({"print", "--list", spices, "--simulate", "--json"}, &out), 0);
        QCOMPARE(QJsonDocument::fromJson(out)["printed"].toInt(), 3);
        QCOMPARE(run({"print", "--text", "Jar: {1}", "--list", spices, "--simulate", "--json"}, &out), 0);
        QCOMPARE(QJsonDocument::fromJson(out)["printed"].toInt(), 3);
        QCOMPARE(run({"print", dir.filePath("name.etikett"), "--list", spices, "--simulate"}), 1);
        QCOMPARE(run({"print", "--list", dir.filePath("nothere.txt"), "--simulate"}), 1);
        QCOMPARE(run({"print", "--list", spices, "--table", dir.filePath("names.csv"), "--simulate"}), 1);
        QCOMPARE(run({"check", "--qr", QString(400, 'x')}), 1);
        QCOMPARE(run({"status", "--simulate", "--json"}, &out), 0);
        QCOMPARE(QJsonDocument::fromJson(out)["battery"].toInt(), 86);
        QCOMPARE(run({"list"}, &out), 0);
        Label endless = labelWith({{{"type", "text"}, {"text", "Tea"}}});
        QVERIFY(endless.saveTo(dir.filePath("gap.etikett")));
        QCOMPARE(run({"check", dir.filePath("gap.etikett")}), 0);
        endless.paper = Label::Continuous;
        QVERIFY(endless.saveTo(dir.filePath("endless.etikett")));
        QCOMPARE(run({"check", dir.filePath("endless.etikett")}, &out), 1);
        QVERIFY(out.contains("endless paper"));
        QCOMPARE(run({"print", dir.filePath("endless.etikett"), "--simulate", "--force"}), 1);
        // From a template to a print without a file.
        QCOMPARE(run({"templates", "--json"}, &out), 0);
        QCOMPARE(QJsonDocument::fromJson(out)["templates"].toArray().size(), Library::starters().size());
        QCOMPARE(run({"templates", "hdmi input"}, &out), 0);
        QVERIFY(out.contains("Apple TV"));
        input = out.replace("Apple TV", "Beamer");
        QCOMPARE(run({"print", "-", "--simulate", "--json"}, &out), 0);
        QCOMPARE(QJsonDocument::fromJson(out)["printed"].toInt(), 1);
        input = "no label";
        QCOMPARE(run({"check", "-"}), 1);
        QCOMPARE(run({"templates", "nothere"}), 1);
        // A set out of a file and a label from the library, and back in.
        QVERIFY(labelWith({{{"type", "code"}, {"text", "WIFI:S:Home;P:secret;;"}}}).saveTo(dir.filePath("wifi.etikett")));
        const QString set = dir.filePath("set.etikett");
        QCOMPARE(run({"sets", "make", dir.filePath("name.etikett"), dir.filePath("wifi.etikett"), "--name", "Mine", "-o", set}), 1);
        QVERIFY(!QFile::exists(set));
        QCOMPARE(run({"sets", "make", dir.filePath("name.etikett"), "--name", "Mine", "-o", set}), 0);
        QCOMPARE(run({"check", set}), 0);
        QCOMPARE(run({"print", set, "--simulate"}), 1);
        QCOMPARE(run({"sets", "add", set}), 0);
        QCOMPARE(run({"sets", "--json"}, &out), 0);
        QCOMPARE(QJsonDocument::fromJson(out)["sets"][0]["name"].toString(), QString("Mine"));
        QCOMPARE(run({"templates"}, &out), 0);
        QVERIFY(out.startsWith("Mine"));
        QCOMPARE(run({"sets", "remove", "mine"}), 0);
        QCOMPARE(run({"sets"}, &out), 0);
        QVERIFY(!out.contains("Mine"));
        QCOMPARE(run({"symbols", "plug", "--json"}, &out), 0);
        QCOMPARE(QJsonDocument::fromJson(out)["symbols"].toArray().first().toString(), QString("plug"));
        // In the language of the desktop, and in English.
        QCOMPARE(run({"symbols", "koffie"}), 1);
        QVERIFY(QDir(dir.path()).mkpath(".config/omarchy"));
        QVERIFY(write(dir.filePath(".config/omarchy/language"), "nl\n"));
        QCOMPARE(run({"symbols", "koffie"}, &out), 0);
        QVERIFY(out.startsWith("coffee\n"));
        QCOMPARE(run({"symbols", "plug"}, &out), 0);
        QVERIFY(out.startsWith("plug\n"));
    }
};

QTEST_MAIN(EtikettTests)
#include "etikett_tests.moc"
