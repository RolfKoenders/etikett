#include "app.h"

#include "labelview.h"
#include "symbols.h"

#include <QFontDatabase>
#include <QQmlContext>
#include <QQmlEngine>
#include <QSettings>

App::App(Link *link, FilePicker *picker, const QString &labelDirectory, double printerPace)
    : printer(link, nullptr, printerPace), library(&editor, labelDirectory), m_picker(picker),
      m_labelDirectory(labelDirectory.isEmpty() ? Library::defaultDirectory() : labelDirectory) {
    editor.setNudge(printer.nudge());
    connect(&printer, &Printer::settingsChanged, this, [this] { editor.setNudge(printer.nudge()); });
}

void App::expose(QQmlEngine *engine) {
    qmlRegisterType<LabelView>("Etikett", 1, 0, "LabelView");
    qmlRegisterUncreatableType<Editor>("Etikett", 1, 0, "Editor", "There is one editor");
    engine->addImageProvider("etikett", new EtikettImages(m_labelDirectory));
    QQmlContext *context = engine->rootContext();
    context->setContextProperty("etikett", this);
    context->setContextProperty("editor", &editor);
    // For LabelView, whose own property has the same name.
    context->setContextProperty("editorObject", &editor);
    context->setContextProperty("printer", &printer);
    context->setContextProperty("library", &library);
    context->setContextProperty("files", m_picker);
    context->setContextProperty("quickText", QString());
}

QStringList App::symbols(const QString &search, const QString &language) const {
    return Symbols::search(search, language);
}

QVariantList App::symbolGroups() const {
    QVariantList list;
    const QStringList recent = QSettings().value("recentSymbols").toStringList();
    if (!recent.isEmpty())
        list << QVariantMap{{"name", tr("Used before")}, {"symbols", recent}};
    for (const auto &[name, symbols] : Symbols::groups())
        list << QVariantMap{{"name", name}, {"symbols", symbols}};
    return list;
}

void App::symbolUsed(const QString &name) {
    QStringList recent = QSettings().value("recentSymbols").toStringList();
    recent.removeAll(name);
    recent.prepend(name);
    QSettings().setValue("recentSymbols", recent.mid(0, 33));
}

QStringList App::fonts() const {
    QStringList families;
    for (const QString &family : QFontDatabase::families())
        if (!QFontDatabase::isPrivateFamily(family))
            families << family;
    return families;
}

QString App::wifiCode(const QString &network, const QString &password, bool hidden) const {
    const auto escaped = [](QString text) {
        for (const char *c : {"\\", ";", ",", "\"", ":"})
            text.replace(c, QString("\\") + c);
        return text;
    };
    return QString("WIFI:T:%1;S:%2;%3%4;").arg(password.isEmpty() ? "nopass" : "WPA", escaped(network),
        password.isEmpty() ? QString() : "P:" + escaped(password) + ';', hidden ? "H:true;" : "");
}

QVariant App::remembered(const QString &key, const QVariant &otherwise) const {
    const QVariant value = QSettings().value("window/" + key, otherwise);
    // The settings file keeps everything as text.
    return otherwise.typeId() == QMetaType::Bool ? QVariant(value.toBool()) : value;
}

void App::remember(const QString &key, const QVariant &value) {
    QSettings().setValue("window/" + key, value);
}
