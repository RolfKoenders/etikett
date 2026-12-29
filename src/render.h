#pragma once

#include "label.h"

#include <QHash>
#include <QImage>

// Draws labels in the printer's own dots. The window, the exports and the
// printer all use the picture made here, so what is on screen is what prints.
namespace Render {

struct Drawing {
    QImage dots;                // Grayscale8, 0 where the head burns and 255 elsewhere
    QHash<int, QString> problems; // element id: what is wrong with it
};

// The whole paper. With a reach, what lies outside of it is left white, as the
// head can't get there, and elements that lose dots get a problem.
Drawing draw(const Label &label, int record = 0, const Reach *reach = nullptr);

// One element in a tile of its box's size.
QImage element(const Label &label, const ElementMap &element, int record, QString *problem = nullptr);

// What each code on the drawing should read as, and which ones a scanner
// doesn't find: element id to problem.
QHash<int, QString> scan(const Label &label, int record, const QImage &dots);

// The lines for the head, 12 bytes each, first the one at the label's left
// edge. A line's first bit is the lowest dot of the label.
QByteArray lines(const QImage &dots, const Label &label, const QPoint &nudge = {});

// A picture file as an element keeps it: PNG in base64, no larger than useful.
QString packImage(const QImage &image);
QImage unpackImage(const QString &data);

QColor tint(const QString &name);

} // namespace Render
