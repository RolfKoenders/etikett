#include "label.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>

#include <algorithm>
#include <optional>

namespace {

// The first printed line lands 14 dots after the label's leading edge and the
// head's first dot 4 dots below its top, on 14 mm wide labels. Measured on
// printed 30 x 14 mm labels by the LTF Fichero Printer project (MIT).
constexpr int kFirstX = 14;
constexpr int kFirstY = 4;
constexpr int kTailDots = 16;
constexpr int kMeasuredWidth = 112;

int number(const QVariantMap &map, const char *key, int fallback, int low, int high) {
    bool ok = false;
    const double value = map.value(key).toDouble(&ok);
    return ok && value == value ? int(qBound(double(low), value, double(high))) : fallback;
}

QString choice(const QVariantMap &map, const char *key, const QStringList &choices) {
    const QString value = map.value(key).toString();
    return choices.contains(value) ? value : choices.first();
}

} // namespace

ElementMap Element::defaults(const QString &type) {
    ElementMap e{{"type", type}, {"x", 16}, {"y", 12}, {"w", 96}, {"h", 48}, {"turns", 0}, {"invert", false}, {"locked", false}};
    if (type == "text") {
        e.insert({{"text", QString()}, {"font", QString()}, {"bold", true}, {"italic", false}, {"align", 1},
                  {"valign", 1}, {"fit", true}, {"size", 32}, {"spacing", 100}});
    } else if (type == "code") {
        e.insert({{"text", QString()}, {"format", "QRCode"}, {"caption", true}, {"level", "M"}, {"w", 80}, {"h", 80}});
    } else if (type == "image") {
        e.insert({{"data", QString()}, {"mode", "auto"}, {"tone", 0}, {"w", 80}, {"h", 80}});
    } else if (type == "symbol") {
        e.insert({{"symbol", "star"}, {"stroke", 20}, {"w", 64}, {"h", 64}});
    } else if (type == "shape") {
        e.insert({{"form", "rounded"}, {"thickness", 3}, {"filled", false}, {"corner", 12}});
    } else {
        return {};
    }
    return e;
}

ElementMap Element::checked(const ElementMap &in) {
    const QString type = in.value("type").toString();
    ElementMap e = defaults(type);
    if (e.isEmpty())
        return {};
    e["id"] = in.value("id").toInt();
    e["x"] = number(in, "x", e["x"].toInt(), -4000, 4000);
    e["y"] = number(in, "y", e["y"].toInt(), -4000, 4000);
    e["w"] = number(in, "w", e["w"].toInt(), kSmallest, 4000);
    e["h"] = number(in, "h", e["h"].toInt(), kSmallest, 4000);
    e["turns"] = number(in, "turns", 0, 0, 3);
    e["invert"] = in.value("invert").toBool();
    e["locked"] = in.value("locked").toBool();
    if (type == "text") {
        e["text"] = in.value("text").toString();
        e["font"] = in.value("font").toString();
        e["bold"] = in.value("bold", true).toBool();
        e["italic"] = in.value("italic").toBool();
        e["align"] = number(in, "align", 1, 0, 2);
        e["valign"] = number(in, "valign", 1, 0, 2);
        e["fit"] = in.value("fit", true).toBool();
        e["size"] = number(in, "size", 32, 6, 400);
        e["spacing"] = number(in, "spacing", 100, 60, 200);
    } else if (type == "code") {
        e["text"] = in.value("text").toString();
        e["format"] = choice(in, "format", {"QRCode", "DataMatrix", "Aztec", "PDF417", "Code128", "Code39", "EAN13", "EAN8", "UPCA", "ITF"});
        e["caption"] = in.value("caption", true).toBool();
        e["level"] = choice(in, "level", {"M", "L", "Q", "H"});
    } else if (type == "image") {
        e["data"] = in.value("data").toString();
        e["mode"] = choice(in, "mode", {"auto", "drawing", "photo", "atkinson", "pattern"});
        e["tone"] = number(in, "tone", 0, -100, 100);
    } else if (type == "symbol") {
        e["symbol"] = in.value("symbol", "star").toString();
        e["stroke"] = number(in, "stroke", 20, 5, 40);
    } else if (type == "shape") {
        e["form"] = choice(in, "form", {"rounded", "rectangle", "ellipse", "line"});
        e["thickness"] = number(in, "thickness", 3, 1, 100);
        e["filled"] = in.value("filled").toBool();
        e["corner"] = number(in, "corner", 12, 0, 200);
    }
    return e;
}

