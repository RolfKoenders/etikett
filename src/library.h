#pragma once

#include "label.h"

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantList>

class Editor;

// Every label ever made, one file each in ~/.local/share/etikett/labels. They are
// saved by themselves, so there is no save button and nothing to lose.
class Library : public QObject {
    Q_OBJECT
    // Newest first: id, name, length, width, changed (a date), stamp, key and
    // favorite, and what to know before sharing it: password (whether it has
    // one), rows.
    Q_PROPERTY(QVariantList labels READ labels NOTIFY changed)
    // Starting points: index, group, name, length, width, key, favorite, and for
    // those from a set that was added, set (its id) and stamp.
    Q_PROPERTY(QVariantList templates READ templates NOTIFY templatesChanged)
    // The set that was added last, until it has been shown.
    Q_PROPERTY(QString arrived READ arrived NOTIFY arrivedChanged)
    // Labels in the desktop's trash, the last one first: id (the file's name in
    // there), name, length, width, changed (when it was deleted), stamp.
    Q_PROPERTY(QVariantList deleted READ deleted NOTIFY changed)
    Q_PROPERTY(bool canRestore READ canRestore NOTIFY changed)
    // The name of what restore() brings back.
    Q_PROPERTY(QString removedName READ removedName NOTIFY changed)
    // The order that was chosen, by name or else by date.
    Q_PROPERTY(bool byName READ byName WRITE setByName NOTIFY byNameChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit Library(Editor *editor, const QString &directory = {}, QObject *parent = nullptr);
    ~Library() override;

    QVariantList labels() const { return m_labels; }
    QVariantList templates() const;
    QString arrived() const { return m_arrived; }
    QVariantList deleted() const { return m_deleted; }
    bool canRestore() const { return !m_removed.isEmpty(); }
    QString removedName() const { return m_removed.isEmpty() ? QString() : m_removed.last().name; }
    bool byName() const { return m_byName; }
    void setByName(bool byName);
    QString error() const { return m_error; }

    static QString defaultDirectory();
    static QString trashedPath(const QString &id);
    struct Starter {
        QString group;
        QString name;
        Label label;
    };
    static QVector<Starter> starters(bool translated = true);
    // Sets of labels made by others. Each is a file of its own.
    struct Kept {
        QString id;
        qint64 stamp;
        LabelSet set;
    };
    const QVector<Kept> &sets() const { return m_sets; }
    static QString setPath(const QString &labelDirectory, const QString &id);
    // The id it got, or of the same one that was there. Empty when it can't be saved.
    QString addSet(LabelSet set);
    QString pathOf(const QString &id) const;
    // By id, or by name whatever its case.
    QString find(const QString &idOrName) const;

    Q_INVOKABLE void refresh();
    // Opens the label from last time, or an empty one.
    void openLast();
    Q_INVOKABLE bool open(const QString &id);
    Q_INVOKABLE void useTemplate(int index);
    Q_INVOKABLE void useFromSet(const QString &set, int index);
    // A label opens, for which it returns true. A set goes into the library.
    Q_INVOKABLE bool importFile(const QUrl &file);
    Q_INVOKABLE void shown();
    Q_INVOKABLE bool share(const QStringList &ids, const QString &name, const QUrl &file);
    Q_INVOKABLE void duplicate(const QString &id);
    // Without a name it is called after what is on it again. It keeps its place by date.
    Q_INVOKABLE void rename(const QString &id, const QString &name);
    // By the key of a label or a template.
    Q_INVOKABLE void setFavorite(const QString &key, bool favorite);
    // The same cards by name, with 2 before 10.
    Q_INVOKABLE QVariantList sorted(QVariantList cards) const;
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void removeSet(const QString &id);
    // The last one deleted since the app opened.
    Q_INVOKABLE void restore();
    // Any of those in the trash.
    Q_INVOKABLE bool putBack(const QString &id);
    Q_INVOKABLE void save();
    // Cards are items of labels and templates. "rolls": those that need the same
    // paper together, the most labels first, each with length, width, paper,
    // cards, count (a batch is as many as it prints) and problems. "left": why
    // any others can't be printed.
    Q_INVOKABLE QVariantMap byPaper(const QVariantList &cards);
    // The head's lines for all of them, batches whole.
    Q_INVOKABLE QVariantList pages(const QVariantList &cards);
    void retranslate() { emit templatesChanged(); }

signals:
    void changed();
    void templatesChanged();
    void errorChanged();
    void arrivedChanged();
    void byNameChanged();

private:
    void setError(const QString &error);
    bool importLabel(Label label);
    bool trash(const QString &path, const QString &name);
    void refreshSets();
    // One for each card. A card that is gone gives an empty label.
    QVector<Label> labelsOf(const QVariantList &cards) const;
    bool refreshDeleted();
    bool takeBack(const QString &inTrash, const QString &path);

    Editor *m_editor;
    QString m_directory;
    QVariantList m_labels;
    QVector<Kept> m_sets;
    QString m_arrived;
    QStringList m_favorites;
    bool m_byName;
    QTimer m_save;
    QString m_error;
    struct Removed {
        QString inTrash;
        QString path;
        QString name;
    };
    QVector<Removed> m_removed;
    QVariantList m_deleted;
    QHash<QString, QString> m_cameFrom;
    QDateTime m_trashChanged;
};
