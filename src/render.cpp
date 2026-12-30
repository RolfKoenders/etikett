#include "render.h"

#include "codes.h"
#include "symbols.h"

#include <QBuffer>
#include <QCache>
#include <QCoreApplication>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QMutex>
#include <QPainter>
#include <QPainterPath>
#include <QTextLayout>
#include <QTransform>

namespace {

struct Words {
    Q_DECLARE_TR_FUNCTIONS(Render)
};

QImage blank(const QSize &size) {
    QImage image(size, QImage::Format_Grayscale8);
    image.fill(255);
    return image;
}

// Gray to black and white. Thin strokes of small type cover less than half a
// dot, so a little less ink than that already counts.
void threshold(QImage &image, int white = 150) {
    for (int y = 0; y < image.height(); ++y) {
        uchar *row = image.scanLine(y);
        for (int x = 0; x < image.width(); ++x)
            row[x] = row[x] < white ? 0 : 255;
    }
}

// Qt draws letters over 64 pixels from an outline, taken at whatever size the
// font was last used in, by the window for one, and that moves the edges by a
// hair. The same label has to give the same dots every time, so large letters
// are drawn like small ones. Qt reads this once, at the first text it paints.
[[maybe_unused]] const bool kSameDots = qputenv("QT_MAX_CACHED_GLYPH_SIZE", "4000");

struct Line {
    QString text;
    int width;
};

struct Block {
    QVector<Line> lines;
    int width = 0;
    int top = 0;     // from the first baseline up to the highest ink
    int height = 0;  // from there to the lowest ink
    int spacing = 0; // from baseline to baseline
};

// Letters smaller than this, a font of 2 mm, are hard to read.
constexpr int kReadable = 16;

// Without wrapping, every line stays as it was typed, however wide that gets.
Block layOut(const QString &text, const QFont &font, int width, int spacing, bool wrap) {
    Block block;
    const QFontMetrics metrics(font);
    for (const QString &paragraph : text.split('\n')) {
        if (paragraph.isEmpty()) {
            block.lines << Line{{}, 0};
            continue;
        }
        QTextLayout layout(paragraph, font);
        QTextOption option;
        option.setWrapMode(wrap ? QTextOption::WordWrap : QTextOption::NoWrap);
        layout.setTextOption(option);
        layout.beginLayout();
        for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
            line.setLineWidth(width);
            const QString words = paragraph.mid(line.textStart(), line.textLength()).trimmed();
            const int wide = qMax(metrics.horizontalAdvance(words), metrics.boundingRect(words).width());
            block.lines << Line{words, wide};
            block.width = qMax(block.width, wide);
        }
        layout.endLayout();
    }
    block.spacing = qMax(1, qRound(metrics.height() * 0.9 * spacing / 100.0));
    // The height is that of the ink, so a short word fills its box. A line of
    // small letters still gets the height of a capital, or "one" next to "One"
    // would come out larger.
    const QRect first = metrics.tightBoundingRect(block.lines.first().text);
    const QRect last = metrics.tightBoundingRect(block.lines.last().text);
    block.top = qMax(metrics.capHeight(), -first.top());
    block.height = block.top + int(block.lines.size() - 1) * block.spacing + qMax(0, last.bottom() + 1);
    return block;
}