QRect Element::box(const ElementMap &e) {
    return {e["x"].toInt(), e["y"].toInt(), e["w"].toInt(), e["h"].toInt()};
}

void Element::setBox(ElementMap &e, const QRect &box) {
    e["x"] = box.x();
    e["y"] = box.y();
    e["w"] = box.width();
    e["h"] = box.height();
}

bool Label::blank() const {
    return std::all_of(elements.begin(), elements.end(), [](const ElementMap &e) {
        const QString type = e["type"].toString();
        return (type == "text" || type == "code") && e["text"].toString().trimmed().isEmpty();
    });
}

bool Label::uses(const QString &variable) const {
    const QRegularExpression used("\\{" + QRegularExpression::escape(variable) + "([:+-][^{}]*)?\\}",
                                  QRegularExpression::CaseInsensitiveOption);
    for (const ElementMap &e : elements)
        if (e.value("text").toString().contains(used))
            return true;
    return false;
}

bool Label::hasPassword() const {
    static const QRegularExpression wifi("^\\s*WIFI:(?:.*;)?P:[^;]", QRegularExpression::CaseInsensitiveOption);
    return std::any_of(elements.begin(), elements.end(), [](const ElementMap &e) { return e.value("text").toString().contains(wifi); });
}

QString Label::suggestedName() const {
    for (const char *type : {"text", "code"}) {
        for (const ElementMap &e : elements) {
            if (e.value("type").toString() != type)
                continue;
            // What changes from label to label is no name, unless it is all there is.
            static const QRegularExpression variable("\\{[^{}]*\\}");
            const QString whole = e.value("text").toString();
            QString text = QString(whole).remove(variable).simplified();
            if (text.isEmpty())
                text = (isList() ? expand(whole, 0) : QString(whole).remove('{').remove('}')).simplified();
            if (!text.isEmpty())
                return text.size() > 40 ? text.left(39).trimmed() + QChar(0x2026) : text;
        }
    }
    return {};
}

QJsonObject Label::toJson() const {
    QJsonArray items;
    for (ElementMap e : elements) {
        e.remove("id");
        items << QJsonObject::fromVariantMap(e);
    }
    QJsonObject json{{"etikett", 1}, {"id", id}, {"length", length}, {"width", width},
                     {"paper", paper}, {"tint", tint}, {"elements", items}};
    if (named)
        json["name"] = name;
    if (!columns.isEmpty()) {
        QJsonArray table;
        for (const QStringList &row : rows)
            table << QJsonArray::fromStringList(row);
        json["columns"] = QJsonArray::fromStringList(columns);
        json["rows"] = table;
    }
    if (counterStart != 1)
        json["counterStart"] = counterStart;
    if (count != 1)
        json["count"] = count;
    return json;
}

Label Label::fromJson(const QJsonObject &json, QString *error) {
    Label label;
    if (error)
        error->clear();
    if (LabelSet::isSet(json)) {
        if (error)
            *error = tr("This is a set of labels, not one label");
        return label;
    }
    if (json.value("etikett").toInt() < 1 || !json.value("elements").isArray()) {
        if (error)
            *error = tr("This isn't an Etikett label");
        return label;
    }
    const QVariantMap map = json.toVariantMap();
    label.id = json.value("id").toString();
    label.name = json.value("name").toString();
    label.named = !label.name.isEmpty();
    label.length = number(map, "length", 30, 10, 300);
    label.width = number(map, "width", 14, 8, 15);
    label.paper = number(map, "paper", Gap, Gap, Continuous);
    label.tint = choice(map, "tint", {"white", "clear", "yellow", "pink", "blue", "green"});
    label.counterStart = number(map, "counterStart", 1, 0, 99999999);
    label.count = number(map, "count", 1, 1, 999);
    int id = 0;
    for (const QJsonValue &value : json.value("elements").toArray()) {
        ElementMap e = Element::checked(value.toObject().toVariantMap());
        if (e.isEmpty())
            continue;
        e["id"] = ++id;
        label.elements << e;
    }
    for (const QJsonValue &value : json.value("columns").toArray())
        label.columns << value.toString();
    for (const QJsonValue &value : json.value("rows").toArray()) {
        QStringList row;
        for (const QJsonValue &cell : value.toArray())
            row << cell.toString();
        while (row.size() < label.columns.size())
            row << QString();
        if (!label.columns.isEmpty())
            label.rows << row;
    }
    if (label.rows.isEmpty())
        label.columns.clear();
    if (!label.named)
        label.name = label.suggestedName();
    return label;
}

