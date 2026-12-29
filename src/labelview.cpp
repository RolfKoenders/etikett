#include "labelview.h"

#include "library.h"
#include "symbols.h"

#include <QPainter>
#include <QPainterPath>

namespace {

const QColor kInk("#17161a");

// The dots as ink on nothing, to lay over any paper.
QImage inked(const QImage &dots) {
    QImage ink(dots.size(), QImage::Format_ARGB32_Premultiplied);
    ink.fill(Qt::transparent);
    for (int y = 0; y < dots.height(); ++y) {
        const uchar *from = dots.constScanLine(y);
        auto *to = reinterpret_cast<QRgb *>(ink.scanLine(y));
        for (int x = 0; x < dots.width(); ++x)
            if (from[x] == 0)
                to[x] = kInk.rgb();
    }
    return ink;
}

} // namespace

LabelView::LabelView(QQuickItem *parent) : QQuickPaintedItem(parent) {
    setAntialiasing(true);
}

void LabelView::setEditor(Editor *editor) {
    if (editor == m_editor)
        return;
    if (m_editor)
        m_editor->disconnect(this);
    m_editor = editor;
    if (m_editor)
        connect(m_editor, &Editor::drawn, this, [this] { update(); });
    update();
    emit editorChanged();
}

void LabelView::setGrid(bool grid) {
    if (grid == m_grid)
        return;
    m_grid = grid;
    update();
    emit gridChanged();
}

void LabelView::setCorner(double corner) {
    m_corner = corner;
    update();
    emit gridChanged();
}

void LabelView::paint(QPainter *painter) {
    if (!m_editor || m_editor->dots().isNull())
        return;
    const QRectF all(0, 0, width(), height());
    const QImage &dots = m_editor->dots();
    const double dot = width() / dots.width();
    painter->setRenderHint(QPainter::Antialiasing);
    QPainterPath paper;
    paper.addRoundedRect(all, m_corner * dot, m_corner * dot);
    painter->fillPath(paper, m_editor->paperColor());
    painter->setClipPath(paper);
    // Whole dots, or a soft picture when there is less than a pixel for each.
    painter->setRenderHint(QPainter::SmoothPixmapTransform, dot < 1);
    const QImage ink = inked(dots);
    painter->drawImage(all, dot < 1 ? ink.scaled(qRound(width()), qRound(height()), Qt::IgnoreAspectRatio, Qt::SmoothTransformation) : ink);
    if (m_grid && dot >= 3) {
        QColor line = kInk;
        for (int x = 1; x < dots.width(); ++x) {
            line.setAlphaF(x % kDotsPerMm == 0 ? 0.22f : 0.07f);
            painter->fillRect(QRectF(x * dot, 0, 1, height()), line);
        }
        for (int y = 1; y < dots.height(); ++y) {
            line.setAlphaF(y % kDotsPerMm == 0 ? 0.22f : 0.07f);
            painter->fillRect(QRectF(0, y * dot, width(), 1), line);
        }
    }
}

EtikettImages::EtikettImages(const QString &labelDirectory)
    : QQuickImageProvider(QQuickImageProvider::Image), m_directory(labelDirectory) {}

QImage EtikettImages::picture(const Label &label, int scale) {
    const Reach reach = Reach::of(label);
    const QImage dots = Render::draw(label, 0, &reach).dots;
    QImage picture(dots.size() * scale, QImage::Format_ARGB32_Premultiplied);
    picture.fill(Qt::transparent);
    QPainter painter(&picture);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath paper;
    paper.addRoundedRect(QRectF(picture.rect()), 10 * scale, 10 * scale);
    painter.fillPath(paper, Render::tint(label.tint));
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    painter.drawImage(picture.rect(), inked(dots));
    return picture;
}

QImage EtikettImages::requestImage(const QString &id, QSize *size, const QSize &requestedSize) {
    const QStringList parts = id.section('?', 0, 0).split('/');
    QImage image;
    if (parts.value(0) == "symbol") {
        const QSize wanted = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : QSize(48, 48);
        image = Symbols::image(parts.value(1), wanted, QColor('#' + parts.value(2)), 1.75);
    } else if (parts.value(0) == "template") {
        const auto all = Library::starters();
        const int index = parts.value(1).toInt();
        if (index >= 0 && index < all.size())
            image = picture(all[index].label, 2);
    } else if (parts.value(0) == "set") {
        QString error;
        const LabelSet set = LabelSet::fromFile(Library::setPath(m_directory, parts.value(1)), &error);
        const int index = parts.value(2).toInt();
        if (index >= 0 && index < set.labels.size())
            image = picture(set.labels[index], 2);
    } else if (parts.value(0) == "label") {
        image = picture(Label::fromFile(m_directory + '/' + parts.value(1) + ".etikett"), 2);
    } else if (parts.value(0) == "deleted") {
        image = picture(Label::fromFile(Library::trashedPath(parts.value(1))), 2);
    }
    if (size)
        *size = image.size();
    return image;
}
