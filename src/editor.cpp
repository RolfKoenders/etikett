#include "editor.h"

#include "codes.h"

#include <QClipboard>
#include <QFile>
#include <QGuiApplication>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeData>
#include <QPainter>
#include <QSaveFile>
#include <QUrl>
#include <QUuid>

#include <algorithm>
#include <functional>

namespace {

const QString kMime = "application/x-etikett-elements";
constexpr int kSnap = 3;
constexpr int kUndoSteps = 200;

QImage readPicture(const QUrl &file) {
    QImageReader reader(file.isLocalFile() ? file.toLocalFile() : file.toString());
    reader.setAutoTransform(true);
    // A drawing has no pixels of its own: ask for enough of them.
    if (reader.format().startsWith("svg") && reader.size().isValid())
        reader.setScaledSize(reader.size().scaled(600, 600, Qt::KeepAspectRatio));
    return reader.read();
}

// An empty frame goes around things, so it isn't in their way.
bool isFrame(const ElementMap &e) {
    return e["type"] == "shape" && e["form"] != "line" && !e["filled"].toBool();
}

} // namespace

Editor::Editor(QObject *parent) : QAbstractListModel(parent) {
    m_sameKind.setSingleShot(true);
    m_sameKind.setInterval(900);
    connect(&m_sameKind, &QTimer::timeout, this, [this] { m_lastKind.clear(); });
    // Reading the codes back takes longer than drawing, so it waits for a
    // pause in the changes.
    m_scan.setSingleShot(true);
    m_scan.setInterval(200);
    connect(&m_scan, &QTimer::timeout, this, [this] {
        const auto unreadable = Render::scan(m_label, m_record, m_drawing.dots);
        if (unreadable != m_unreadable) {
            m_unreadable = unreadable;
            notifyElements();
            emit problemsChanged();
        }
    });
    newLabel();
}

int Editor::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_shownRows;
}

QHash<int, QByteArray> Editor::roleNames() const {
    return {{IdRole, "elementId"}, {TypeRole, "type"}, {XRole, "dotX"}, {YRole, "dotY"}, {WRole, "dotW"}, {HRole, "dotH"},
            {LockedRole, "locked"}, {SelectedRole, "selected"}, {TitleRole, "title"}, {ProblemRole, "problem"}, {SymbolRole, "symbol"}, {TextRole, "text"}};
}

QVariant Editor::data(const QModelIndex &index, int role) const {
    if (index.row() < 0 || index.row() >= m_label.elements.size())
        return {};
    const ElementMap &e = m_label.elements[index.row()];
    const int id = e["id"].toInt();
    const QString type = e["type"].toString();
    switch (role) {
    case IdRole: return id;
    case TypeRole: return type;
    case XRole: return e["x"];
    case YRole: return e["y"];
    case WRole: return e["w"];
    case HRole: return e["h"];
    case LockedRole: return e["locked"];
    case TextRole: return e.value("text").toString();
    case SelectedRole: return m_selection.contains(id);
    case ProblemRole: return m_drawing.problems.value(id, m_unreadable.value(id));
    case TitleRole:
        if (type == "text" || type == "code") {
            const QString text = m_label.expand(e["text"].toString(), m_record).simplified();
            return !text.isEmpty() ? text : type == "text" ? tr("Empty text") : tr("Empty code");
        }
        if (type == "image")
            return tr("Picture");
        if (type == "symbol")
            return QString(e["symbol"].toString()).replace('-', ' ');
        return e["form"] == "line" ? tr("Line") : e["form"] == "ellipse" ? tr("Ellipse") : tr("Frame");
    case SymbolRole:
        return type == "text" ? QString("type") : type == "code" ? (Code::isLinear(e["format"].toString()) ? "barcode" : "qr-code")
             : type == "image" ? "image" : type == "symbol" ? e["symbol"].toString()
             : e["form"] == "line" ? "minus" : e["form"] == "ellipse" ? "circle" : "square";
    }
    return {};
}

ElementMap *Editor::find(int id) {
    for (ElementMap &e : m_label.elements)
        if (e["id"].toInt() == id)
            return &e;
    return nullptr;
}

const ElementMap *Editor::find(int id) const {
    return const_cast<Editor *>(this)->find(id);
}

// The rows match the elements again after any change, without a reset unless
// their number went down, so a delegate under the mouse survives a drag.
void Editor::notifyElements() {
    const int rows = int(m_label.elements.size());
    if (rows > m_shownRows) {
        beginInsertRows({}, m_shownRows, rows - 1);
        m_shownRows = rows;
        endInsertRows();
    } else if (rows < m_shownRows) {
        beginRemoveRows({}, rows, m_shownRows - 1);
        m_shownRows = rows;
        endRemoveRows();
    }
    if (rows > 0)
        emit dataChanged(index(0), index(rows - 1));
}