// ---- Files ----

static QJsonObject readJson(const QString &path, QString *error) {
    QFile file(path);
    if (file.open(QIODevice::ReadOnly))
        return QJsonDocument::fromJson(file.readAll()).object();
    *error = Label::tr("Can't read %1: %2").arg(path, file.errorString());
    return {};
}

static bool writeJson(const QJsonObject &object, const QString &path, QString *error) {
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    const QByteArray json = QJsonDocument(object).toJson();
    if (file.open(QIODevice::WriteOnly) && file.write(json) == json.size() && file.commit())
        return true;
    if (error)
        *error = Label::tr("Can't save %1: %2").arg(path, file.errorString());
    return false;
}

Label Label::fromFile(const QString &path, QString *error) {
    QString wrong;
    const QJsonObject json = readJson(path, &wrong);
    const Label label = wrong.isEmpty() ? fromJson(json, &wrong) : Label();
    if (error)
        *error = wrong;
    return label;
}

bool Label::saveTo(const QString &path, QString *error) const {
    return writeJson(toJson(), path, error);
}

QJsonObject LabelSet::toJson() const {
    QJsonArray items;
    for (const Label &label : labels) {
        QJsonObject json = label.toJson();
        json.remove("id");
        items << json;
    }
    return {{"etikett", 1}, {"name", name}, {"labels", items}};
}

LabelSet LabelSet::fromJson(const QJsonObject &json, QString *error) {
    LabelSet set;
    error->clear();
    set.name = json.value("name").toString().simplified().left(60);
    for (const QJsonValue &value : json.value("labels").toArray()) {
        Label label = Label::fromJson(value.toObject(), error);
        if (!error->isEmpty())
            return {};
        label.id.clear();
        set.labels << label;
    }
    if (json.value("etikett").toInt() < 1 || set.labels.isEmpty()) {
        *error = tr("There are no labels in this set");
        return {};
    }
    if (set.name.isEmpty())
        set.name = tr("Unnamed set");
    return set;
}

LabelSet LabelSet::fromFile(const QString &path, QString *error) {
    error->clear();
    const QJsonObject json = readJson(path, error);
    return error->isEmpty() ? fromJson(json, error) : LabelSet();
}

bool LabelSet::saveTo(const QString &path, QString *error) const {
    return writeJson(toJson(), path, error);
}

