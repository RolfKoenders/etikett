#include "symbols.h"

#include <QColor>
#include <QCoreApplication>
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QPainter>
#include <QSvgRenderer>

namespace {

struct Words {
    Q_DECLARE_TR_FUNCTIONS(Symbols)
};

struct Symbol {
    QByteArray drawing;
    QString words;
};

const QMap<QString, Symbol> &all() {
    static const QMap<QString, Symbol> symbols = [] {
        QMap<QString, Symbol> map;
        QFile file(":/symbols.json");
        if (file.open(QIODevice::ReadOnly)) {
            const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object();
            for (auto it = json.begin(); it != json.end(); ++it) {
                const QJsonObject o = it.value().toObject();
                map.insert(it.key(), {o["d"].toString().toUtf8(), o["t"].toString()});
            }
        }
        return map;
    }();
    return symbols;
}

// What the symbols are called in a language, the usual word first. A regional
// language without a file of its own takes the words of its base language.
const QHash<QString, QStringList> &wordsIn(const QString &language) {
    static QHash<QString, QHash<QString, QStringList>> languages;
    const auto known = languages.constFind(language);
    if (known != languages.constEnd())
        return *known;
    QHash<QString, QStringList> words;
    for (const QString &code : {language, language.section('-', 0, 0)}) {
        QFile file(":/i18n/symbols/" + code + ".json");
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object();
        for (auto it = json.begin(); it != json.end(); ++it)
            words.insert(it.key(), it.value().toString().split(' ', Qt::SkipEmptyParts));
        break;
    }
    return *languages.insert(language, words);
}

const QStringList &favorites() {
    static const QStringList names = QString(
        "star heart check x triangle-exclamation-point circle-exclamation-point ban zap flame snowflake droplets leaf sprout flower-2 sun moon "
        "house wifi bluetooth plug cable usb battery-full lightbulb lamp power router server hard-drive cpu monitor laptop "
        "smartphone tablet keyboard mouse gamepad-2 headphones speaker camera printer tv radio "
        "package archive box shopping-cart shopping-bag tag key lock wrench hammer screwdriver drill paintbrush scissors ruler "
        "pill syringe thermometer heart-pulse baby cat dog bird fish paw-print bone "
        "apple banana carrot cherry wheat milk egg beef coffee cup-soda beer wine utensils cooking-pot refrigerator "
        "shirt washing-machine bed bath trash recycle book file-text folder calendar clock hourglass bell "
        "car person-cycling truck plane ship tent mountain umbrella map-pin phone mail user users face-slightly-smiling skull ghost "
        "arrow-right arrow-left arrow-up arrow-down move-right corner-down-right hand thumbs-up eighth-notes gift cake crown rocket")
        .split(' ', Qt::SkipEmptyParts);
    return names;
}

} // namespace

bool Symbols::has(const QString &name) {
    return all().contains(name);
}

QStringList Symbols::search(const QString &text, const QString &language) {
    const QString wanted = text.simplified().toLower();
    QStringList exact, called, also, starts, names, words;
    if (wanted.isEmpty()) {
        for (const QString &name : favorites())
            if (has(name))
                exact << name;
        for (auto it = all().begin(); it != all().end(); ++it)
            if (!exact.contains(it.key()))
                words << it.key();
        return exact + words;
    }
    const QStringList parts = wanted.split(' ');
    const QHash<QString, QStringList> &translated = wordsIn(language);
    for (auto it = all().begin(); it != all().end(); ++it) {
        const QString &name = it.key();
        const QStringList own = translated.value(name);
        const QString everything = name + ' ' + it->words + ' ' + own.join(' ');
        const bool matches = std::all_of(parts.begin(), parts.end(), [&](const QString &p) { return everything.contains(p); });
        if (!matches)
            continue;
        if (name == wanted)
            exact << name;
        else if (own.value(0) == wanted)
            called << name;
        else if (own.contains(wanted))
            also << name;
        else if (name.startsWith(parts.first()))
            starts << name;
        else if (name.contains(parts.first()))
            names << name;
        else
            words << name;
    }
    return exact + called + also + starts + names + words;
}