void Editor::redraw() {
    m_reach = Reach::of(m_label, m_nudge);
    m_record = qBound(0, m_record, m_label.records() - 1);
    m_drawing = Render::draw(m_label, m_record, &m_reach);
    // An old verdict on a code that has since changed would mislead.
    m_scan.start();
    emit drawn();
}

void Editor::refresh() {
    if (!m_label.named)
        m_label.name = m_label.suggestedName();
    redraw();
    notifyElements();
    emit changed();
    emit selectionChanged();
    emit problemsChanged();
}

void Editor::change(const QString &kind, const std::function<void(Label &)> &edit) {
    const Snapshot before{m_label, m_selection};
    edit(m_label);
    if (m_inGesture) {
        // The whole gesture is one step, kept when it ends.
        refresh();
        return;
    }
    if (m_label.toJson() == before.label.toJson() && m_label.name == before.label.name) {
        refresh();
        return;
    }
    if (kind.isEmpty() || kind != m_lastKind || m_undo.isEmpty()) {
        m_undo << before;
        if (m_undo.size() > kUndoSteps)
            m_undo.removeFirst();
    }
    m_redo.clear();
    m_lastKind = kind;
    m_sameKind.start();
    refresh();
    emit edited();
}

void Editor::restore(const Snapshot &snapshot) {
    m_label = snapshot.label;
    m_selection = snapshot.selection;
    m_lastKind.clear();
    refresh();
    emit edited();
}

void Editor::undo() {
    if (m_inGesture || m_undo.isEmpty())
        return;
    m_redo << Snapshot{m_label, m_selection};
    restore(m_undo.takeLast());
}

void Editor::redo() {
    if (m_inGesture || m_redo.isEmpty())
        return;
    m_undo << Snapshot{m_label, m_selection};
    restore(m_redo.takeLast());
}

void Editor::load(const Label &label) {
    m_label = label;
    if (m_label.id.isEmpty())
        m_label.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_lastId = 0;
    for (ElementMap &e : m_label.elements)
        e["id"] = ++m_lastId;
    m_selection.clear();
    m_undo.clear();
    m_redo.clear();
    m_lastKind.clear();
    m_unreadable.clear();
    m_guides.clear();
    m_inGesture = false;
    m_record = 0;
    refresh();
    emit guidesChanged();
    emit labelChanged();
}

void Editor::newLabel() {
    // On the paper that is in the printer, which is most likely the last one used.
    Label label;
    label.length = m_label.length;
    label.width = m_label.width;
    // Not endless, which can't be printed yet.
    if (m_label.paper != Label::Continuous)
        label.paper = m_label.paper;
    label.tint = m_label.tint;
    load(label);
}

void Editor::setName(const QString &name) {
    const QString wanted = name.simplified();
    change("name", [&](Label &label) {
        label.named = !wanted.isEmpty();
        label.name = wanted;
    });
}

void Editor::setLength(int length) {
    const int now = qBound(10, length, 300);
    change("length", [&](Label &label) { label.length = now; });
}

void Editor::setWidth(int width) {
    const int now = qBound(8, width, 15);
    change("width", [&](Label &label) {
        // Things stay at the same height on the head.
        const int shift = (now - label.width) * kDotsPerMm / 2;
        for (ElementMap &e : label.elements)
            e["y"] = e["y"].toInt() + shift;
        label.width = now;
    });
}

void Editor::setPaper(int paper) {
    change("paper", [&](Label &label) { label.paper = qBound(0, paper, 2); });
}

void Editor::setTint(const QString &tint) {
    change("tint", [&](Label &label) { label.tint = tint; });
}

void Editor::setCounterStart(int start) {
    change("counterStart", [&](Label &label) { label.counterStart = qBound(0, start, 99999999); });
}

void Editor::setCount(int count) {
    change("count", [&](Label &label) { label.count = qBound(1, count, 999); });
}

void Editor::setRecord(int record) {
    m_record = record;
    refresh();
}

void Editor::setNudge(const QPoint &nudge) {
    if (nudge == m_nudge)
        return;
    m_nudge = nudge;
    refresh();
}

QVariantMap Editor::current() const {
    if (m_selection.isEmpty())
        return {};
    const ElementMap *first = find(m_selection.first());
    if (!first)
        return {};
    QVariantMap map = *first;
    if (m_selection.size() == 1) {
        const int id = map["id"].toInt();
        map["problem"] = m_drawing.problems.value(id, m_unreadable.value(id));
    }
    for (int id : m_selection) {
        const ElementMap *e = find(id);
        map.removeIf([&](const auto &item) { return item.key() != "problem" && (!e || e->value(item.key()) != item.value()); });
    }
    // Half a megabyte of picture is of no use to the window.
    map.remove("data");
    return map;
}

QRect Editor::selectionBox() const {
    QRect box;
    for (int id : m_selection)
        if (const ElementMap *e = find(id))
            box |= Element::box(*e);
    return box;
}

