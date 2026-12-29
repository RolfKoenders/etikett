#pragma once

#include "editor.h"

#include <QQuickImageProvider>
#include <QQuickPaintedItem>

// The label on screen: its paper, and every dot the printer will burn.
class LabelView : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(Editor *editor READ editor WRITE setEditor NOTIFY editorChanged)
    Q_PROPERTY(bool grid READ grid WRITE setGrid NOTIFY gridChanged)
    // Of the paper's corners, in dots.
    Q_PROPERTY(double corner READ corner WRITE setCorner NOTIFY gridChanged)

public:
    explicit LabelView(QQuickItem *parent = nullptr);

    Editor *editor() const { return m_editor; }
    void setEditor(Editor *editor);
    bool grid() const { return m_grid; }
    void setGrid(bool grid);
    double corner() const { return m_corner; }
    void setCorner(double corner);

    void paint(QPainter *painter) override;

signals:
    void editorChanged();
    void gridChanged();

private:
    Editor *m_editor = nullptr;
    bool m_grid = false;
    double m_corner = 10;
};

// Pictures for the window: image://etikett/label/<id>?<stamp>, and deleted/<id>?<stamp>,
// image://etikett/template/<index>?<language>, image://etikett/symbol/<name>/<color>.
class EtikettImages : public QQuickImageProvider {
public:
    explicit EtikettImages(const QString &labelDirectory);
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

    static QImage picture(const Label &label, int scale);

private:
    QString m_directory;
};
