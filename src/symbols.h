#pragma once

#include <QImage>
#include <QStringList>

// Lucide's icons, for labels and for Etikett's own buttons.
namespace Symbols {
bool has(const QString &name);
// The names whose name or words match, best first. The words are English, and
// those of the language when i18n/symbols has them. An empty search gives the
// ones people put on labels, then all others.
QStringList search(const QString &text, const QString &language = {});
// The most useful ones by what they are for, under a name in the user\'s language.
QVector<QPair<QString, QStringList>> groups();
QByteArray svg(const QString &name, const QString &color, double stroke);
QImage image(const QString &name, const QSize &size, const QColor &color, double stroke = 2);
} // namespace Symbols