QStringList Editor::problems() const {
    QStringList all;
    for (const ElementMap &e : m_label.elements) {
        const int id = e["id"].toInt();
        const QString problem = m_drawing.problems.value(id, m_unreadable.value(id));
        if (!problem.isEmpty())
            all << problem;
    }
    all.removeDuplicates();
    return all;
}

QStringList Editor::batchProblems() const {
    QStringList all;
    for (int record = 0; record < records(); ++record) {
        QStringList here = Render::draw(m_label, record, &m_reach).problems.values();
        here.removeDuplicates();
        for (const QString &problem : std::as_const(here))
            all << tr("Label %1: %2").arg(record + 1).arg(problem);
    }
    return all;
}

void Editor::refreshTime() {
    if (m_label.uses("date") || m_label.uses("time"))
        refresh();
}

int Editor::codeCount() const {
    int count = 0;
    for (const ElementMap &e : m_label.elements)
        count += e["type"].toString() == "code";
    return count;
}

void Editor::select(int id, bool extend) {
    if (!extend) {
        m_selection = find(id) ? QVector<int>{id} : QVector<int>{};
    } else if (m_selection.contains(id)) {
        m_selection.removeAll(id);
    } else if (find(id)) {
        m_selection << id;
    }
    m_lastKind.clear();
    notifyElements();
    emit selectionChanged();
}

void Editor::selectAll() {
    m_selection.clear();
    for (const ElementMap &e : m_label.elements)
        if (!e["locked"].toBool())
            m_selection << e["id"].toInt();
    notifyElements();
    emit selectionChanged();
}

void Editor::selectWithin(const QRectF &area) {
    m_selection.clear();
    for (const ElementMap &e : m_label.elements)
        if (!e["locked"].toBool() && area.normalized().intersects(QRectF(Element::box(e))))
            m_selection << e["id"].toInt();
    notifyElements();
    emit selectionChanged();
}

void Editor::selectNext(int step) {
    const int count = elementCount();
    if (count == 0)
        return;
    int at = step > 0 ? -1 : count;
    for (int i = 0; i < count; ++i)
        if (!m_selection.isEmpty() && m_label.elements[i]["id"].toInt() == m_selection.last())
            at = i;
    select(m_label.elements[(at + step + count) % count]["id"].toInt());
}

void Editor::clearSelection() {
    select(0);
}

int Editor::elementAt(double x, double y, bool lockedToo) const {
    const QPoint at{int(std::floor(x)), int(std::floor(y))};
    int frame = 0;
    for (auto e = m_label.elements.crbegin(); e != m_label.elements.crend(); ++e) {
        const QRect box = Element::box(*e);
        if (!box.adjusted(-1, -1, 1, 1).contains(at) || ((*e)["locked"].toBool() && !lockedToo))
            continue;
        // Inside an empty frame one means what the frame is around.
        const bool hollow = (*e)["type"] == "shape" && !(*e)["filled"].toBool() && (*e)["form"] != "line" && !(*e)["invert"].toBool();
        const int edge = qMax(4, (*e)["thickness"].toInt() + 1);
        if (hollow && box.adjusted(edge, edge, -edge, -edge).contains(at)) {
            if (!frame)
                frame = (*e)["id"].toInt();
            continue;
        }
        return (*e)["id"].toInt();
    }
    return frame;
}

// The empty rectangle that has the most room for something of this size, or
// nothing when it would come out too small to be of use.
QRect Editor::freePlace(const QSize &wanted, bool keepShape) const {
    constexpr int kStep = 4, kGap = 6;
    const QRect safe = m_reach.safe;
    const int across = safe.width() / kStep, down = safe.height() / kStep;
    QVector<bool> taken(across * down, false);
    for (const ElementMap &e : m_label.elements) {
        if (isFrame(e))
            continue;
        const QRect box = Element::box(e).adjusted(-kGap, -kGap, kGap, kGap).translated(-safe.topLeft());
        for (int y = 0; y < down; ++y)
            for (int x = 0; x < across; ++x)
                if (box.intersects(QRect(x * kStep, y * kStep, kStep, kStep)))
                    taken[y * across + x] = true;
    }
    QRect best;
    double most = 0;
    for (int top = 0; top < down; ++top) {
        // The columns that are still free from the top row down to this one.
        QVector<bool> free(across, true);
        for (int bottom = top; bottom < down; ++bottom) {
            int start = 0;
            for (int x = 0; x <= across; ++x) {
                if (x < across) {
                    free[x] = free[x] && !taken[bottom * across + x];
                    if (free[x])
                        continue;
                }
                // Up to the very edge, where the steps don't come out even.
                const int right = x == across ? safe.width() : x * kStep, height = bottom == down - 1 ? safe.height() - top * kStep : (bottom + 1 - top) * kStep;
                const QRect place(safe.x() + start * kStep, safe.y() + top * kStep, right - start * kStep, height);
                start = x + 1;
                if (place.width() <= 0)
                    continue;
                const double w = qMin(1.0, double(place.width()) / wanted.width()), h = qMin(1.0, double(place.height()) / wanted.height());
                const double score = keepShape ? qMin(w, h) : w * h;
                if (score > most || (score == most && place.width() * place.height() > best.width() * best.height())) {
                    most = score;
                    best = place;
                }
            }
        }
    }
    if (keepShape ? most < 0.45 : best.width() < 40 || best.height() < 20)
        return {};
    const QSize size = keepShape ? wanted.scaled(best.size(), Qt::KeepAspectRatio).boundedTo(wanted) : wanted.boundedTo(best.size());
    return QRect(best.x() + (best.width() - size.width()) / 2, best.y() + (best.height() - size.height()) / 2, size.width(), size.height());
}

