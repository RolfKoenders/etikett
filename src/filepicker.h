#pragma once

#include <QObject>
#include <QUrl>

// Asks for a file. Abstract, so tests can answer without a dialog.
class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}

    // kind: "picture", "label", "table" or, to save, "png" or "label".
    // `purpose` comes back with the answer.
    Q_INVOKABLE virtual void open(const QString &kind, const QString &purpose) = 0;
    Q_INVOKABLE virtual void save(const QString &kind, const QString &purpose, const QString &suggestedName) = 0;

signals:
    void picked(const QString &purpose, const QUrl &url);
    void failed(const QString &message);
};
