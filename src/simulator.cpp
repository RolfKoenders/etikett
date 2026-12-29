#include "simulator.h"

#include "protocol.h"

QList<SimulatedPrinter::Answer> SimulatedPrinter::take(const QByteArray &bytes) {
    QList<Answer> answers;
    m_buffer += bytes;
    const auto answer = [&](const QByteArray &a) { if (!silent) answers << Answer{a}; };
    const auto has = [&](const QByteArray &command, int extra = 0) {
        return m_buffer.startsWith(command) && m_buffer.size() >= command.size() + extra;
    };
    const auto drop = [&](int count) {
        const QByteArray taken = m_buffer.left(count);
        m_buffer.remove(0, count);
        return taken;
    };
    while (!m_buffer.isEmpty()) {
        const qsizetype before = m_buffer.size();
        if (m_buffer[0] == '\0') {
            drop(1);
            m_awake = true;
        } else if (has(Protocol::model())) {
            drop(4);
            answer("D11s");
        } else if (has(Protocol::firmware())) {
            drop(4);
            answer("2.4.6");
        } else if (has(Protocol::serial())) {
            drop(4);
            answer("SIMULATED");
        } else if (has(Protocol::battery())) {
            drop(4);
            answer(QByteArray(1, '\0') + char(battery));
        } else if (has(Protocol::status())) {
            drop(3);
            answer(QByteArray(1, char(status)));
        } else if (has(Protocol::autoOff())) {
            drop(3);
            answer(QByteArray(1, char(autoOff >> 8)) + char(autoOff & 0xff));
        } else if (has(QByteArray::fromHex("10ff12"), 2)) {
            const QByteArray c = drop(5);
            autoOff = quint8(c[3]) << 8 | quint8(c[4]);
            answer("OK");
        } else if (has(QByteArray::fromHex("10ff1000"), 1)) {
            m_density = drop(5)[4];
            answer("OK");
        } else if (has(QByteArray::fromHex("10ff84"), 1)) {
            m_paper = drop(4)[3];
            answer("OK");
        } else if (has(Protocol::begin())) {
            drop(4);
            m_begun = m_awake;
        } else if (has(QByteArray::fromHex("1d7630000c00"), 2)) {
            const int size = (quint8(m_buffer[6]) | quint8(m_buffer[7]) << 8) * 12;
            if (m_buffer.size() < 8 + size)
                break;
            const QByteArray lines = drop(8 + size).mid(8);
            if (m_begun)
                m_lines += lines;
        } else if (has(Protocol::nextLabel())) {
            drop(2);
            m_fed = true;
        } else if (has(Protocol::end())) {
            drop(4);
            const int rows = int(m_lines.size() / 12);
            if (m_begun && m_fed && rows > 0) {
                if (stock == 0) {
                    status |= Protocol::NoPaper;
                    if (!silent)
                        answers << Answer{QByteArray::fromHex("ff04"), 0};
                } else {
                    if (stock > 0)
                        --stock;
                    prints << Print{m_lines, m_density, m_paper};
                    if (!silent)
                        answers << Answer{QByteArray(1, char(0xaa)), rows};
                }
            } else {
                answer(QByteArray(1, char(0xaa)));
            }
            m_lines.clear();
            m_begun = m_fed = m_awake = false;
        }
        if (m_buffer.size() == before) {
            // The start of a command whose rest is still on its way, or nonsense.
            if (m_buffer.size() >= 8 && !m_buffer.startsWith(QByteArray::fromHex("1d7630"))) {
                if (unknown.isEmpty())
                    unknown = m_buffer.left(8);
                m_buffer.clear();
            }
            break;
        }
    }
    return answers;
}

namespace {
const QString kAddress = "00:00:00:00:58:36";
const QString kName = "FICHERO_5836_BLE";
} // namespace

SimulatedLink::SimulatedLink(double pace, QObject *parent) : Link(parent), m_pace(pace) {
    m_scan.setSingleShot(true);
    connect(&m_scan, &QTimer::timeout, this, [this] {
        if (present && radioState == Radio::On)
            emit found(kAddress, kName, -52);
    });
}

void SimulatedLink::turnRadioOn() {
    if (radioState == Radio::Off) {
        radioState = Radio::On;
        emit radioChanged();
    }
}

void SimulatedLink::startScan() {
    m_scan.start(ms(900));
}

void SimulatedLink::open(const QString &address) {
    ++opens;
    QTimer::singleShot(ms(800), this, [this, address] {
        if (radioState != Radio::On) {
            emit failed("radio-off");
        } else if (!present || address != kAddress) {
            emit failed("not-found");
        } else {
            m_open = true;
            emit opened();
        }
    });
}

void SimulatedLink::close() {
    m_open = false;
}

void SimulatedLink::drop() {
    m_open = false;
    emit lost();
}

void SimulatedLink::write(const QByteArray &bytes) {
    if (!m_open)
        return;
    // About 200 bytes every 20 ms over the air.
    const int air = ms(int(bytes.size()) / 10);
    QTimer::singleShot(air, this, [this, bytes] {
        if (!m_open)
            return;
        const auto answers = printer.take(bytes);
        emit written();
        for (const auto &answer : answers) {
            QTimer::singleShot(ms(8 + answer.printedRows * 4), this, [this, a = answer.bytes] {
                if (m_open)
                    emit received(a);
            });
        }
    });
}