// Takes a part of the largest text, which draws itself smaller by that. Texts
// and barcodes go below it, the rest goes in front.
QRect Editor::makeRoom(Label &label, const QSize &wanted, bool below) const {
    ElementMap *text = nullptr;
    for (ElementMap &e : label.elements)
        if (e["type"] == "text" && e["fit"].toBool() && !e["locked"].toBool()
            && (!text || e["w"].toInt() * e["h"].toInt() > (*text)["w"].toInt() * (*text)["h"].toInt()))
            text = &e;
    if (!text)
        return {};
    constexpr int kGap = 8;
    QRect rest = Element::box(*text) & m_reach.safe;
    QRect place = rest;
    if (below) {
        const int height = qMin(wanted.height(), rest.height() * 45 / 100);
        if (height < 24)
            return {};
        place.setTop(rest.bottom() + 1 - height);
        place.setWidth(qMin(wanted.width(), rest.width()));
        place.moveLeft(rest.left() + (rest.width() - place.width()) / 2);
        rest.setBottom(place.top() - kGap - 1);
    } else {
        place.setSize(wanted.scaled(QSize(rest.width(), rest.height()), Qt::KeepAspectRatio).boundedTo(wanted));
        place.moveTop(rest.top() + (rest.height() - place.height()) / 2);
        rest.setLeft(place.right() + 1 + kGap + 2);
        if (rest.width() < 48)
            return {};
    }
    Element::setBox(*text, rest);
    return place;
}

int Editor::add(const QString &type, const QVariantMap &properties, const QPointF &at) {
    ElementMap e = Element::defaults(type);
    if (e.isEmpty())
        return 0;
    for (auto it = properties.begin(); it != properties.end(); ++it)
        e[it.key()] = it.value();
    const QRect safe = m_reach.safe;
    QSize size(e["w"].toInt(), e["h"].toInt());
    if (!properties.contains("w")) {
        const int side = safe.height();
        if (type == "text")
            size = {safe.width(), side};
        else if (type == "code")
            size = Code::isLinear(e["format"].toString()) ? QSize(qMin(safe.width(), 160), side * 3 / 4) : QSize(side, side);
        else if (type == "image") {
            const QSize picture = Render::unpackImage(e["data"].toString()).size();
            size = picture.isEmpty() ? QSize(side, side) : picture.scaled(safe.size(), Qt::KeepAspectRatio);
        } else if (type == "symbol")
            size = {qMin(64, side), qMin(64, side)};
        else if (e["form"] == "line")
            size = {safe.width(), 8};
        else
            size = safe.size();
    }
    const bool linear = type == "code" && Code::isLinear(e["format"].toString());
    const bool keepShape = type == "code" || type == "image" || type == "symbol";
    const bool pointed = at.x() >= 0 && at.y() >= 0;
    const bool around = type == "shape" && e["form"] != "line";
    QRect box(safe.topLeft(), size);
    if (!around)
        box = freePlace(size, keepShape);
    if (pointed && !around) {
        // Under the mouse, but whole on the part that prints.
        if (box.isEmpty())
            box.setSize(size.boundedTo(safe.size()));
        box.moveCenter(at.toPoint());
        box.moveLeft(qBound(safe.left(), box.left(), qMax(safe.left(), safe.right() + 1 - box.width())));
        box.moveTop(qBound(safe.top(), box.top(), qMax(safe.top(), safe.bottom() + 1 - box.height())));
    }
    const int id = ++m_lastId;
    change({}, [&](Label &label) {
        if (box.isEmpty() && (keepShape || type == "text"))
            box = makeRoom(label, size, linear || type == "text");
        if (box.isEmpty()) {
            // Over the rest, then. It is selected, so easy to move.
            box.setSize(size.boundedTo(safe.size()));
            box.moveTopLeft(safe.topLeft() + QPoint((safe.width() - box.width()) / 2, (safe.height() - box.height()) / 2));
        }
        Element::setBox(e, box);
        e = Element::checked(e);
        e["id"] = id;
        if (isFrame(e))
            label.elements.prepend(e);
        else
            label.elements << e;
        m_selection = {id};
    });
    return id;
}

