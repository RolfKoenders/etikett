#include "library.h"

#include <QCoreApplication>

// The templates. Drawn for 14 mm paper, inside y 12 to 100 and from x 16 to 16
// dots before the end: 224 on a 30 mm label, 304 on 40 mm and 384 on 50 mm.

namespace {

constexpr int kLeft = 16, kTop = 12, kWide = 208, kHigh = 88;

QVariantMap text(const QString &words, QRect box, const QVariantMap &more = {}) {
    QVariantMap e{{"type", "text"}, {"text", words}, {"x", box.x()}, {"y", box.y()}, {"w", box.width()}, {"h", box.height()}, {"align", 0}};
    e.insert(more);
    return e;
}

QVariantMap thing(const QString &type, QRect box, const QVariantMap &more) {
    QVariantMap e{{"type", type}, {"x", box.x()}, {"y", box.y()}, {"w", box.width()}, {"h", box.height()}};
    e.insert(more);
    return e;
}

QVariantMap symbol(const QString &name, QRect box, const QVariantMap &more = {}) {
    QVariantMap e = thing("symbol", box, {{"symbol", name}});
    e.insert(more);
    return e;
}

QVariantMap code(const QString &content, const QString &format = "QRCode") {
    return thing("code", {kLeft, kTop, kHigh, kHigh}, {{"text", content}, {"format", format}});
}

const QVariantMap kThin{{"bold", false}}, kMiddle{{"align", 1}}, kEnd{{"align", 2}}, kWhite{{"invert", true}},
    kWhiteMiddle{{"invert", true}, {"align", 1}}, kThinMiddle{{"bold", false}, {"align", 1}};

QVariantMap plate(QRect box, int corner = 12) {
    return thing("shape", box, {{"form", "rounded"}, {"filled", true}, {"corner", corner}});
}

QVariantMap frame(QRect box, int thickness = 3, int corner = 14) {
    return thing("shape", box, {{"form", "rounded"}, {"thickness", thickness}, {"corner", corner}});
}

QVariantMap line(QRect box, int thickness = 2) {
    return thing("shape", box, {{"form", "line"}, {"thickness", thickness}});
}

Label design(int length, const QVector<QVariantMap> &elements, int count = 1) {
    Label label;
    label.length = length;
    label.count = count;
    int id = 0;
    for (const QVariantMap &e : elements) {
        label.elements << Element::checked(e);
        label.elements.last()["id"] = ++id;
    }
    return label;
}

// ---- Shapes that come back ----

Label titled(const QString &title, const QString &note) {
    return design(30, {text(title, {kLeft, kTop, kWide, 54}), text(note, {kLeft, 74, kWide, 26}, kThin)});
}

Label beside(const QString &name, const QString &words) {
    return design(30, {symbol(name, {kLeft, 20, 72, 72}), text(words, {100, kTop, 124, kHigh})});
}

Label besideWithNote(const QString &name, const QString &title, const QString &note) {
    return design(30, {symbol(name, {kLeft, 24, 64, 64}), text(title, {92, 16, 132, 46}, {{"valign", 2}}),
                       text(note, {92, 70, 132, 26}, {{"bold", false}, {"valign", 0}})});
}

Label warning(const QString &name, const QString &words) {
    return design(30, {plate({kLeft, kTop, kWide, kHigh}, 14), symbol(name, {28, 24, 64, 64}, kWhite), text(words, {100, 20, 116, 72}, kWhite)});
}

// A name on top and a day on a black bar.
Label dated(const QString &name, const QString &title, const QString &day) {
    return design(30, {symbol(name, {kLeft, 14, 40, 40}), text(title, {64, 14, 160, 42}), plate({kLeft, 62, kWide, 38}, 8),
                       text(day, {24, 68, 192, 26}, kWhiteMiddle)});
}

Label twoRows(const QString &first, const QString &firstValue, const QString &second, const QString &secondValue) {
    return design(30, {text(first, {kLeft, 16, 84, 24}, kThin), text(firstValue, {108, kTop, 116, 34}, kEnd), line({kLeft, 52, kWide, 8}),
                       text(second, {kLeft, 71, 84, 24}, kThin), text(secondValue, {108, 66, 116, 34}, kEnd)});
}

Label scanned(const QString &content, const QString &title, const QString &note) {
    return design(30, {code(content), text(title, {114, 22, 110, 40}), text(note, {114, 66, 110, 28}, kThin)});
}

// Folded around the cable in the middle, it reads on both sides.
Label flag(const QString &name, const QString &words) {
    return design(50, {symbol(name, {kLeft, 36, 40, 40}), text(words, {62, 28, 114, 56}), line({196, kTop, 8, kHigh}, 1),
                       text(words, {224, 28, 114, 56}), symbol(name, {344, 36, 40, 40})});
}

// The same on the usual 30 mm: half a label on either side of the cable.
Label smallFlag(const QString &words, const QString &note) {
    return design(30, {text(words, {kLeft, 20, 94, 44}, kMiddle), text(note, {kLeft, 70, 94, 24}, kThinMiddle), line({116, kTop, 8, kHigh}, 1),
                       text(words, {130, 20, 94, 44}, kMiddle), text(note, {130, 70, 94, 24}, kThinMiddle)});
}

} // namespace