QImage drawText(const ElementMap &e, const QString &text, const QSize &size, QString *problem) {
    QImage tile = blank(size);
    if (text.trimmed().isEmpty())
        return tile;
    QFont font(e["font"].toString().isEmpty() ? QFontDatabase::systemFont(QFontDatabase::GeneralFont).family() : e["font"].toString());
    if (e["font"].toString().isEmpty())
        font.setStyleHint(QFont::SansSerif);
    font.setBold(e["bold"].toBool());
    font.setItalic(e["italic"].toBool());
    font.setHintingPreference(QFont::PreferFullHinting);
    const int spacing = e["spacing"].toInt();
    const auto fits = [&](int pixels, bool wrap) {
        font.setPixelSize(pixels);
        const Block block = layOut(text, font, size.width(), spacing, wrap);
        return block.width <= size.width() && block.height <= size.height();
    };
    const auto largest = [&](bool wrap) {
        int low = 6, high = qMax(7, size.height() * 2);
        while (high - low > 1) {
            const int middle = (low + high) / 2;
            (fits(middle, wrap) ? low : high) = middle;
        }
        return low;
    };
    int pixels = e["size"].toInt();
    bool wrap = true;
    if (e["fit"].toBool()) {
        // Lines someone typed win over larger letters, while they can be read.
        if (text.contains('\n')) {
            pixels = largest(false);
            wrap = pixels < kReadable;
        }
        if (wrap)
            pixels = largest(true);
    }
    if (!fits(pixels, wrap) && problem)
        *problem = Words::tr("The text doesn't fit in its box");
    font.setPixelSize(pixels);
    const Block block = layOut(text, font, size.width(), spacing, wrap);

    QPainter painter(&tile);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.setFont(font);
    painter.setPen(Qt::black);
    const int free = size.height() - block.height;
    const int valign = e["valign"].toInt();
    int y = block.top + (valign == 0 ? 0 : valign == 1 ? free / 2 : free);
    const QFontMetrics metrics(font);
    for (const Line &line : block.lines) {
        const int align = e["align"].toInt();
        const int room = size.width() - line.width;
        const int x = align == 0 ? 0 : align == 1 ? room / 2 : room;
        // Some letters start left of where they are put; keep them in the box.
        painter.drawText(x + qMax(0, -metrics.boundingRect(line.text).left()), y, line.text);
        y += block.spacing;
    }
    painter.end();
    // Hot dots spread a little, which closes the eyes of small bold letters.
    threshold(tile, font.bold() ? 112 : 150);
    return tile;
}

QImage drawCode(const ElementMap &e, const QString &text, const QSize &size, QString *problem) {
    QImage tile = blank(size);
    const Code code = Code::make(e["format"].toString(), text, e["level"].toString());
    if (!code.problem.isEmpty()) {
        if (problem)
            *problem = code.problem;
        return tile;
    }
    // Every module takes the same whole number of dots, or scanners misread it.
    const int across = code.modules.width(), down = code.modules.height();
    const int scale = code.linear ? size.width() / across : qMin(size.width() / across, size.height() / down);
    if (scale < 1) {
        if (problem)
            *problem = Words::tr("Too much for a code this small: make it larger or shorten the content");
        return tile;
    }
    // One dot is an eighth of a millimeter, and the ink spreads.
    if (scale == 1 && problem)
        *problem = Words::tr("Too fine for most phones to scan: make it larger or shorten the content");
    QPainter painter(&tile);
    int height = scale * down;
    if (code.linear) {
        height = size.height();
        if (e["caption"].toBool() && size.height() >= 28) {
            QFont font(QFontDatabase::systemFont(QFontDatabase::FixedFont));
            font.setPixelSize(qBound(12, size.height() / 5, 18));
            font.setHintingPreference(QFont::PreferFullHinting);
            QFontMetrics metrics(font);
            while (metrics.horizontalAdvance(code.text) > size.width() && font.pixelSize() > 8) {
                font.setPixelSize(font.pixelSize() - 1);
                metrics = QFontMetrics(font);
            }
            height -= metrics.capHeight() + metrics.descent() + 2;
            painter.setFont(font);
            painter.setPen(Qt::black);
            painter.drawText((size.width() - metrics.horizontalAdvance(code.text)) / 2, size.height() - metrics.descent(), code.text);
        }
    }
    const int left = (size.width() - across * scale) / 2;
    const int top = code.linear ? 0 : (size.height() - down * scale) / 2;
    for (int y = 0; y < down; ++y)
        for (int x = 0; x < across; ++x)
            if (code.modules.constScanLine(y)[x] < 128)
                painter.fillRect(left + x * scale, top + y * scale, scale, code.linear ? height : scale, Qt::black);
    painter.end();
    threshold(tile);
    return tile;
}

// Spreads what each dot is off by over the ones that follow.
void diffuse(QImage &image, bool atkinson) {
    const int w = image.width(), h = image.height();
    QVector<float> gray(w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            gray[y * w + x] = image.constScanLine(y)[x];
    const auto add = [&](int x, int y, float error) {
        if (x >= 0 && x < w && y < h)
            gray[y * w + x] += error;
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const float old = gray[y * w + x];
            const float now = old < 128 ? 0 : 255;
            image.scanLine(y)[x] = uchar(now);
            const float error = old - now;
            if (atkinson) {
                for (const QPoint &p : {QPoint(1, 0), QPoint(2, 0), QPoint(-1, 1), QPoint(0, 1), QPoint(1, 1), QPoint(0, 2)})
                    add(x + p.x(), y + p.y(), error / 8);
            } else {
                add(x + 1, y, error * 7 / 16);
                add(x - 1, y + 1, error * 3 / 16);
                add(x, y + 1, error * 5 / 16);
                add(x + 1, y + 1, error / 16);
            }
        }
    }
}