bool Editor::addPictureFile(const QUrl &file, const QPointF &at) {
    const QString data = Render::packImage(readPicture(file));
    if (data.isEmpty())
        return false;
    return add("image", {{"data", data}}, at) > 0;
}

bool Editor::replacePicture(const QUrl &file) {
    const QString data = Render::packImage(readPicture(file));
    if (data.isEmpty())
        return false;
    set("data", data);
    return true;
}

void Editor::set(const QString &key, const QVariant &value) {
    if (m_selection.isEmpty())
        return;
    change("set " + key, [&](Label &label) {
        for (ElementMap &e : label.elements) {
            if (!m_selection.contains(e["id"].toInt()) || !e.contains(key) || key == "id" || key == "type")
                continue;
            ElementMap edited = e;
            edited[key] = value;
            e = Element::checked(edited);
        }
    });
}

void Editor::setText(int id, const QString &text) {
    change(QString("text %1").arg(id), [&](Label &label) {
        for (ElementMap &e : label.elements)
            if (e["id"].toInt() == id && e.contains("text")) {
                e["text"] = text;
                e = Element::checked(e);
            }
    });
}

void Editor::toggle(const QString &key) {
    set(key, !current().value(key).toBool());
}

void Editor::nudgeSelection(int dx, int dy) {
    if (m_selection.isEmpty())
        return;
    change("nudge", [&](Label &label) {
        for (ElementMap &e : label.elements)
            if (m_selection.contains(e["id"].toInt()) && !e["locked"].toBool())
                Element::setBox(e, Element::box(e).translated(dx, dy));
    });
}

void Editor::align(const QString &edge) {
    if (m_selection.isEmpty())
        return;
    const QRect frame = m_selection.size() > 1 ? selectionBox() : m_reach.safe;
    change({}, [&](Label &label) {
        for (ElementMap &e : label.elements) {
            if (!m_selection.contains(e["id"].toInt()) || e["locked"].toBool())
                continue;
            QRect box = Element::box(e);
            if (edge == "left")
                box.moveLeft(frame.left());
            else if (edge == "center")
                box.moveLeft(frame.left() + (frame.width() - box.width()) / 2);
            else if (edge == "right")
                box.moveRight(frame.right());
            else if (edge == "top")
                box.moveTop(frame.top());
            else if (edge == "middle")
                box.moveTop(frame.top() + (frame.height() - box.height()) / 2);
            else if (edge == "bottom")
                box.moveBottom(frame.bottom());
            Element::setBox(e, box);
        }
    });
}

void Editor::spaceOut(bool vertical) {
    if (m_selection.size() < 3)
        return;
    change({}, [&](Label &label) {
        QVector<ElementMap *> row;
        int free = 0;
        const QRect all = selectionBox();
        for (ElementMap &e : label.elements)
            if (m_selection.contains(e["id"].toInt())) {
                row << &e;
                free -= e[vertical ? "h" : "w"].toInt();
            }
        free += vertical ? all.height() : all.width();
        const char *side = vertical ? "y" : "x", *size = vertical ? "h" : "w";
        std::stable_sort(row.begin(), row.end(), [&](const ElementMap *a, const ElementMap *b) {
            return (*a)[side].toInt() * 2 + (*a)[size].toInt() < (*b)[side].toInt() * 2 + (*b)[size].toInt();
        });
        // Rounded from the start each time, so what is lost doesn't add up.
        int used = 0;
        for (int i = 0; i < row.size(); ++i) {
            if (!(*row[i])["locked"].toBool())
                (*row[i])[side] = (vertical ? all.top() : all.left()) + used + qRound(double(free) * i / (row.size() - 1));
            used += (*row[i])[size].toInt();
        }
    });
}

void Editor::fillLabel() {
    change({}, [&](Label &label) {
        for (ElementMap &e : label.elements)
            if (m_selection.contains(e["id"].toInt()) && !e["locked"].toBool())
                Element::setBox(e, m_reach.safe);
    });
}

void Editor::rotate() {
    if (m_selection.isEmpty())
        return;
    change({}, [&](Label &label) {
        for (ElementMap &e : label.elements) {
            if (!m_selection.contains(e["id"].toInt()) || e["locked"].toBool())
                continue;
            const QRect box = Element::box(e);
            QRect turned(QPoint(), box.size().transposed());
            turned.moveCenter(box.center());
            Element::setBox(e, turned);
            e["turns"] = (e["turns"].toInt() + 1) % 4;
        }
    });
}

