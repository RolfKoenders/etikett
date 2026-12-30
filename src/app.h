#pragma once

#include "editor.h"
#include "filepicker.h"
#include "library.h"
#include "printer.h"

#include <QObject>

class QQmlEngine;

// The parts of Etikett and how they hang together, for the window and its tests.
class App : public QObject {
    Q_OBJECT

public:
    App(Link *link, FilePicker *picker, const QString &labelDirectory = {}, double printerPace = 1);

    // Hands everything to QML: editor, printer, library, files and etikett.
    void expose(QQmlEngine *engine);

    // name and symbols of each, with those used before in front.
    Q_INVOKABLE QVariantList symbolGroups() const;
    Q_INVOKABLE void symbolUsed(const QString &name);
    Q_INVOKABLE QStringList symbols(const QString &search, const QString &language) const;
    Q_INVOKABLE QStringList fonts() const;
    // The text a phone joins a network with.
    Q_INVOKABLE QString wifiCode(const QString &network, const QString &password, bool hidden) const;
    // Small choices of the window that last, such as the grid.
    Q_INVOKABLE QVariant remembered(const QString &key, const QVariant &otherwise) const;
    Q_INVOKABLE void remember(const QString &key, const QVariant &value);

    Editor editor;
    Printer printer;
    Library library;

private:
    FilePicker *m_picker;
    QString m_labelDirectory;
};
