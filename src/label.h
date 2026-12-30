#pragma once

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonObject>
#include <QRect>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

// The print head has 8 dots per millimeter (203 dpi) and is 96 dots wide.
constexpr int kDotsPerMm = 8;
constexpr int kHeadDots = 96;

// One thing on a label: a map with "id", "type" (text, code, image, symbol or
// shape), its box "x", "y", "w", "h" in dots, "turns" (quarter turns
// clockwise), "invert", "locked", and what its type needs. Element::defaults()
// lists the keys of each type.
using ElementMap = QVariantMap;

namespace Element {
ElementMap defaults(const QString &type);
// The same element with every key its type has, each of the right kind and in
// range. Files come from elsewhere, so nothing in them is trusted.
ElementMap checked(const ElementMap &element);
QRect box(const ElementMap &element);
void setBox(ElementMap &element, const QRect &box);
constexpr int kSmallest = 4;
} // namespace Element

// A label as it is designed and saved. Lying down: the tape leaves the printer
// with the left edge first, so the length runs along x.
struct Label {
    Q_DECLARE_TR_FUNCTIONS(Label)

public:
    enum Paper { Gap = 0, BlackMark = 1, Continuous = 2 };

    QString id;
    QString name;
    bool named = false; // the user typed the name, so it no longer follows the content
    int length = 30;    // mm along the tape
    int width = 14;     // mm across the tape
    int paper = Gap;
    QString tint = "white";
    QVector<ElementMap> elements;

    // A batch: with rows, one label for each; without, `count` labels, which
    // only differ in {n}.
    QStringList columns;
    QVector<QStringList> rows;
    int counterStart = 1;
    int count = 1;

    int dotsX() const { return length * kDotsPerMm; }
    int dotsY() const { return width * kDotsPerMm; }
    int records() const { return rows.isEmpty() ? count : int(rows.size()); }
    bool uses(const QString &variable) const;
    // Nothing on it that would show on paper.
    bool blank() const;
    // A code on it gives away the password of a Wi-Fi network.
    bool hasPassword() const;
    QString suggestedName() const;

    QJsonObject toJson() const;
    // Empty `error` when it could be read.
    static Label fromJson(const QJsonObject &json, QString *error = nullptr);
    static Label fromFile(const QString &path, QString *error = nullptr);
    bool saveTo(const QString &path, QString *error = nullptr) const;

    // Fills in {date}, {date+7d:d MMM}, {time}, {n}, {n:000} and {Column} for one
    // label of the batch. What it doesn't know stays as typed.
    QString expand(const QString &text, int record, const QDateTime &now = QDateTime::currentDateTime()) const;

    // Rows of comma, semicolon or tab separated text, the first one naming the
    // columns, as spreadsheets copy and export them.
    static bool parseTable(const QString &text, QStringList *columns, QVector<QStringList> *rows);
    // A list has no names: every line is a label, commas and all, and {1} on the
    // label. That is what a column without a name is called in a table too.
    static bool parseList(const QString &text, QStringList *columns, QVector<QStringList> *rows);
    bool isList() const { return columns == QStringList{"1"}; }
    // Whether the first line of a text looks like names: it has several cells, or
    // one that the label asks for.
    bool startsWithNames(const QString &text) const;
};

// Labels to share, in one file: {"etikett": 1, "name": …, "labels": […]}.
struct LabelSet {
    Q_DECLARE_TR_FUNCTIONS(LabelSet)

public:
    QString name;
    QVector<Label> labels;

    static bool isSet(const QJsonObject &json) { return json.value("labels").isArray(); }
    QJsonObject toJson() const;
    static LabelSet fromJson(const QJsonObject &json, QString *error);
    static LabelSet fromFile(const QString &path, QString *error);
    bool saveTo(const QString &path, QString *error) const;
};

// Where the head reaches on the paper, in dots. A print starts a little after
// the label's leading edge and has to end before the gap, or the printer looks
// for the label after the next one.
struct Reach {
    QPoint head;     // where the head's top dot prints its first line, maybe off the paper
    QRect printable; // what the head can burn
    QRect safe;      // the same, with equal margins on opposite sides
    static Reach of(const Label &label, const QPoint &nudge = {});
};