void Editor::restack(int step) {
    if (m_selection.size() != 1)
        return;
    for (int i = 0; i < elementCount(); ++i)
        if (m_label.elements[i]["id"].toInt() == m_selection.first()) {
            moveElement(i, i + step);
            return;
        }
}

void Editor::moveElement(int from, int to) {
    to = qBound(0, to, elementCount() - 1);
    if (from < 0 || from >= elementCount() || from == to)
        return;
    change({}, [&](Label &label) { label.elements.move(from, to); });
}

void Editor::removeSelection() {
    if (m_selection.isEmpty())
        return;
    change({}, [&](Label &label) {
        label.elements.removeIf([&](const ElementMap &e) { return m_selection.contains(e["id"].toInt()); });
        m_selection.clear();
    });
}

QVector<ElementMap> Editor::selected() const {
    QVector<ElementMap> all;
    for (const ElementMap &e : m_label.elements)
        if (m_selection.contains(e["id"].toInt()))
            all << e;
    return all;
}

// Where they were if nothing is there now, or else a little aside, on the part
// that prints when they fit there.
QPoint Editor::besideTheRest(const QVector<ElementMap> &items) const {
    QRect all;
    for (const ElementMap &e : items)
        all |= Element::box(e);
    const auto covered = [&](const QPoint &by) {
        const QRect first = Element::box(items.first()).translated(by);
        return std::any_of(m_label.elements.begin(), m_label.elements.end(), [&](const ElementMap &e) { return Element::box(e) == first; });
    };
    if (!covered({}))
        return {};
    for (int step = 8; step < 400; step += 8)
        for (const QPoint &by : {QPoint(step, step), QPoint(-step, -step), QPoint(step, -step), QPoint(-step, step)})
            if (m_reach.safe.contains(all.translated(by)) && !covered(by))
                return by;
    int step = 8;
    while (covered({step, step}))
        step += 8;
    return {step, step};
}

void Editor::insert(Label &label, const QVector<ElementMap> &items, const QPoint &by) {
    m_selection.clear();
    for (ElementMap e : items) {
        e["id"] = ++m_lastId;
        e["locked"] = false;
        Element::setBox(e, Element::box(e).translated(by));
        m_selection << m_lastId;
        label.elements << e;
    }
}

void Editor::duplicateSelection() {
    const QVector<ElementMap> items = selected();
    if (!items.isEmpty())
        change({}, [&](Label &label) { insert(label, items, besideTheRest(items)); });
}

void Editor::copy() {
    QJsonArray items;
    QStringList texts;
    for (const ElementMap &e : m_label.elements) {
        if (!m_selection.contains(e["id"].toInt()))
            continue;
        items << QJsonObject::fromVariantMap(e);
        if (e.contains("text"))
            texts << e["text"].toString();
    }
    if (items.isEmpty())
        return;
    auto *mime = new QMimeData;
    mime->setData(kMime, QJsonDocument(items).toJson(QJsonDocument::Compact));
    if (!texts.isEmpty())
        mime->setText(texts.join('\n'));
    QGuiApplication::clipboard()->setMimeData(mime);
}

void Editor::cut() {
    copy();
    removeSelection();
}

bool Editor::paste(const QPointF &at) {
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    if (!mime)
        return false;
    if (mime->hasFormat(kMime)) {
        QVector<ElementMap> items;
        QRect all;
        for (const QJsonValue &value : QJsonDocument::fromJson(mime->data(kMime)).array()) {
            const ElementMap e = Element::checked(value.toObject().toVariantMap());
            if (!e.isEmpty()) {
                items << e;
                all |= Element::box(e);
            }
        }
        if (items.isEmpty())
            return false;
        const QPoint by = at.x() >= 0 ? at.toPoint() - all.center() : besideTheRest(items);
        change({}, [&](Label &label) { insert(label, items, by); });
        return true;
    }
    if (mime->hasImage()) {
        const QString data = Render::packImage(qvariant_cast<QImage>(mime->imageData()));
        return !data.isEmpty() && add("image", {{"data", data}}, at) > 0;
    }
    for (const QUrl &url : mime->urls())
        if (url.isLocalFile() && addPictureFile(url, at))
            return true;
    const QString text = mime->text().trimmed();
    if (text.isEmpty())
        return false;
    const bool link = text.startsWith("http://") || text.startsWith("https://");
    return add(link ? "code" : "text", {{"text", text}}, at) > 0;
}

void Editor::beginGesture(bool withCopies) {
    if (m_inGesture)
        return;
    m_inGesture = true;
    m_gestureMoved = false;
    m_before = {m_label, m_selection};
    if (withCopies)
        change({}, [&](Label &label) { insert(label, selected(), {}); });
    m_from = m_label.elements;
}