void pattern(QImage &image) {
    static const int bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            image.scanLine(y)[x] = image.scanLine(y)[x] < bayer[y % 4][x % 4] * 16 + 8 ? 0 : 255;
}

QImage drawImage(const ElementMap &e, const QSize &size, QString *problem) {
    QImage tile = blank(size);
    const QImage source = Render::unpackImage(e["data"].toString());
    if (source.isNull()) {
        if (problem)
            *problem = Words::tr("The picture can't be read");
        return tile;
    }
    const QImage scaled = source.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    {
        QPainter painter(&tile);
        painter.drawImage((size.width() - scaled.width()) / 2, (size.height() - scaled.height()) / 2, scaled);
    }
    int extremes = 0;
    const int tone = e["tone"].toInt() * 255 / 200;
    for (int y = 0; y < size.height(); ++y) {
        uchar *row = tile.scanLine(y);
        for (int x = 0; x < size.width(); ++x) {
            if (row[x] < 48 || row[x] > 207)
                ++extremes;
            // Paper stays white, however dark the rest gets.
            if (row[x] < 250)
                row[x] = uchar(qBound(0, row[x] - tone, 255));
        }
    }
    QString mode = e["mode"].toString();
    if (mode == "auto")
        mode = extremes > size.width() * size.height() * 85 / 100 ? "drawing" : "photo";
    if (mode == "photo" || mode == "atkinson")
        diffuse(tile, mode == "atkinson");
    else if (mode == "pattern")
        pattern(tile);
    else
        threshold(tile, 140);
    return tile;
}

QImage drawShape(const ElementMap &e, const QSize &size) {
    QImage tile = blank(size);
    const int w = size.width(), h = size.height();
    const QString form = e["form"].toString();
    const int thickness = qMin(e["thickness"].toInt(), qMin(w, h));
    QPainter painter(&tile);
    if (form == "line") {
        // Along the longer side, in the middle of the other.
        if (w >= h)
            painter.fillRect(0, (h - thickness) / 2, w, thickness, Qt::black);
        else
            painter.fillRect((w - thickness) / 2, 0, thickness, h, Qt::black);
        return tile;
    }
    painter.setRenderHint(QPainter::Antialiasing);
    const auto outline = [&](int inset) {
        const QRectF box(inset, inset, w - inset * 2, h - inset * 2);
        QPainterPath path;
        if (box.width() <= 0 || box.height() <= 0)
            return path;
        const double corner = form == "rounded" ? qMax(0, qMin(e["corner"].toInt(), qMin(w, h) / 2) - inset) : 0;
        if (form == "ellipse")
            path.addEllipse(box);
        else
            path.addRoundedRect(box, corner, corner);
        return path;
    };
    painter.fillPath(outline(0), Qt::black);
    if (!e["filled"].toBool())
        painter.fillPath(outline(thickness), Qt::white);
    painter.end();
    threshold(tile, 128);
    return tile;
}

QImage drawSymbol(const ElementMap &e, const QSize &size, QString *problem) {
    QImage tile = blank(size);
    const QString name = e["symbol"].toString();
    if (!Symbols::has(name)) {
        if (problem)
            *problem = Words::tr("Unknown symbol");
        return tile;
    }
    QPainter painter(&tile);
    painter.drawImage(0, 0, Symbols::image(name, size, Qt::black, e["stroke"].toInt() / 10.0));
    painter.end();
    threshold(tile, 128);
    return tile;
}

} // namespace

QImage Render::element(const Label &label, const ElementMap &e, int record, QString *problem) {
    const int turns = e["turns"].toInt();
    QSize size = Element::box(e).size();
    if (turns % 2)
        size.transpose();
    const QString type = e["type"].toString();
    QImage tile;
    if (type == "text")
        tile = drawText(e, label.expand(e["text"].toString(), record), size, problem);
    else if (type == "code")
        tile = drawCode(e, label.expand(e["text"].toString(), record), size, problem);
    else if (type == "image")
        tile = drawImage(e, size, problem);
    else if (type == "symbol")
        tile = drawSymbol(e, size, problem);
    else
        tile = drawShape(e, size);
    if (turns)
        tile = tile.transformed(QTransform().rotate(turns * 90)).convertToFormat(QImage::Format_Grayscale8);
    if (e["invert"].toBool())
        tile.invertPixels();
    return tile;
}

