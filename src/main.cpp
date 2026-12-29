// etikett: design small labels and print them on a Fichero 5836 over Bluetooth.

#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include "app.h"
#include "bluezlink.h"
#include "cli.h"
#include "portalfilepicker.h"
#include "simulator.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    QStringList words;
    for (int i = 0; i < argc; ++i)
        words << QString::fromLocal8Bit(argv[i]);
    // Qt gives up without a display before the app sees its arguments, so the
    // commands that need none say so first.
    const bool commandLine = Cli::wants(words);
    if (commandLine)
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setOrganizationName("etikett");
    app.setApplicationName("etikett");
    app.setApplicationVersion(ETIKETT_VERSION);
    if (commandLine)
        return Cli::run(app.arguments());

    // Matches the window to etikett.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("etikett");
    app.setWindowIcon(QIcon::fromTheme("etikett", QIcon(":/etikett.svg")));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    QStringList rest = app.arguments().mid(1);
    const bool simulate = rest.removeAll("--simulate") > 0;
    const bool quick = rest.value(0) == "quick";
    if (quick || rest.value(0) == "open")
        rest.removeFirst();

    Theme theme;
    std::unique_ptr<Link> link;
    if (simulate)
        link = std::make_unique<SimulatedLink>();
    else
        link = std::make_unique<BluezLink>();
    PortalFilePicker picker;
    App etikett(link.get(), &picker);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, [&] {
        engine.retranslate();
        etikett.library.retranslate();
    });
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    etikett.expose(&engine);

    if (quick) {
        engine.rootContext()->setContextProperty("quickText", rest.join(' '));
    } else {
        etikett.library.openLast();
        if (!rest.isEmpty())
            etikett.library.importLabel(QUrl::fromLocalFile(QFileInfo(rest.first()).absoluteFilePath()));
    }
    engine.load(QUrl(quick ? "qrc:/Quick.qml" : "qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