// Lines worth lining up with: the printable part, the middle of the paper, and
// the edges and middles of the other elements.
QVector<int> Editor::candidates(bool vertical, const QVector<int> &except) const {
    const auto edges = [&](const QRect &r) {
        return vertical ? QVector<int>{r.left(), r.left() + r.width() / 2, r.left() + r.width()}
                        : QVector<int>{r.top(), r.top() + r.height() / 2, r.top() + r.height()};
    };
    QVector<int> all = edges(m_reach.safe);
    all << (vertical ? dotsX() / 2 : dotsY() / 2);
    for (const ElementMap &e : m_label.elements)
        if (!except.contains(e["id"].toInt()))
            all << edges(Element::box(e));
    return all;
}

void Editor::showGuides(const QVector<int> &xs, const QVector<int> &ys) {
    QVariantList guides;
    for (int x : xs)
        guides << QVariantMap{{"vertical", true}, {"at", x}};
    for (int y : ys)
        guides << QVariantMap{{"vertical", false}, {"at", y}};
    if (guides != m_guides) {
        m_guides = guides;
        emit guidesChanged();
    }
}

namespace {

// How far to move so that one of the edges lies on a candidate, and on which.
struct Pull {
    int by = 0;
    QVector<int> onto;
};

Pull pull(const QVector<int> &edges, const QVector<int> &candidates) {
    Pull best;
    int distance = kSnap + 1;
    for (int edge : edges) {
        for (int c : candidates) {
            const int d = std::abs(c - edge);
            if (d < distance) {
                distance = d;
                best = {c - edge, {c}};
            } else if (d == distance && d <= kSnap && c - edge == best.by && !best.onto.contains(c)) {
                best.onto << c;
            }
        }
    }
    return best;
}

} // namespace

void Editor::dragBy(double dx, double dy, bool snap) {
    if (!m_inGesture || m_selection.isEmpty())
        return;
    QRect from;
    for (const ElementMap &e : m_from)
        if (m_selection.contains(e["id"].toInt()) && !e["locked"].toBool())
            from |= Element::box(e);
    if (from.isNull())
        return;
    QPoint by(qRound(dx), qRound(dy));
    QVector<int> xs, ys;
    if (snap) {
        const QRect to = from.translated(by);
        const Pull x = pull({to.left(), to.left() + to.width() / 2, to.left() + to.width()}, candidates(true, m_selection));
        const Pull y = pull({to.top(), to.top() + to.height() / 2, to.top() + to.height()}, candidates(false, m_selection));
        // Not off the line when it is dragged straight along one.
        if (dx || !dy) {
            by.rx() += x.by;
            xs = x.onto;
        }
        if (dy || !dx) {
            by.ry() += y.by;
            ys = y.onto;
        }
    }
    m_gestureMoved = m_gestureMoved || !by.isNull();
    change({}, [&](Label &label) {
        label.elements = m_from;
        for (ElementMap &e : label.elements)
            if (m_selection.contains(e["id"].toInt()) && !e["locked"].toBool())
                Element::setBox(e, Element::box(e).translated(by));
    });
    showGuides(xs, ys);
}

void Editor::resizeBy(const QString &edges, double dx, double dy, bool snap, bool keepShape) {
    if (!m_inGesture || m_selection.size() != 1)
        return;
    QRect from;
    for (const ElementMap &e : m_from)
        if (e["id"].toInt() == m_selection.first() && !e["locked"].toBool())
            from = Element::box(e);
    if (from.isNull())
        return;
    int left = from.left(), right = from.left() + from.width(), top = from.top(), bottom = from.top() + from.height();
    QVector<int> xs, ys;
    const auto move = [&](int &edge, double by, bool vertical, QVector<int> &guides) {
        edge += qRound(by);
        if (!snap || keepShape)
            return;
        const Pull p = pull({edge}, candidates(vertical, m_selection));
        edge += p.by;
        guides = p.onto;
    };
    if (edges.contains('l'))
        move(left, dx, true, xs);
    if (edges.contains('r'))
        move(right, dx, true, xs);
    if (edges.contains('t'))
        move(top, dy, false, ys);
    if (edges.contains('b'))
        move(bottom, dy, false, ys);
    int w = qMax(Element::kSmallest, right - left), h = qMax(Element::kSmallest, bottom - top);
    if (keepShape && edges.size() == 2) {
        // Follow the mouse along whichever side it pulls further.
        const double scale = qMax(double(w) / from.width(), double(h) / from.height());
        w = qMax(Element::kSmallest, qRound(from.width() * scale));
        h = qMax(Element::kSmallest, qRound(from.height() * scale));
    }
    // The edges that aren't pulled stay where they are.
    const QRect to(edges.contains('l') ? right - w : left, edges.contains('t') ? bottom - h : top, w, h);
    m_gestureMoved = m_gestureMoved || to != from;
    change({}, [&](Label &) {
        if (ElementMap *e = find(m_selection.first()))
            Element::setBox(*e, to);
    });
    showGuides(xs, ys);
}