QVector<QPair<QString, QStringList>> Symbols::groups() {
    const QVector<QPair<QString, const char *>> named{
        {Words::tr("Food and drink"),
         "utensils chef-hat cooking-pot refrigerator microwave blender soup salad sandwich pizza hamburger croissant wheat egg "
         "egg-fried milk cheese beef ham drumstick fish shrimp bacon carrot broccoli bean nut apple banana cherry grape citrus "
         "avocado cake cake-slice cupcake cookie candy candy-cane lollipop dessert donut ice-cream-cone popcorn coffee cup-soda "
         "glass-water martini beer wine bottle-wine popsicle can carton hop vegan wheat-off milk-off nut-off"},
        {Words::tr("Home"),
         "house door-open door-closed key key-round bed sofa armchair rocking-chair lamp lamp-desk lamp-ceiling lamp-floor "
         "lightbulb bath shower-head toilet faucet washing-machine mirror-round mop broom brush-cleaning robot-vacuum trash "
         "recycle air-vent fan heater fire-extinguisher alarm-smoke tv blinds wardrobe shelving-unit vault fence sun-snow "
         "birdhouse baby toy-brick blocks gamepad-2 dices puzzle gift party-popper"},
        {Words::tr("Storage and clothes"),
         "package package-open package-check box boxes archive container luggage backpack briefcase shopping-bag shopping-basket "
         "handbag shirt jacket cap glasses watch gem umbrella footprints ribbon spool scissors tag tags"},
        {Words::tr("Tools"),
         "wrench hammer screwdriver drill pickaxe axe shovel ruler pencil-ruler paintbrush paint-roller paint-bucket spray-can "
         "bolt nut cog settings toolbox anvil flashlight hard-hat construction traffic-cone scissors magnet car-battery fuel "
         "cylinder weight laser"},
        {Words::tr("Power and devices"),
         "plug plug-zap power battery battery-full battery-low battery-charging zap cable usb hdmi-port ethernet-port router wifi "
         "bluetooth antenna server hard-drive cpu memory-stick monitor laptop tablet smartphone keyboard mouse printer camera "
         "webcam cctv headphones speaker mic radio radio-tower circuit-board solar-panel ev-charger nfc microchip"},
        {Words::tr("Office and school"),
         "folder file-text files book book-open notebook-pen notebook clipboard paperclip pen pencil highlighter eraser calculator "
         "calendar clock alarm-clock hourglass timer mail stamp inbox phone credit-card banknote coins receipt wallet landmark "
         "graduation-cap school university briefcase presentation languages sigma flask-conical microscope atom palette library"},
        {Words::tr("Plants and animals"),
         "leaf sprout flower flower-2 rose clover plant-pot trees tree-pine tree-deciduous tree-palm shrub cat dog paw-print bone "
         "bird fish rabbit rat squirrel turtle snail bug worm panda duck egg feather shell"},
        {Words::tr("Outside and travel"),
         "car bus truck train-front person-cycling motorbike scooter plane ship sailboat caravan tent tent-tree map map-pin "
         "compass signpost mountain mountain-snow anchor binoculars sun moon cloud cloud-rain cloud-snow cloud-lightning snowflake "
         "thermometer umbrella wind rainbow volleyball dumbbell trophy"},
        {Words::tr("Care"),
         "pill tablets syringe bandage briefcase-medical heart-pulse stethoscope thermometer toothbrush eye ear hospital ambulance "
         "cross activity droplet baby brain bone hand-heart"},
        {Words::tr("Signs"),
         "triangle-exclamation-point octagon-exclamation-point circle-exclamation-point badge-exclamation-point ban circle-x "
         "circle-check check x info circle-question-mark octagon-x skull radiation biohazard flame zap hand cigarette-off phone-"
         "off volume-off camera-off eye-off lock lock-open shield shield-check siren bell star heart crown sparkles thumbs-up "
         "thumbs-down flag bookmark badge-percent"},
        {Words::tr("Arrows"),
         "arrow-up arrow-down arrow-left arrow-right arrow-big-up arrow-big-down arrow-big-left arrow-big-right move-up move-down "
         "move-left move-right move-horizontal move-vertical corner-down-right corner-down-left corner-up-left corner-up-right "
         "undo-2 redo-2 refresh-cw rotate-cw rotate-ccw chevrons-up chevrons-down chevrons-left chevrons-right circle-arrow-up "
         "circle-arrow-down circle-arrow-left circle-arrow-right log-in log-out expand maximize pointer"},
        {Words::tr("People"),
         "user users person baby face-slightly-smiling face-grinning face-neutral face-slightly-frowning face-angry ghost bot hand "
         "hand-metal thumbs-up handshake heart-handshake speech message-circle contact id-card venus mars"},
    };
    QVector<QPair<QString, QStringList>> groups;
    for (const auto &[name, symbols] : named)
        groups << qMakePair(name, QString(symbols).split(' '));
    return groups;
}

QByteArray Symbols::svg(const QString &name, const QString &color, double stroke) {
    return "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"" + color.toUtf8()
           + "\" stroke-width=\"" + QByteArray::number(stroke) + "\" stroke-linecap=\"round\" stroke-linejoin=\"round\">"
           + all().value(name).drawing + "</svg>";
}

QImage Symbols::image(const QString &name, const QSize &size, const QColor &color, double stroke) {
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    if (!has(name) || size.isEmpty())
        return image;
    QSvgRenderer renderer(svg(name, color.name(), stroke));
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    const double side = qMin(size.width(), size.height());
    renderer.render(&painter, QRectF((size.width() - side) / 2, (size.height() - side) / 2, side, side));
    return image;
}
