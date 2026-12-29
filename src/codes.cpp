#include "codes.h"

#include <QMap>
#include <ZXing/CreateBarcode.h>
#include <ZXing/ReadBarcode.h>
#include <ZXing/WriteBarcode.h>

bool Code::isLinear(const QString &format) {
    return !QStringList{"QRCode", "DataMatrix", "Aztec", "PDF417"}.contains(format);
}

Code Code::make(const QString &format, const QString &text, const QString &level) {
    Code code;
    code.linear = isLinear(format);
    if (text.isEmpty()) {
        code.problem = tr("The code is empty");
        return code;
    }
    // The library fills a short number up with zeros, which is another product.
    static const QMap<QString, int> lengths{{"EAN13", 13}, {"EAN8", 8}, {"UPCA", 12}};
    const int digits = lengths.value(format, 0);
    try {
        if (digits && text.trimmed().size() != digits && text.trimmed().size() != digits - 1)
            throw std::invalid_argument("length");
        std::string options;
        if (format == "QRCode")
            options = "ecLevel=" + level.toStdString();
        else if (format == "DataMatrix")
            options = "forceSquare";
        const auto barcode = ZXing::CreateBarcodeFromText(
            text.toStdString(),
            ZXing::CreatorOptions(ZXing::BarcodeFormatFromString(format.toStdString()), options));
        const auto image = ZXing::WriteBarcodeToImage(barcode, ZXing::WriterOptions().scale(1).addQuietZones(false).addHRT(false));
        if (!barcode.isValid() || image.width() < 1)
            throw std::runtime_error("empty");
        code.text = QString::fromStdString(barcode.text());
        QImage modules(image.data(), image.width(), image.height(), image.rowStride(), QImage::Format_Grayscale8);
        // A barcode's bars all run its whole height; its middle row has them.
        code.modules = code.linear ? modules.copy(0, image.height() / 2, image.width(), 1) : modules.copy();
    } catch (const std::exception &) {
        if (format == "EAN13")
            code.problem = tr("EAN-13 takes 12 or 13 digits, the last one a check digit");
        else if (format == "EAN8")
            code.problem = tr("EAN-8 takes 7 or 8 digits, the last one a check digit");
        else if (format == "UPCA")
            code.problem = tr("UPC-A takes 11 or 12 digits, the last one a check digit");
        else if (format == "ITF")
            code.problem = tr("ITF takes digits only");
        else if (format == "Code39")
            code.problem = tr("Code 39 takes capitals, digits and - . $ / + % only");
        else
            code.problem = tr("This can't be put in this kind of code");
    }
    return code;
}

QStringList Code::read(const QImage &image) {
    // Room around it and three pixels a dot, as a phone would see it.
    const int margin = 24;
    QImage page(image.width() + margin * 2, image.height() + margin * 2, QImage::Format_Grayscale8);
    page.fill(255);
    const QImage gray = image.convertToFormat(QImage::Format_Grayscale8);
    for (int y = 0; y < gray.height(); ++y)
        memcpy(page.scanLine(y + margin) + margin, gray.constScanLine(y), size_t(gray.width()));
    page = page.scaled(page.size() * 3);
    QStringList found;
    try {
        const auto view = ZXing::ImageView(page.constBits(), page.width(), page.height(), ZXing::ImageFormat::Lum, int(page.bytesPerLine()));
        for (const auto &barcode : ZXing::ReadBarcodes(view))
            found << QString::fromStdString(barcode.text());
    } catch (const std::exception &) {
    }
    return found;
}