void Editor::endGesture() {
    if (!m_inGesture)
        return;
    m_inGesture = false;
    showGuides({}, {});
    if (!m_gestureMoved || m_label.toJson() == m_before.label.toJson())
        return;
    m_undo << m_before;
    if (m_undo.size() > kUndoSteps)
        m_undo.removeFirst();
    m_redo.clear();
    m_lastKind.clear();
    refresh();
    emit edited();
}

void Editor::cancelGesture() {
    if (!m_inGesture)
        return;
    m_inGesture = false;
    m_label = m_before.label;
    m_selection = m_before.selection;
    showGuides({}, {});
    refresh();
}

bool Editor::setTable(const QString &text, bool names) {
    QStringList columns;
    QVector<QStringList> rows;
    if (!(names ? Label::parseTable(text, &columns, &rows) : Label::parseList(text, &columns, &rows)))
        return false;
    change({}, [&](Label &label) {
        // The only column got another name: what is on the label follows.
        if (label.columns.size() == 1 && columns.size() == 1 && !label.uses(columns.first())) {
            const QString from = '{' + label.columns.first() + '}', to = '{' + columns.first() + '}';
            for (ElementMap &e : label.elements)
                if (e.contains("text"))
                    e["text"] = e["text"].toString().replace(from, to, Qt::CaseInsensitive);
        }
        label.columns = columns;
        label.rows = rows;
    });
    // Something to see it work with, on a label that has nothing yet.
    if (m_label.elements.isEmpty())
        add("text", {{"text", '{' + columns.first() + '}'}});
    return true;
}

bool Editor::loadTable(const QUrl &file) {
    QFile source(file.toLocalFile());
    if (!source.open(QIODevice::ReadOnly))
        return false;
    const QString text = QString::fromUtf8(source.readAll());
    // A plain text file can be a list, the others are tables.
    return setTable(text, !file.path().endsWith(".txt", Qt::CaseInsensitive) || startsWithNames(text));
}

void Editor::clearTable() {
    change({}, [&](Label &label) {
        label.columns.clear();
        label.rows.clear();
    });
}

QString Editor::tableText() const {
    if (m_label.columns.isEmpty())
        return {};
    const auto line = [list = isList()](const QStringList &cells) {
        QStringList quoted;
        for (QString cell : cells) {
            if ((!list && cell.contains(',')) || cell.contains('"') || cell.contains('\n'))
                cell = '"' + cell.replace('"', "\"\"") + '"';
            quoted << cell;
        }
        return quoted.join(", ");
    };
    QStringList lines;
    if (!isList())
        lines << line(m_label.columns);
    for (const QStringList &row : m_label.rows)
        lines << line(row);
    return lines.join('\n');
}

QVariantList Editor::pages(bool all) const {
    QVariantList pages;
    const int from = all ? 0 : m_record;
    const int to = all ? records() : m_record + 1;
    for (int record = from; record < to; ++record)
        pages << Render::lines(Render::draw(m_label, record, &m_reach).dots, m_label, m_nudge);
    return pages;
}

QVariantList Editor::alignmentPage() const {
    // A frame just inside what the printer reaches on every side, and a cross
    // in the middle of the paper. What is off on paper is what to correct.
    QImage page(dotsX(), dotsY(), QImage::Format_Grayscale8);
    page.fill(255);
    QPainter painter(&page);
    const QRect safe = m_reach.safe;
    painter.setPen(QPen(Qt::black, 1));
    painter.drawRect(safe.adjusted(0, 0, -1, -1));
    painter.drawRect(safe.adjusted(1, 1, -2, -2));
    const QPoint middle(dotsX() / 2, dotsY() / 2);
    painter.fillRect(middle.x() - 1, safe.top(), 2, safe.height(), Qt::black);
    painter.fillRect(safe.left(), middle.y() - 1, safe.width(), 2, Qt::black);
    // A tick for every millimeter from the middle.
    for (int x = middle.x() % kDotsPerMm; x < dotsX(); x += kDotsPerMm)
        if (safe.contains(x, middle.y()))
            painter.fillRect(x, middle.y() - 5, 1, 10, Qt::black);
    for (int y = middle.y() % kDotsPerMm; y < dotsY(); y += kDotsPerMm)
        if (safe.contains(middle.x(), y))
            painter.fillRect(middle.x() - 5, y, 10, 1, Qt::black);
    painter.end();
    return {Render::lines(page, m_label, m_nudge)};
}

bool Editor::exportPicture(const QUrl &file) const {
    QSaveFile out(file.toLocalFile());
    out.setDirectWriteFallback(false);
    const QImage &dots = m_drawing.dots;
    return out.open(QIODevice::WriteOnly) && dots.scaled(dots.size() * 4).save(&out, "PNG") && out.commit();
}

bool Editor::exportLabel(const QUrl &file) const {
    return m_label.saveTo(file.toLocalFile());
}
