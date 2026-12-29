#pragma once

#include "label.h"

#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantList>

class Editor;

// Every label ever made, one file each in ~/.local/share/etikett/labels. They are
// saved by themselves, so there is no save button and nothing to lose.
class Library : public QObject {
    Q_OBJECT
    // Newest first: id, name, length, width, changed (a date), stamp.
    Q_PROPERTY(QVariantList labels READ labels NOTIFY changed)
    // Starting points: index, group, name, length, width.
    Q_PROPERTY(QVariantList templates READ templates NOTIFY templatesChanged)
    Q_PROPERTY(bool canRestore READ canRestore NOTIFY changed)
    // The name of what restore() brings back.
    Q_PROPERTY(QString removedName READ removedName NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit Library(Editor *editor, const QString &directory = {}, QObject *parent = nullptr);
    ~Library() override;

    QVariantList labels() const { return m_labels; }
    QVariantList templates() const;
    bool canRestore() const { return !m_removed.isEmpty(); }
    QString removedName() const { return m_removed.isEmpty() ? QString() : m_removed.last().name; }
    QString error() const { return m_error; }

    static QString defaultDirectory();
    struct Starter {
        QString group;
        QString name;
        Label label;
    };
    static QVector<Starter> starters();
    QString pathOf(const QString &id) const;
    // By id, or by name whatever its case.
    QString find(const QString &idOrName) const;

    Q_INVOKABLE void refresh();
    // Opens the label from last time, or an empty one.
    void openLast();
    Q_INVOKABLE bool open(const QString &id);
    Q_INVOKABLE void useTemplate(int index);
    Q_INVOKABLE bool importLabel(const QUrl &file);
    Q_INVOKABLE void duplicate(const QString &id);
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void restore();
    Q_INVOKABLE void save();
    void retranslate() { emit templatesChanged(); }

signals:
    void changed();
    void templatesChanged();
    void errorChanged();

private:
    void setError(const QString &error);

    Editor *m_editor;
    QString m_directory;
    QVariantList m_labels;
    QTimer m_save;
    QString m_error;
    struct Removed {
        QString inTrash;
        QString path;
        QString name;
    };
    QVector<Removed> m_removed;
};