QString Label::expand(const QString &text, int record, const QDateTime &now) const {
    if (!text.contains('{'))
        return text;
    static const QRegularExpression variable("\\{([^{}]+)\\}");
    static const QRegularExpression moment("^(date|time)\\s*(?:([+-])\\s*(\\d{1,5})\\s*([hdwmy]?))?\\s*(?::(.+))?$",
                                           QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression counter("^n(?::(0+))?$", QRegularExpression::CaseInsensitiveOption);
    QString out;
    qsizetype last = 0;
    for (auto it = variable.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        const QString name = match.captured(1).trimmed();
        QString value = match.captured(0);
        // A column wins: it is the user's own word.
        int column = -1;
        for (int i = 0; i < columns.size() && column < 0; ++i)
            if (columns[i].compare(name, Qt::CaseInsensitive) == 0)
                column = i;
        if (column >= 0) {
            if (record >= 0 && record < rows.size())
                value = rows[record].value(column);
        } else if (const auto m = counter.match(name); m.hasMatch()) {
            value = QString::number(counterStart + qMax(0, record)).rightJustified(m.capturedLength(1), '0');
        } else if (const auto m = moment.match(name); m.hasMatch()) {
            QDateTime at = now;
            const int step = m.captured(3).toInt() * (m.captured(2) == "-" ? -1 : 1);
            const QString unit = m.captured(4).toLower();
            const bool time = m.captured(1).toLower() == "time";
            if (unit == "h" || (unit.isEmpty() && time))
                at = at.addSecs(qint64(step) * 3600);
            else if (unit == "w")
                at = at.addDays(step * 7);
            else if (unit == "m")
                at = at.addMonths(step);
            else if (unit == "y")
                at = at.addYears(step);
            else
                at = at.addDays(step);
            const QString format = m.captured(5).trimmed();
            value = QLocale().toString(at, !format.isEmpty() ? format : time ? QString("HH:mm") : QString("d MMM yyyy"));
        }
        out += text.mid(last, match.capturedStart() - last) + value;
        last = match.capturedEnd();
    }
    return out + text.mid(last);
}

namespace {

QChar separatorOf(const QString &text) {
    const QString first = text.section('\n', 0, 0);
    if (first.contains('\t'))
        return '\t';
    return first.count(';') > first.count(',') ? ';' : ',';
}

// The lines that have something in them. Without a separator, each is one cell.
QVector<QStringList> readLines(const QString &text, std::optional<QChar> separator) {
    QVector<QStringList> lines;
    QStringList line;
    QString cell;
    bool quoted = false;
    const auto endLine = [&] {
        line << cell.trimmed();
        cell.clear();
        if (line.size() > 1 || !line.first().isEmpty())
            lines << line;
        line.clear();
    };
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (quoted) {
            if (c != '"')
                cell += c;
            else if (i + 1 < text.size() && text[i + 1] == '"')
                cell += text[++i];
            else
                quoted = false;
        } else if (c == '"' && cell.trimmed().isEmpty()) {
            cell.clear();
            quoted = true;
        } else if (separator && c == *separator) {
            line << cell.trimmed();
            cell.clear();
        } else if (c == '\n') {
            endLine();
        } else if (c != '\r' && c != QChar(0xfeff)) {
            cell += c;
        }
    }
    if (!cell.isEmpty() || !line.isEmpty())
        endLine();
    return lines;
}

} // namespace

bool Label::parseTable(const QString &text, QStringList *columns, QVector<QStringList> *rows) {
    columns->clear();
    rows->clear();
    QVector<QStringList> lines = readLines(text, separatorOf(text));
    if (lines.size() < 2)
        return false;
    *columns = lines.takeFirst();
    for (int i = 0; i < columns->size(); ++i)
        if ((*columns)[i].isEmpty())
            (*columns)[i] = QString::number(i + 1);
    for (QStringList &row : lines) {
        while (row.size() < columns->size())
            row << QString();
        *rows << row.mid(0, columns->size());
    }
    return true;
}

bool Label::parseList(const QString &text, QStringList *columns, QVector<QStringList> *rows) {
    *columns = {"1"};
    *rows = readLines(text, {});
    return !rows->isEmpty();
}

bool Label::startsWithNames(const QString &text) const {
    const QStringList first = readLines(text, separatorOf(text)).value(0);
    // A 1 is the start of a list of numbers, also when {1} is on the label.
    return first.size() > 1 || (first.size() == 1 && first.first() != "1" && uses(first.first()));
}

Reach Reach::of(const Label &label, const QPoint &nudge) {
    const QRect paper(0, 0, label.dotsX(), label.dotsY());
    // Narrower and wider paper is taken to run through the middle of the slot.
    const int top = kFirstY + (label.dotsY() - kMeasuredWidth) / 2 - nudge.y();
    // An endless tape has no edge to stay away from: it starts at the first line.
    const bool endless = label.paper == Label::Continuous;
    const int left = endless ? 0 : kFirstX - nudge.x();
    const int right = endless ? label.dotsX() : label.dotsX() - kTailDots;
    Reach reach;
    reach.head = QPoint(left, top);
    reach.printable = QRect(reach.head, QPoint(right - 1, top + kHeadDots - 1)).intersected(paper);
    const QRect p = reach.printable;
    const int sides = qMax(p.left(), paper.right() - p.right());
    const int ends = qMax(p.top(), paper.bottom() - p.bottom());
    reach.safe = paper.adjusted(sides, ends, -sides, -ends);
    return reach;
}
