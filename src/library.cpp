#include "library.h"

#include "editor.h"
#include "render.h"

#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

Library::Library(Editor *editor, const QString &directory, QObject *parent)
    : QObject(parent), m_editor(editor), m_directory(directory.isEmpty() ? defaultDirectory() : directory),
      m_favorites(QSettings().value("favorites").toStringList()), m_byName(QSettings().value("library/byName").toBool()) {
    QDir().mkpath(m_directory);
    m_save.setSingleShot(true);
    m_save.setInterval(500);
    connect(&m_save, &QTimer::timeout, this, &Library::save);
    if (m_editor)
        connect(m_editor, &Editor::edited, this, [this] { m_save.start(); });
    refresh();
}

Library::~Library() {
    if (m_save.isActive())
        save();
}

QString Library::defaultDirectory() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/etikett/labels";
}

QString Library::pathOf(const QString &id) const {
    // An id comes from a file and becomes a file name, so nothing but a name.
    return m_directory + '/' + QString(id).replace('/', '_') + ".etikett";
}

QString Library::find(const QString &idOrName) const {
    for (const QVariant &item : m_labels) {
        const QVariantMap label = item.toMap();
        if (label["id"].toString() == idOrName || label["name"].toString().compare(idOrName, Qt::CaseInsensitive) == 0)
            return label["id"].toString();
    }
    return {};
}

void Library::refresh() {
    QHash<QString, QVariantMap> known;
    for (const QVariant &item : std::as_const(m_labels))
        known.insert(item.toMap()["id"].toString(), item.toMap());
    QVariantList labels;
    for (const QFileInfo &file : QDir(m_directory).entryInfoList({"*.etikett"}, QDir::Files, QDir::Time)) {
        const QString id = file.completeBaseName();
        const qint64 stamp = file.lastModified().toMSecsSinceEpoch();
        const QString key = "label/" + id;
        QVariantMap card = known.value(id);
        if (card["stamp"].toLongLong() != stamp) {
            QString error;
            const Label label = Label::fromFile(file.filePath(), &error);
            if (!error.isEmpty())
                continue;
            card = {{"id", id}, {"key", key}, {"name", label.name}, {"length", label.length}, {"width", label.width},
                    {"changed", file.lastModified()}, {"stamp", stamp}, {"password", label.hasPassword()}, {"rows", label.rows.size()}};
        }
        card["favorite"] = m_favorites.contains(key);
        labels << card;
    }
    refreshSets();
    if (refreshDeleted() || labels != m_labels) {
        m_labels = labels;
        emit changed();
    }
}

// The home trash of the desktop, as freedesktop.org describes it.
static QString trashDirectory() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash";
}

QString Library::trashedPath(const QString &id) {
    return trashDirectory() + "/files/" + QString(id).replace('/', '_');
}

bool Library::refreshDeleted() {
    // This runs with every save, and a trash can be large.
    const QDateTime trashChanged = QFileInfo(trashDirectory() + "/info").lastModified();
    if (trashChanged.isValid() && trashChanged == m_trashChanged)
        return false;
    // A second change right after this one can bear the same time.
    m_trashChanged = trashChanged.msecsTo(QDateTime::currentDateTime()) > 1000 ? trashChanged : QDateTime();
    const QString home = QFileInfo(m_directory).canonicalFilePath();
    QVariantList deleted;
    m_cameFrom.clear();
    for (const QFileInfo &note : QDir(trashDirectory() + "/info").entryInfoList({"*.etikett*.trashinfo"}, QDir::Files)) {
        QFile file(note.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        QString path;
        QDateTime when;
        for (const QByteArray &line : file.readAll().split('\n')) {
            if (line.startsWith("Path="))
                path = QUrl::fromPercentEncoding(line.mid(5).trimmed());
            else if (line.startsWith("DeletionDate="))
                when = QDateTime::fromString(QString::fromLatin1(line.mid(13).trimmed()), Qt::ISODate);
        }
        // Only what was a label here: not a set, and not a file from elsewhere.
        if (!path.endsWith(".etikett") || QFileInfo(QFileInfo(path).path()).canonicalFilePath() != home)
            continue;
        const QString id = note.completeBaseName();
        QString error;
        const Label label = Label::fromFile(trashedPath(id), &error);
        if (!error.isEmpty())
            continue;
        m_cameFrom.insert(id, path);
        deleted << QVariantMap{{"id", id}, {"name", label.name}, {"length", label.length}, {"width", label.width},
                               {"changed", when}, {"stamp", when.toMSecsSinceEpoch()}};
    }
    std::stable_sort(deleted.begin(), deleted.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["stamp"].toLongLong() > b.toMap()["stamp"].toLongLong();
    });
    // The trash may have been emptied, or a label put back from there.
    const auto gone = m_removed.removeIf([](const Removed &removed) { return !QFile::exists(removed.inTrash); });
    if (deleted == m_deleted)
        return gone > 0;
    m_deleted = deleted;
    return true;
}

