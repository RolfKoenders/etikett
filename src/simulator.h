#pragma once

#include "link.h"

#include <QList>
#include <QTimer>

// Stands in for the printer in the tests and with `etikett --simulate`. It takes
// a stream of bytes in pieces of any size, as the real one does, answers like
// it, and prints only what comes in the right order.
class SimulatedPrinter {
public:
    struct Print {
        QByteArray lines;
        int density;
        int paper;
    };
    struct Answer {
        QByteArray bytes;
        int printedRows = 0; // what it burned before it could answer
    };

    QList<Answer> take(const QByteArray &bytes);

    QList<Print> prints;
    QByteArray unknown; // the first bytes it didn't understand
    quint8 status = 0;
    int battery = 86;
    int autoOff = 20;
    int stock = -1; // labels left on the roll, or endless
    bool silent = false;

private:
    QByteArray m_buffer;
    QByteArray m_lines;
    int m_density = 1;
    int m_paper = 0;
    bool m_awake = false;
    bool m_begun = false;
    bool m_fed = false;
};

class SimulatedLink : public Link {
    Q_OBJECT

public:
    // With pace 0 it answers at once, for tests; 1 is about as fast as the
    // real one.
    explicit SimulatedLink(double pace = 1, QObject *parent = nullptr);

    Radio radio() const override { return radioState; }
    void turnRadioOn() override;
    void startScan() override;
    void stopScan() override { m_scan.stop(); }
    void open(const QString &address) override;
    void close() override;
    void write(const QByteArray &bytes) override;
    void drop();

    SimulatedPrinter printer;
    Radio radioState = Radio::On;
    bool present = true;
    int opens = 0;

private:
    int ms(int real) const { return int(real * m_pace); }

    double m_pace;
    QTimer m_scan;
    bool m_open = false;
};
