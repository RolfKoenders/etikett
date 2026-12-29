#include "library.h"

#include "editor.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

Library::Library(Editor *editor, const QString &directory, QObject *parent)
    : QObject(parent), m_editor(editor), m_directory(directory.isEmpty() ? defaultDirectory() : directory) {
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
        if (known.value(id)["stamp"].toLongLong() == stamp) {
            labels << known[id];
            continue;
        }
        QString error;
        const Label label = Label::fromFile(file.filePath(), &error);
        if (error.isEmpty())
            labels << QVariantMap{{"id", id}, {"name", label.name}, {"length", label.length}, {"width", label.width},
                                  {"changed", file.lastModified()}, {"stamp", stamp}};
    }
    if (labels != m_labels) {
        m_labels = labels;
        emit changed();
    }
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

bool Library::importLabel(const QUrl &file) {
    save();
    QString error;
    Label label = Label::fromFile(file.toLocalFile(), &error);
    setError(error);
    if (!error.isEmpty())
        return false;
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
    const QString path = pathOf(id);
    QString inTrash, error;
    const QString name = Label::fromFile(path, &error).name;
    if (!QFile::moveToTrash(path, &inTrash)) {
        setError(tr("Can't move the label to the trash"));
        return;
    }
    m_removed << Removed{inTrash, path, name};
    if (open)
        m_editor->newLabel();
    refresh();
    emit changed();
}

void Library::restore() {
    if (m_removed.isEmpty())
        return;
    const Removed last = m_removed.takeLast();
    if (!QFile::rename(last.inTrash, last.path))
        setError(tr("Can't take the label back out of the trash"));
    // The note the trash keeps about where it came from.
    const QFileInfo gone(last.inTrash);
    QFile::remove(gone.dir().absolutePath() + "/../info/" + gone.fileName() + ".trashinfo");
    refresh();
    emit changed();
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

void Library::setError(const QString &error) {
    // The same trouble twice is said twice.
    if (error == m_error && error.isEmpty())
        return;
    m_error = error;
    emit errorChanged();
}