QVector<Library::Starter> Library::starters(bool translated) {
    const auto tr = [translated](const char *words) { return translated ? QCoreApplication::translate("Library", words) : QString::fromUtf8(words); };
    const QString basics = tr("Basics"), kitchen = tr("Kitchen"), storage = tr("Storage"), cables = tr("Cables"), computers = tr("Computers"), devices = tr("Devices"), workshop = tr("Workshop"),
                  office = tr("Office"), codes = tr("Codes"), warnings = tr("Warnings"), living = tr("Plants and pets"), people = tr("People");
    const QRect all(kLeft, kTop, kWide, kHigh);
    return {
        {basics, tr("Big text"), design(30, {text(tr("Hello"), all, kMiddle)})},
        {basics, tr("Name and note"), titled(tr("Screws"), tr("M4 × 20, stainless"))},
        {basics, tr("Symbol and text"), beside("star", tr("Nice\nthings"))},
        {basics, tr("In a frame"), design(30, {frame(all), text(tr("Keys"), {32, 24, 176, 64}, kMiddle)})},
        {basics, tr("White on black"), design(30, {plate(all), text(tr("Spare"), {32, 24, 176, 64}, kWhiteMiddle)})},
        {basics, tr("Heading and list"), design(40, {plate({kLeft, kTop, 288, 32}, 8), text(tr("Toolbox"), {26, 16, 268, 24}, kWhite),
            text(tr("Hammer, pliers, tape,\nscrewdrivers, level"), {kLeft, 50, 288, 50}, kThin)})},
        {basics, tr("Numbered"), design(30, {text(tr("No."), {kLeft, 28, 44, 30}, kThin), text("{n:000}", {66, kTop, 158, kHigh}, kMiddle)}, 10)},

        {kitchen, tr("Frozen on"), dated("snowflake", tr("Soup"), "{date:d MMM yyyy}")},
        {kitchen, tr("Opened, use by"), twoRows(tr("Opened"), "{date:d MMM}", tr("Use by"), "{date+5d:d MMM}")},
        {kitchen, tr("Leftovers"), dated("utensils", tr("Leftovers"), "{date:dddd}")},
        {kitchen, tr("Jam"), design(40, {frame({kLeft, kTop, 288, kHigh}, 2, 20), symbol("cherry", {28, 28, 56, 56}),
            text(tr("Cherry jam"), {96, 24, 196, 38}), text("{date:MMMM yyyy}", {96, 66, 196, 22}, kThin)})},
        {kitchen, tr("Spice"), design(30, {text(tr("Paprika"), {kLeft, 14, kWide, 52}, kMiddle), line({kLeft, 68, kWide, 6}),
            text(tr("smoked, mild"), {kLeft, 76, kWide, 24}, kThinMiddle)})},
        {kitchen, tr("Jar with a best before"), besideWithNote("wheat", tr("Flour"), "{date+6m:MMM yyyy}")},
        {kitchen, tr("Coffee"), besideWithNote("coffee", tr("Espresso"), tr("roasted {date:d MMM}"))},
        {kitchen, tr("Allergy"), warning("nut", tr("Contains\nnuts"))},
        {kitchen, tr("Don't eat"), beside("cake", tr("Not\nfor you"))},

        {storage, tr("Box"), beside("package", tr("Winter\nclothes"))},
        {storage, tr("Moving box"), design(40, {symbol("cooking-pot", {kLeft, 18, 76, 76}), text(tr("Kitchen"), {106, 14, 198, 48}),
            text(tr("Box {n}"), {106, 70, 198, 28}, kThin)}, 10)},
        {storage, tr("Shelf"), design(30, {plate({kLeft, kTop, 72, kHigh}), text("A", {24, 22, 56, 68}, kWhiteMiddle), text("{n:00}", {100, 16, 124, 80}, kMiddle)}, 12)},
        {storage, tr("Fragile"), warning("wine", tr("Fragile"))},
        {storage, tr("This side up"), design(30, {symbol("arrow-up", {kLeft, 34, 44, 44}, {{"stroke", 30}}), text(tr("This\nside up"), {62, 18, 116, 76}, kMiddle),
            symbol("arrow-up", {180, 34, 44, 44}, {{"stroke", 30}})})},
        {storage, tr("Christmas"), beside("tree-pine", tr("Christ-\nmas"))},
        {storage, tr("Give away"), beside("gift", tr("Give\naway"))},

        {cables, tr("Cable flag"), flag("plug", tr("Router"))},
        {cables, tr("Network cable"), flag("ethernet-port", "LAN {n:00}")},
        {cables, tr("Port"), design(30, {text("{n:00}", {kLeft, 16, 96, 80}, kMiddle), line({118, kTop, 8, kHigh}), text(tr("Living\nroom"), {134, 22, 90, 68}, kThin)}, 8)},
        {cables, tr("Small flag"), smallFlag(tr("TV"), tr("power"))},
        {cables, tr("Small flag, network"), smallFlag("LAN {n:00}", "Cat 6")},
        {cables, tr("Small flag, USB"), smallFlag("USB-C", "100 W")},
        {cables, tr("From and to"), twoRows(tr("From"), "Switch {n}", tr("To"), tr("Desk {n}"))},
        {cables, tr("USB-C cable"), besideWithNote("usb", "USB-C", "100 W, 10 Gb/s")},
        {cables, tr("USB charging only"), besideWithNote("battery-charging", "USB-C", tr("charging only"))},
        {cables, tr("USB-A to USB-C"), titled("USB A → C", "5 Gb/s, 1 m")},
        {cables, tr("Thunderbolt cable"), besideWithNote("zap", "TB 4", "40 Gb/s, 100 W")},
        {cables, tr("HDMI cable"), besideWithNote("hdmi-port", "HDMI 2.1", "4K, 120 Hz")},
        {cables, tr("DisplayPort cable"), besideWithNote("monitor", "DP 1.4", "4K, 144 Hz")},
        {cables, tr("Ethernet cable"), besideWithNote("ethernet-port", "Cat 6A", "10 Gb/s, 3 m")},
        {cables, tr("Fiber"), besideWithNote("cable", "LC – LC", "OM4, 5 m")},
        {cables, tr("Audio cable"), besideWithNote("headphones", tr("Audio"), "3.5 mm, 2 m")},
        {cables, tr("Charger"), besideWithNote("plug-zap", "65 W", tr("laptop, USB-C"))},
        {cables, tr("Adapter"), twoRows(tr("Volts"), "12 V", tr("Amps"), "2 A")},

        {computers, tr("Address"), besideWithNote("server", "nas", "192.168.1.20")},
        {computers, tr("Web page of a device"), scanned("http://nas.local", "nas", "nas.local")},
        {computers, tr("Router"), design(40, {code("http://192.168.1.1"), text(tr("Router"), {116, 14, 188, 42}), text("192.168.1.1", {116, 64, 188, 30}, kThin)})},
        {computers, tr("Switch port"), design(30, {plate({kLeft, kTop, 84, kHigh}), text("{n:00}", {24, 24, 68, 64}, kWhiteMiddle),
            text(tr("Office"), {110, 16, 114, 44}), text("VLAN 20", {110, 68, 114, 26}, kThin)}, 8)},
        {computers, tr("Rack unit"), design(30, {plate({kLeft, kTop, 84, kHigh}), text("U{n:00}", {24, 24, 68, 64}, kWhiteMiddle),
            text("server", {110, 16, 114, 44}), text("192.168.1.10", {110, 68, 114, 26}, kThin)})},
        {computers, tr("MAC address"), design(40, {text(tr("Printer"), {kLeft, kTop, 288, 50}), text("AA:BB:CC:00:11:22", {kLeft, 68, 288, 32}, kThin)})},
        {computers, tr("Hard drive"), besideWithNote("hard-drive", "4 TB", tr("bay {n}"))},
        {computers, tr("Backup"), dated("database-backup", tr("Backup"), "{date:d MMM yyyy}")},
        {computers, tr("USB stick"), besideWithNote("memory-stick", "Omarchy", tr("installer, {date:MMM yy}"))},
        {computers, tr("Wiped"), dated("hard-drive", tr("Wiped"), "{date:d MMM yyyy}")},
        {computers, tr("Single-board computer"), besideWithNote("circuit-board", "Pi 5", "8 GB, pi.local")},
        {computers, tr("Microcontroller"), besideWithNote("microchip", "ESP32", tr("flashed {date:d MMM}"))},
        {computers, tr("Pins"), design(40, {text("1  3V3\n2  GND", {kLeft, kTop, 134, kHigh}), line({156, kTop, 8, kHigh}, 1), text("3  SDA\n4  SCL", {170, kTop, 134, kHigh})})},
        {computers, tr("Smart device"), besideWithNote("house-wifi", tr("Lamp"), "Zigbee 0x1A2B")},
        {computers, tr("For parts"), warning("wrench", tr("For\nparts"))},

        {devices, tr("HDMI input"), design(30, {plate({kLeft, kTop, 72, kHigh}), text("{n}", {24, 22, 56, 68}, kWhiteMiddle),
            text("Apple TV", {100, 16, 124, 46}), text("HDMI {n}", {100, 68, 124, 26}, kThin)})},
        {devices, tr("All HDMI inputs"), design(50, {text("1  Apple TV\n2  PS5", {kLeft, kTop, 196, kHigh}), line({220, kTop, 8, kHigh}, 1),
            text("3  Switch\n4  PC", {238, kTop, 146, kHigh})})},
        {devices, tr("Small flag, HDMI"), smallFlag("Apple TV", "HDMI 1")},
        {devices, tr("Small flag, console"), smallFlag("PS5", tr("power"))},
        {devices, tr("Streaming box"), besideWithNote("tv-minimal-play", "Apple TV", tr("living room"))},
        {devices, tr("Streaming stick"), besideWithNote("cast", "Chromecast", tr("bedroom"))},
        {devices, tr("PlayStation"), besideWithNote("gamepad-2", "PS5", "HDMI 2")},
        {devices, tr("Xbox"), besideWithNote("gamepad-2", "Xbox", "HDMI 3")},
        {devices, tr("Nintendo Switch"), besideWithNote("gamepad", "Switch 2", tr("dock, HDMI 4"))},
        {devices, tr("Steam Deck"), besideWithNote("gamepad-2", "Steam Deck", "512 GB")},
        {devices, tr("Retro console"), besideWithNote("joystick", "SNES", tr("9 V, center negative"))},
        {devices, tr("Controller"), design(30, {symbol("gamepad-2", {kLeft, 20, 72, 72}), text("P{n}", {100, kTop, 124, kHigh}, kMiddle)}, 4)},
        {devices, tr("Game"), besideWithNote("disc-3", "Zelda", tr("belongs to Emma"))},
        {devices, tr("Remote"), titled(tr("Remote"), tr("TV, living room"))},
        {devices, tr("Soundbar"), besideWithNote("speaker", tr("Soundbar"), "HDMI eARC")},
        {devices, tr("Speaker"), design(30, {plate({kLeft, kTop, 84, kHigh}), text("L", {24, 22, 68, 68}, kWhiteMiddle), text(tr("Front"), {110, 16, 114, 44}), text("8 Ω, 80 W", {110, 68, 114, 26}, kThin)})},
        {devices, tr("Projector"), besideWithNote("projector", tr("Projector"), "HDMI 1, 1080p")},
        {devices, tr("Camera battery"), design(30, {symbol("camera", {kLeft, 24, 64, 64}), text("{n}", {92, kTop, 60, kHigh}, kMiddle), text("7.2 V\n2000\nmAh", {162, 16, 62, 80}, kThin)}, 4)},
        {devices, tr("Tablet"), besideWithNote("tablet", "iPad", tr("belongs to Emma"))},
        {devices, tr("Power bank"), besideWithNote("battery-charging", "20 Ah", "65 W, USB-C")},

        {workshop, tr("Drawer"), design(30, {text("M4", {kLeft, kTop, 96, kHigh}, kMiddle), text("20 mm", {124, 18, 100, 36}), text(tr("stainless"), {124, 62, 100, 28}, kThin)})},
        {workshop, tr("Part"), titled("10 kΩ", tr("¼ W, 1%, 50 pieces"))},
        {workshop, tr("Paint"), besideWithNote("paintbrush", "RAL 9010", tr("living room"))},
        {workshop, tr("Serviced"), twoRows(tr("Done"), "{date:MMM yy}", tr("Next"), "{date+1y:MMM yy}")},
        {workshop, tr("Batteries changed"), dated("battery-full", tr("2 × AA"), "{date:d MMM yyyy}")},
        {workshop, tr("Tool"), design(30, {plate({kLeft, kTop, kWide, 30}, 8), text(tr("Return to"), {24, 16, 192, 22}, kWhiteMiddle),
            symbol("wrench", {kLeft, 52, 44, 44}), text(tr("Workshop"), {70, 52, 154, 44})})},

        {office, tr("Folder"), besideWithNote("folder", tr("Taxes"), "{date:yyyy}")},
        {office, tr("Name badge"), design(50, {plate({kLeft, kTop, 368, 28}, 8), text(tr("Hello, my name is"), {28, 15, 344, 22}, kWhiteMiddle),
            text("Robin", {kLeft, 46, 368, 54}, kMiddle)})},
        {office, tr("Desk"), design(40, {text("Robin", {kLeft, kTop, 206, 54}), text(tr("Design"), {kLeft, 72, 206, 28}, kThin),
            frame({232, 16, 72, 80}, 3, 12), text("12", {240, 28, 56, 56}, kMiddle)})},
        {office, tr("Property of"), [&] {
            return design(30, {code("ETK-{n:0000}", "DataMatrix"), text(tr("Property of"), {116, 14, 108, 18}, kThin), text("ETK-{n:0000}", {116, 40, 108, 60})}, 10);
        }()},
        {office, tr("Barcode"), design(40, {text("SKU-1042", {kLeft, kTop, 288, 26}, kMiddle),
            thing("code", {kLeft, 42, 288, 58}, {{"format", "Code128"}, {"text", "SKU-1042"}, {"caption", false}})})},
        {office, tr("Price"), design(30, {frame(all, 3, 16), text("€ 4,95", {28, 20, 184, 72}, kMiddle)})},
        {office, tr("Sale"), design(30, {plate({kLeft, 24, 100, 64}), text("-20%", {24, 32, 84, 48}, kWhiteMiddle), text("€ 8,-", {126, 20, 98, 72}, kMiddle)})},
        {office, tr("Paid"), design(30, {frame(all, 5, 8), text(tr("PAID"), {32, 20, 176, 44}, kMiddle), text("{date:d MMM yyyy}", {32, 70, 176, 20}, kThinMiddle)})},

        {codes, tr("Link"), scanned("https://omarchy.org", tr("Scan me"), "omarchy.org")},
        {codes, tr("Guest Wi-Fi"), design(40, {code("WIFI:T:WPA;S:Guests;P:welcome-in;;"), symbol("wifi", {116, 14, 32, 32}),
            text(tr("Guests"), {156, 14, 148, 32}), text("welcome-in", {116, 58, 188, 36}, kThin)})},
        {codes, tr("Manual"), design(30, {code("https://example.com/m"), symbol("book-open", {144, 14, 48, 48}), text(tr("Manual"), {114, 66, 110, 32}, kMiddle)})},
        {codes, tr("Phone number"), scanned("tel:+31201234567", tr("Call"), "020 123 4567")},
        {codes, tr("Email"), scanned("mailto:hi@example.com", tr("Write"), "hi@example.com")},
        {codes, tr("Lost and found"), design(40, {code("tel:+31201234567"), text(tr("Found me?"), {116, 16, 188, 40}), text(tr("Scan to call, thank you"), {116, 62, 188, 32}, kThin)})},

        {warnings, tr("Do not unplug"), warning("triangle-exclamation-point", tr("Do not\nunplug"))},
        {warnings, tr("Hot"), warning("flame", tr("Hot"))},
        {warnings, tr("High voltage"), warning("zap", tr("High\nvoltage"))},
        {warnings, tr("Do not touch"), warning("hand", tr("Do not\ntouch"))},
        {warnings, tr("Out of order"), design(30, {frame(all, 5, 8), symbol("ban", {28, 28, 56, 56}, {{"stroke", 26}}), text(tr("Out of\norder"), {94, 24, 118, 64})})},
        {warnings, tr("First aid"), warning("briefcase-medical", tr("First\naid"))},

        {living, tr("Plant"), besideWithNote("sprout", tr("Basil"), tr("sown {date:d MMM}"))},
        {living, tr("Watering"), besideWithNote("droplets", tr("Monstera"), tr("once a week"))},
        {living, tr("Pet food"), besideWithNote("cat", tr("Cat food"), tr("2 scoops a day"))},
        {living, tr("Pet tag"), design(30, {symbol("paw-print", {kLeft, 14, 44, 44}), text("Milo", {68, kTop, 156, 48}), text("020 123 4567", {kLeft, 68, kWide, 32})})},

        {people, tr("Name"), design(30, {text("Emma", {kLeft, kTop, 144, kHigh}, kMiddle), symbol("star", {168, 28, 56, 56})})},
        {people, tr("School book"), design(40, {symbol("book-open", {kLeft, 20, 72, 72}), text(tr("Maths"), {102, 14, 202, 48}), text("Emma, 3B", {102, 70, 202, 28}, kThin)})},
        {people, tr("Gift"), design(30, {symbol("gift", {kLeft, 18, 76, 76}), text(tr("For"), {104, 14, 120, 26}, kThin), text(tr("Grandma"), {104, 46, 120, 48})})},
        {people, tr("Thank you"), beside("heart", tr("Thank\nyou"))},
        {people, tr("Medicine"), besideWithNote("pill", tr("1 × a day"), tr("with a meal"))},
    };
}

QVariantList Library::templates() const {
    QVariantList list;
    for (const Kept &kept : m_sets)
        for (int i = 0; i < kept.set.labels.size(); ++i) {
            const QString key = "set/" + kept.id + '/' + QString::number(i);
            list << QVariantMap{{"index", i}, {"key", key}, {"favorite", m_favorites.contains(key)}, {"group", kept.set.name}, {"name", kept.set.labels[i].name},
                                {"length", kept.set.labels[i].length}, {"width", kept.set.labels[i].width}, {"set", kept.id}, {"stamp", kept.stamp}};
        }
    // A favorite stays one in another language, and when templates are added before it. No two have one name.
    static const QStringList keys = [] {
        QStringList keys;
        for (const Starter &starter : starters(false))
            keys << "template/" + starter.name;
        return keys;
    }();
    int index = 0;
    for (const Starter &starter : starters()) {
        const QString &key = keys[index];
        list << QVariantMap{{"index", index++}, {"key", key}, {"favorite", m_favorites.contains(key)}, {"group", starter.group}, {"name", starter.name},
                            {"length", starter.label.length}, {"width", starter.label.width}};
    }
    return list;
}