QString Library::setPath(const QString &labelDirectory, const QString &id) {
    return labelDirectory + "/sets/" + QString(id).replace('/', '_') + ".etikett";
}

void Library::refreshSets() {
    QVector<Kept> sets;
    for (const QFileInfo &file : QDir(m_directory + "/sets").entryInfoList({"*.etikett"}, QDir::Files)) {
        const QString id = file.completeBaseName();
        const qint64 stamp = file.lastModified().toMSecsSinceEpoch();
        const auto known = std::find_if(m_sets.cbegin(), m_sets.cend(), [&](const Kept &kept) { return kept.id == id && kept.stamp == stamp; });
        if (known != m_sets.cend()) {
            sets << *known;
            continue;
        }
        QString error;
        const LabelSet set = LabelSet::fromFile(file.filePath(), &error);
        if (error.isEmpty())
            sets << Kept{id, stamp, set};
    }
    std::sort(sets.begin(), sets.end(), [](const Kept &a, const Kept &b) { return a.set.name.localeAwareCompare(b.set.name) < 0; });
    const bool same = std::equal(sets.cbegin(), sets.cend(), m_sets.cbegin(), m_sets.cend(),
                                 [](const Kept &a, const Kept &b) { return a.id == b.id && a.stamp == b.stamp; });
    m_sets = sets;
    if (!same)
        emit templatesChanged();
}

QString Library::addSet(LabelSet set) {
    refreshSets();
    const auto taken = [&](const QString &name) {
        return std::any_of(m_sets.cbegin(), m_sets.cend(), [&](const Kept &kept) { return kept.set.name.compare(name, Qt::CaseInsensitive) == 0; });
    };
    for (const Kept &kept : std::as_const(m_sets))
        if (kept.set.toJson() == set.toJson())
            return kept.id;
    // Two people may both have made a set called Kitchen.
    const QString name = set.name;
    for (int number = 2; taken(set.name); ++number)
        set.name = name + ' ' + QString::number(number);
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(m_directory + "/sets");
    QString error;
    if (!set.saveTo(setPath(m_directory, id), &error)) {
        setError(error);
        return {};
    }
    refreshSets();
    return id;
}

void Library::useFromSet(const QString &set, int index) {
    for (const Kept &kept : std::as_const(m_sets)) {
        if (kept.id != set || index < 0 || index >= kept.set.labels.size())
            continue;
        const Label label = kept.set.labels[index];
        save();
        m_editor->load(label);
        return;
    }
}

bool Library::share(const QStringList &ids, const QString &name, const QUrl &file) {
    save();
    LabelSet set{name.simplified(), {}};
    QString error;
    for (const QString &id : ids) {
        set.labels << Label::fromFile(pathOf(id), &error);
        if (!error.isEmpty())
            break;
    }
    if (error.isEmpty())
        set.saveTo(file.toLocalFile(), &error);
    setError(error);
    return error.isEmpty();
}

void Library::shown() {
    m_arrived.clear();
    emit arrivedChanged();
}

void Library::openLast() {
    const QString last = QSettings().value("lastLabel").toString();
    if (last.isEmpty() || !QFile::exists(pathOf(last)) || !open(last))
        m_editor->newLabel();
}

bool Library::open(const QString &id) {
    save();
    QString error;
    Label label = Label::fromFile(pathOf(id), &error);
    setError(error);
    if (!error.isEmpty())
        return false;
    label.id = id;
    m_editor->load(label);
    QSettings().setValue("lastLabel", id);
    return true;
}

void Library::useTemplate(int index) {
    const auto all = starters();
    if (index < 0 || index >= all.size())
        return;
    save();
    Label label = all[index].label;
    label.tint = m_editor->tint();
    m_editor->load(label);
}

