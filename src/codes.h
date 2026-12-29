#pragma once

#include <QCoreApplication>
#include <QImage>
#include <QString>
#include <QStringList>

// QR and other matrix codes, and barcodes, as modules: one pixel each.
struct Code {
    Q_DECLARE_TR_FUNCTIONS(Code)

public:
    QImage modules; // Grayscale8, black is 0. One row for a barcode.
    bool linear = false;
    QString text; // what it holds, with the check digit the format adds
    QString problem;

    static Code make(const QString &format, const QString &text, const QString &level);
    static bool isLinear(const QString &format);
    // Everything a scanner reads in a black and white picture.
    static QStringList read(const QImage &image);
};