Render::Drawing Render::draw(const Label &label, int record, const Reach *reach) {
    Drawing drawing;
    drawing.dots = blank({label.dotsX(), label.dotsY()});
    const QRect paper = drawing.dots.rect();
    const QRect limit = reach ? reach->printable : paper;
    for (const ElementMap &e : label.elements) {
        QString problem;
        const QImage tile = element(label, e, record, &problem);
        const QRect box = Element::box(e);
        const bool covers = e["invert"].toBool();
        bool lost = false;
        for (int y = 0; y < tile.height(); ++y) {
            const uchar *from = tile.constScanLine(y);
            const int atY = box.y() + y;
            for (int x = 0; x < tile.width(); ++x) {
                const bool black = from[x] == 0;
                const int atX = box.x() + x;
                if (!limit.contains(atX, atY)) {
                    lost = lost || black;
                    continue;
                }
                // An inverted element is a black plate that hides what is below.
                if (black)
                    drawing.dots.scanLine(atY)[atX] = 0;
                else if (covers)
                    drawing.dots.scanLine(atY)[atX] = 255;
            }
        }
        if (problem.isEmpty() && lost)
            problem = Words::tr("The printer can't reach all of it: move it inside the dashed line");
        if (!problem.isEmpty())
            drawing.problems.insert(e["id"].toInt(), problem);
    }
    return drawing;
}

QHash<int, QString> Render::scan(const Label &label, int record, const QImage &dots) {
    QHash<int, QString> problems;
    QStringList found;
    bool looked = false;
    for (const ElementMap &e : label.elements) {
        if (e["type"].toString() != "code")
            continue;
        const Code code = Code::make(e["format"].toString(), label.expand(e["text"].toString(), record), e["level"].toString());
        if (!code.problem.isEmpty())
            continue;
        if (!looked) {
            found = Code::read(dots);
            looked = true;
        }
        // UPC-A also reads as an EAN-13 with a zero in front.
        const bool ok = std::any_of(found.begin(), found.end(), [&](const QString &text) {
            return text == code.text || (code.linear && text == "0" + code.text);
        });
        if (!ok)
            problems.insert(e["id"].toInt(), Words::tr("A scanner can't read this: give it more room or less content"));
    }
    return problems;
}

QByteArray Render::lines(const QImage &dots, const Label &label, const QPoint &nudge) {
    const QRect paper = dots.rect();
    const Reach reach = Reach::of(label, nudge);
    const int left = reach.head.x(), top = reach.head.y();
    const int count = qMax(1, reach.printable.right() + 1 - left);
    QByteArray data(count * kHeadDots / 8, '\0');
    for (int line = 0; line < count; ++line) {
        for (int bit = 0; bit < kHeadDots; ++bit) {
            const QPoint at(left + line, top + kHeadDots - 1 - bit);
            if (paper.contains(at) && dots.constScanLine(at.y())[at.x()] == 0)
                data[line * kHeadDots / 8 + bit / 8] = char(uchar(data[line * kHeadDots / 8 + bit / 8]) | (0x80 >> (bit % 8)));
        }
    }
    return data;
}

QString Render::packImage(const QImage &image) {
    if (image.isNull())
        return {};
    // A label is a few hundred dots long, so more than this only fills the file.
    const QImage small = image.width() > 800 || image.height() > 800
                             ? image.scaled(800, 800, Qt::KeepAspectRatio, Qt::SmoothTransformation) : image;
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    small.save(&buffer, "PNG");
    return QString::fromLatin1(bytes.toBase64());
}

QImage Render::unpackImage(const QString &data) {
    // Kept, because a drag draws the label for every step of the mouse.
    // The library draws its thumbnails on threads of their own.
    static QCache<QString, QImage> cache(16);
    static QMutex mutex;
    const QMutexLocker lock(&mutex);
    if (const QImage *known = cache.object(data))
        return *known;
    const QImage image = QImage::fromData(QByteArray::fromBase64(data.toLatin1()));
    cache.insert(data, new QImage(image));
    return image;
}

QColor Render::tint(const QString &name) {
    static const QHash<QString, QColor> tints{{"white", "#fbfaf7"}, {"clear", "#dfe5e6"}, {"yellow", "#ffe680"},
                                              {"pink", "#ffc9d6"}, {"blue", "#bfe0f7"}, {"green", "#c9ebc4"}};
    return tints.value(name, tints["white"]);
}