bool Library::importFile(const QUrl &url) {
    save();
    const QString path = url.toLocalFile();
    QString error;
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
        if (const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object(); LabelSet::isSet(json)) {
            const LabelSet set = LabelSet::fromJson(json, &error);
            setError(error);
            if (error.isEmpty())
                m_arrived = addSet(set);
            if (!m_arrived.isEmpty())
                emit arrivedChanged();
            return false;
        }
    }
    const Label label = Label::fromFile(path, &error);
    setError(error);
    return error.isEmpty() && importLabel(label);
}

bool Library::importLabel(Label label) {
    QString error;
    // A copy: the file it came from stays as it is. Opened a second time, it is
    // the copy already made, unless either has changed since.
    label.id.clear();
    refresh();
    for (const QVariant &item : std::as_const(m_labels)) {
        const QString id = item.toMap()["id"].toString();
        Label known = Label::fromFile(pathOf(id), &error);
        known.id.clear();
        if (error.isEmpty() && known.toJson() == label.toJson())
            return open(id);
    }
    m_editor->load(label);
    m_save.start();
    return true;
}

void Library::save() {
    m_save.stop();
    if (!m_editor)
        return;
    const Label &label = m_editor->label();
    const QString path = pathOf(label.id);
    // An empty label is only kept when it once had something on it.
    if (label.elements.isEmpty() && !label.named && !QFile::exists(path))
        return;
    QString error;
    const Label saved = QFile::exists(path) ? Label::fromFile(path, &error) : Label();
    if (saved.toJson() != label.toJson()) {
        label.saveTo(path, &error);
        setError(error);
        QSettings().setValue("lastLabel", label.id);
    }
    refresh();
}

void Library::remove(const QString &id) {
    const bool open = m_editor && m_editor->labelId() == id;
    if (open)
        m_save.stop();
    QString error;
    if (!trash(pathOf(id), Label::fromFile(pathOf(id), &error).name))
        return;
    if (open)
        m_editor->newLabel();
    refresh();
    emit changed();
}

void Library::removeSet(const QString &id) {
    QString error;
    const QString path = setPath(m_directory, id);
    if (!trash(path, LabelSet::fromFile(path, &error).name))
        return;
    refresh();
    emit changed();
}

bool Library::trash(const QString &path, const QString &name) {
    QString inTrash;
    if (!QFile::moveToTrash(path, &inTrash)) {
        setError(tr("Can't move it to the trash"));
        return false;
    }
    m_removed << Removed{inTrash, path, name};
    return true;
}

void Library::restore() {
    if (m_removed.isEmpty())
        return;
    const Removed last = m_removed.takeLast();
    takeBack(last.inTrash, last.path);
    refresh();
    emit changed();
}

bool Library::putBack(const QString &id) {
    const bool back = m_cameFrom.contains(id) && takeBack(trashedPath(id), m_cameFrom[id]);
    refresh();
    return back;
}

bool Library::takeBack(const QString &inTrash, const QString &path) {
    if (!QFile::rename(inTrash, path)) {
        setError(tr("Can't take it back out of the trash"));
        return false;
    }
    // The note the trash keeps about where it came from.
    const QFileInfo gone(inTrash);
    QFile::remove(gone.dir().absolutePath() + "/../info/" + gone.fileName() + ".trashinfo");
    return true;
}

void Library::duplicate(const QString &id) {
    save();
    QString error;
    Label label = Label::fromFile(pathOf(id), &error);
    if (error.isEmpty()) {
        label.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        label.name = tr("%1 copy").arg(label.name.isEmpty() ? tr("Untitled") : label.name);
        label.named = true;
        label.saveTo(pathOf(label.id), &error);
    }
    setError(error);
    refresh();
}

void Library::rename(const QString &id, const QString &name) {
    save();
    const QString path = pathOf(id), wanted = name.simplified();
    QString error;
    Label label = Label::fromFile(path, &error);
    if (error.isEmpty() && label.name != wanted) {
        const QDateTime changed = QFileInfo(path).lastModified();
        if (m_editor && m_editor->labelId() == id) {
            m_editor->setName(wanted);
            save();
        } else {
            label.named = !wanted.isEmpty();
            label.name = wanted;
            label.saveTo(path, &error);
        }
        // Another name is no reason to go to the front. The moment later tells it apart.
        QFile file(path);
        if (error.isEmpty() && file.open(QIODevice::ReadWrite))
            file.setFileTime(changed.addMSecs(1), QFileDevice::FileModificationTime);
    }
    setError(error);
    refresh();
}

