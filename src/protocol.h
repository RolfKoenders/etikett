#pragma once

#include <QByteArray>
#include <QList>

// What the AiYin D11s understands, which Action sells as the Fichero 5836.
// Worked out and tried on the printer by https://github.com/0xMH/fichero-printer
// (docs/PROTOCOL.md, MIT). Its cousins take other begin and end commands, and
// this one swallows those without printing.
namespace Protocol {

inline QByteArray hex(const char *bytes) { return QByteArray::fromHex(bytes); }

inline QByteArray model() { return hex("10ff20f0"); }
inline QByteArray firmware() { return hex("10ff20f1"); }
inline QByteArray serial() { return hex("10ff20f2"); }
inline QByteArray battery() { return hex("10ff50f1"); }
inline QByteArray status() { return hex("10ff40"); }
inline QByteArray autoOff() { return hex("10ff13"); }
inline QByteArray setAutoOff(int minutes) { return hex("10ff12") + char(minutes >> 8) + char(minutes & 0xff); }
inline QByteArray setDensity(int level) { return hex("10ff1000") + char(level); }
inline QByteArray setPaper(int paper) { return hex("10ff84") + char(paper); }
inline QByteArray wake() { return QByteArray(12, '\0'); }
inline QByteArray begin() { return hex("10fffe01"); }
inline QByteArray nextLabel() { return hex("1d0c"); }
inline QByteArray end() { return hex("10fffe45"); }

inline QByteArray raster(const QByteArray &lines) {
    const int rows = int(lines.size() / 12);
    return hex("1d7630000c00") + char(rows & 0xff) + char(rows >> 8) + lines;
}

enum Status : quint8 { Printing = 0x01, CoverOpen = 0x02, NoPaper = 0x04, LowBattery = 0x08, Hot = 0x50, Charging = 0x20 };

// Names of what can go wrong; Printer turns them into sentences.
inline QByteArray statusProblem(quint8 status) {
    return status & CoverOpen ? "cover-open" : status & NoPaper ? "no-paper" : status & Hot ? "too-hot" : "";
}

// While it prints, it reports trouble by itself: FF and other bits than those
// of the status.
inline QByteArray reportedProblem(const QByteArray &heard) {
    const qsizetype at = heard.indexOf(char(0xff));
    if (at < 0 || at + 1 >= heard.size())
        return {};
    const quint8 bits = quint8(heard[at + 1]);
    return bits & 0x02 ? "cover-open" : bits & 0x04 ? "no-paper" : bits & 0x01 ? "too-hot" : bits & 0x08 ? "battery-empty" : "";
}

inline bool isDone(const QByteArray &heard) { return heard.contains(char(0xaa)) || heard.contains("OK"); }

inline bool isPrinterName(const QByteArray &name) {
    const QByteArray upper = name.toUpper();
    return upper.startsWith("FICHERO") || upper.startsWith("D11S");
}

} // namespace Protocol