void Library::setFavorite(const QString &key, bool favorite) {
    m_favorites.removeAll(key);
    if (favorite)
        m_favorites << key;
    QSettings().setValue("favorites", m_favorites);
    if (key.startsWith("label/"))
        refresh();
    else
        emit templatesChanged();
}

void Library::setByName(bool byName) {
    if (byName == m_byName)
        return;
    m_byName = byName;
    QSettings().setValue("library/byName", byName);
    emit byNameChanged();
}

QVariantList Library::sorted(QVariantList cards) const {
    QCollator order;
    order.setNumericMode(true);
    order.setCaseSensitivity(Qt::CaseInsensitive);
    const auto name = [](const QVariant &card) {
        const QString name = card.toMap()["name"].toString();
        return name.isEmpty() ? tr("Untitled") : name;
    };
    std::stable_sort(cards.begin(), cards.end(), [&](const QVariant &a, const QVariant &b) { return order.compare(name(a), name(b)) < 0; });
    return cards;
}

QVector<Label> Library::labelsOf(const QVariantList &cards) const {
    const auto templates = starters();
    QVector<Label> labels;
    for (const QVariant &item : cards) {
        const QVariantMap card = item.toMap();
        const int index = card["index"].toInt();
        if (card.contains("id")) {
            labels << Label::fromFile(pathOf(card["id"].toString()));
        } else if (card.contains("set")) {
            const auto kept = std::find_if(m_sets.cbegin(), m_sets.cend(), [&](const Kept &one) { return one.id == card["set"].toString(); });
            labels << (kept == m_sets.cend() ? Label() : kept->set.labels.value(index));
        } else {
            labels << templates.value(index).label;
        }
    }
    return labels;
}

QVariantMap Library::byPaper(const QVariantList &cards) {
    // What was changed a moment ago counts too.
    save();
    struct Roll {
        int length, width, paper;
        QVariantList cards;
        int count = 0;
        QStringList problems;
    };
    QVector<Roll> rolls;
    QStringList left;
    const QVector<Label> labels = labelsOf(cards);
    for (int i = 0; i < labels.size(); ++i) {
        const Label &label = labels[i];
        const QString name = cards[i].toMap()["name"].toString();
        const auto about = [&](const QString &problem) { return (name.isEmpty() ? tr("Untitled") : name) + ": " + problem; };
        if (label.blank()) {
            left << about(tr("There is nothing on the label to print"));
            continue;
        }
        // The search for the next gap would feed some 30 cm of it.
        if (label.paper == Label::Continuous) {
            left << about(tr("Can't print on endless paper yet, it has no gap to stop at. Choose another paper"));
            continue;
        }
        auto roll = std::find_if(rolls.begin(), rolls.end(), [&](const Roll &one) {
            return one.length == label.length && one.width == label.width && one.paper == label.paper;
        });
        if (roll == rolls.end())
            roll = rolls.insert(rolls.end(), Roll{label.length, label.width, label.paper, {}, 0, {}});
        roll->cards << cards[i];
        roll->count += label.records();
        const Reach reach = Reach::of(label, m_editor->nudge());
        for (int record = 0; record < label.records(); ++record) {
            const Render::Drawing drawing = Render::draw(label, record, &reach);
            for (const QString &problem : drawing.problems.values() + Render::scan(label, record, drawing.dots).values())
                roll->problems << about(problem);
        }
        roll->problems.removeDuplicates();
    }
    std::stable_sort(rolls.begin(), rolls.end(), [](const Roll &a, const Roll &b) { return a.count > b.count; });
    QVariantList list;
    for (const Roll &roll : std::as_const(rolls))
        list << QVariantMap{{"length", roll.length}, {"width", roll.width}, {"paper", roll.paper},
                            {"cards", roll.cards}, {"count", roll.count}, {"problems", roll.problems}};
    return {{"rolls", list}, {"left", left}};
}

QVariantList Library::pages(const QVariantList &cards) {
    QVariantList pages;
    for (const Label &label : labelsOf(cards)) {
        const Reach reach = Reach::of(label, m_editor->nudge());
        for (int record = 0; record < label.records(); ++record)
            pages << Render::lines(Render::draw(label, record, &reach).dots, label, m_editor->nudge());
    }
    return pages;
}

void Library::setError(const QString &error) {
    // The same trouble twice is said twice.
    if (error == m_error && error.isEmpty())
        return;
    m_error = error;
    emit errorChanged();
}
