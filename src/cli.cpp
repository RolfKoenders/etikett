#include "cli.h"

#include "bluezlink.h"
#include "codes.h"
#include "editor.h"
#include "library.h"
#include "printer.h"
#include "simulator.h"
#include "symbols.h"
#include "translator.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTextStream>

namespace {

int fail(const QString &message) {
    QTextStream(stderr) << "etikett: " << message << Qt::endl;
    return 1;
}

void say(bool json, const QJsonObject &object, const QString &text) {
    QTextStream(stdout) << (json ? QString::fromUtf8(QJsonDocument(object).toJson()) : text + '\n') << Qt::flush;
}

const char kHelp[] =
    "Etikett designs small labels and prints them on a Fichero 5836 over Bluetooth.\n\n"
    "  etikett [open] [label.etikett]    Open the window\n"
    "  etikett quick [text]           A small window: type, Enter, printed\n"
    "  etikett print <label>          Print a .etikett file, a label from the library by name, or - for JSON\n"
    "                                 from standard input\n"
    "  etikett print --text <text>    Print a line of text, or with --qr a QR code\n"
    "  etikett print --list <file>    Print a label for each line of a text file\n"
    "  etikett render <label> -o f    Draw it to a PNG instead\n"
    "  etikett check <label>          Say what is wrong with it\n"
    "  etikett list                   The labels in the library\n"
    "  etikett templates [name]       What there is to start from, or one of them as JSON\n"
    "  etikett sets                   The sets of labels others made, in the library\n"
    "  etikett sets add <file>        Put a set in the library, as a group of templates\n"
    "  etikett sets make <labels> -o f --name <name>\n"
    "                                 Put labels in one file, to share\n"
    "  etikett symbols [words]        The names of symbols, such as those for \"plug\"\n"
    "  etikett status                 Whether the printer is there, and its battery\n"
    "  etikett skill [install]        Print the skill for coding agents, or install it\n\n"
    "Each takes --help and --json. Add --simulate to print to a pretend printer.\n";

struct Options {
    QCommandLineParser parser;
    Options(const QString &command, const QString &about, bool label) {
        parser.setApplicationDescription(about);
        parser.addPositionalArgument(command, about);
        parser.addHelpOption();
        parser.addOption({"json", "Answer in JSON."});
        parser.addOption({"simulate", "Use a pretend printer."});
        if (!label)
            return;
        parser.addPositionalArgument("label", "A .etikett file, - for standard input, or the name of a label in the library.", "[label]");
        parser.addOption({{"t", "text"}, "Text for the label. \\n starts a new line.", "text"});
        parser.addOption({"qr", "Content for a QR code.", "content"});
        parser.addOption({"size", "Paper in mm, for --text and --qr.", "LxW", "30x14"});
        parser.addOption({"set", "Fill in {Name} on the label. Can be repeated.", "Name=value"});
        parser.addOption({"table", "A CSV file with names in its first row, for one label per row.", "file"});
        parser.addOption({"list", "A text file, for one label per line. {1} on the label is the line.", "file"});
    }
};

bool readLabel(const QCommandLineParser &parser, Label *label, QString *error) {
    const QStringList arguments = parser.positionalArguments().mid(1);
    // A list needs no label: then its lines are all there is on them.
    const bool lines = parser.isSet("list") && arguments.isEmpty() && !parser.isSet("text") && !parser.isSet("qr");
    const bool made = parser.isSet("text") || parser.isSet("qr") || lines;
    if (made) {
        if (!arguments.isEmpty()) {
            *error = "Give a label, or --text and --qr, not both.";
            return false;
        }
        const QStringList size = parser.value("size").split('x');
        Label blank;
        blank.length = size.value(0).toInt();
        blank.width = size.value(1, "14").toInt();
        if (blank.length < 10 || blank.length > 300 || blank.width < 8 || blank.width > 15) {
            *error = "--size is length x width in mm, such as 30x14. Lengths are 10 to 300, widths 8 to 15.";
            return false;
        }
        Editor editor;
        editor.load(blank);
        // The code makes room for itself in front of the text.
        if (parser.isSet("text") || lines)
            editor.add("text", {{"text", lines ? QString("{1}") : parser.value("text").replace("\\n", "\n")}, {"align", parser.isSet("qr") ? 0 : 1}});
        if (parser.isSet("qr"))
            editor.add("code", {{"text", parser.value("qr")}});
        *label = editor.label();
    } else if (arguments.size() != 1) {
        *error = "Give one label: a .etikett file, a name from `etikett list`, or --text.";
        return false;
    } else if (arguments.first() == "-") {
        QFile input;
        if (!input.open(stdin, QIODevice::ReadOnly)) {
            *error = "Can't read standard input.";
            return false;
        }
        QJsonParseError wrong;
        const QJsonDocument json = QJsonDocument::fromJson(input.readAll(), &wrong);
        if (wrong.error != QJsonParseError::NoError) {
            *error = QString("Standard input isn't JSON: %1 at %2").arg(wrong.errorString()).arg(wrong.offset);
            return false;
        }
        *label = Label::fromJson(json.object(), error);
        if (!error->isEmpty())
            return false;
    } else if (QFileInfo(arguments.first()).isFile()) {
        *label = Label::fromFile(arguments.first(), error);
        if (!error->isEmpty())
            return false;
    } else {
        const Library library(nullptr);
        const QString id = library.find(arguments.first());
        if (id.isEmpty()) {
            *error = QString("There is no file and no label in the library called \"%1\". For text, use --text.").arg(arguments.first());
            return false;
        }
        *label = Label::fromFile(library.pathOf(id), error);
        if (!error->isEmpty())
            return false;
    }

    if (parser.isSet("table") && parser.isSet("list")) {
        *error = "Give --table or --list, not both.";
        return false;
    }
    if (parser.isSet("list")) {
        QFile file(parser.value("list"));
        if (!file.open(QIODevice::ReadOnly) || !Label::parseList(QString::fromUtf8(file.readAll()), &label->columns, &label->rows)) {
            *error = QString("Can't read a list with at least one line from %1").arg(file.fileName());
            return false;
        }
        if (!label->uses("1")) {
            *error = "The label has no {1} on it, where the lines of the list go.";
            return false;
        }
    }
    if (parser.isSet("table")) {
        QFile file(parser.value("table"));
        if (!file.open(QIODevice::ReadOnly) || !Label::parseTable(QString::fromUtf8(file.readAll()), &label->columns, &label->rows)) {
            *error = QString("Can't read a table with a row of names and at least one more row from %1").arg(file.fileName());
            return false;
        }
    }
    if (parser.isSet("set")) {
        if (label->rows.isEmpty())
            label->rows = {QStringList(label->columns)};
        for (const QString &pair : parser.values("set")) {
            const QString name = pair.section('=', 0, 0).trimmed(), value = pair.section('=', 1);
            if (!pair.contains('=') || name.isEmpty()) {
                *error = "--set takes Name=value.";
                return false;
            }
            int column = -1;
            for (int i = 0; i < label->columns.size(); ++i)
                if (label->columns[i].compare(name, Qt::CaseInsensitive) == 0)
                    column = i;
            if (column < 0) {
                column = int(label->columns.size());
                label->columns << name;
                for (QStringList &row : label->rows)
                    row << QString();
            }
            for (QStringList &row : label->rows)
                row[column] = value;
        }
    }
    return true;
}

QStringList problemsOf(const Label &label) {
    const Reach reach = Reach::of(label);
    QStringList problems;
    for (int record = 0; record < label.records(); ++record) {
        const Render::Drawing drawing = Render::draw(label, record, &reach);
        const auto unreadable = Render::scan(label, record, drawing.dots);
        for (const ElementMap &e : label.elements) {
            const int id = e["id"].toInt();
            const QString problem = drawing.problems.value(id, unreadable.value(id));
            if (problem.isEmpty())
                continue;
            const QString text = label.expand(e.value("text").toString(), record).simplified();
            QString line = e["type"].toString() + (text.isEmpty() ? QString() : " \"" + text + '"') + ": " + problem;
            if (label.records() > 1)
                line = QString("label %1, ").arg(record + 1) + line;
            problems << line;
        }
    }
    return problems;
}

// Printing refuses such paper by itself, also with --force.
QStringList problemsAndPaperOf(const Label &label) {
    QStringList problems = problemsOf(label);
    if (label.paper == Label::Continuous)
        problems.prepend("Can't print on endless paper yet, it has no gap to stop at. Choose another paper");
    return problems;
}

std::unique_ptr<Link> makeLink(bool simulate) {
    if (simulate)
        return std::make_unique<SimulatedLink>();
    return std::make_unique<BluezLink>();
}

int print(const QStringList &arguments) {
    Options options("print", "Print a label.", true);
    options.parser.addOption({{"c", "copies"}, "How many of each, up to 99.", "number", "1"});
    options.parser.addOption({"density", "light, medium or dark. Without it, as set in the window.", "level"});
    options.parser.addOption({"force", "Print even when `etikett check` finds something wrong."});
    options.parser.process(arguments);
    const bool json = options.parser.isSet("json");
    Label label;
    QString error;
    if (!readLabel(options.parser, &label, &error))
        return fail(error);
    bool ok = false;
    const int copies = options.parser.value("copies").toInt(&ok);
    if (!ok || copies < 1 || copies > 99)
        return fail("--copies is a number from 1 to 99.");
    if (const QStringList problems = problemsOf(label); !problems.isEmpty() && !options.parser.isSet("force"))
        return fail(problems.join("\n      ") + "\nNothing was printed. Use --force to print it anyway.");

    const auto link = makeLink(options.parser.isSet("simulate"));
    Printer printer(link.get());
    const int before = printer.density();
    if (options.parser.isSet("density")) {
        const int density = int(QStringList{"light", "medium", "dark"}.indexOf(options.parser.value("density")));
        if (density < 0)
            return fail("--density is light, medium or dark.");
        printer.setDensity(density);
    }
    Editor editor;
    editor.setNudge(printer.nudge());
    editor.load(label);
    int printed = 0;
    QEventLoop loop;
    QObject::connect(&printer, &Printer::labelPrinted, &loop, [&] {
        ++printed;
        if (!json)
            QTextStream(stderr) << "Printed " << printed << " of " << label.records() * copies << Qt::endl;
    });
    QObject::connect(&printer, &Printer::finished, &loop, &QEventLoop::quit);
    QObject::connect(&printer, &Printer::failed, &loop, [&] { loop.exit(1); });
    // Once the loop runs, so that a failure right away still ends it.
    QMetaObject::invokeMethod(&loop, [&] { printer.print(editor.pages(true), copies, label.paper); }, Qt::QueuedConnection);
    const int result = loop.exec();
    printer.setDensity(before);
    if (result)
        return fail(printer.problem() + (printed ? QString(" (%1 printed)").arg(printed) : QString()));
    say(json, {{"printed", printed}}, QString("Done, %1 printed.").arg(printed));
    return 0;
}

int render(const QStringList &arguments) {
    Options options("render", "Draw a label to a PNG, as the printer would print it.", true);
    options.parser.addOption({{"o", "output"}, "The PNG to write. With more than one label, -2, -3 and so on are added.", "file"});
    options.parser.addOption({"scale", "Pixels for each dot of the printer.", "number", "4"});
    options.parser.process(arguments);
    Label label;
    QString error;
    if (!readLabel(options.parser, &label, &error))
        return fail(error);
    const QFileInfo output(options.parser.value("output"));
    if (options.parser.value("output").isEmpty())
        return fail("Say where to write the picture, with -o label.png.");
    const int scale = qBound(1, options.parser.value("scale").toInt(), 32);
    const Reach reach = Reach::of(label);
    QJsonArray files;
    for (int record = 0; record < label.records(); ++record) {
        const QImage dots = Render::draw(label, record, &reach).dots;
        const QString path = record == 0 ? output.filePath()
                                         : output.path() + '/' + output.completeBaseName() + '-' + QString::number(record + 1) + ".png";
        QSaveFile file(path);
        file.setDirectWriteFallback(false);
        if (!file.open(QIODevice::WriteOnly) || !dots.scaled(dots.size() * scale).save(&file, "PNG") || !file.commit())
            return fail(QString("Can't write %1: %2").arg(path, file.errorString()));
        files << path;
    }
    const QStringList problems = problemsOf(label);
    QStringList lines;
    for (const QJsonValue &file : files)
        lines << file.toString();
    for (const QString &problem : problems)
        lines << "Warning: " + problem;
    say(options.parser.isSet("json"), {{"files", files}, {"problems", QJsonArray::fromStringList(problems)}}, lines.join('\n'));
    return 0;
}

int check(const QStringList &arguments) {
    Options options("check", "Say what would go wrong when printing a label, or a set of them.", true);
    options.parser.process(arguments);
    Label label;
    QString error;
    if (const QStringList files = options.parser.positionalArguments().mid(1); files.size() == 1 && QFileInfo(files.first()).isFile()) {
        const LabelSet set = LabelSet::fromFile(files.first(), &error);
        QStringList problems;
        for (const Label &one : set.labels)
            for (const QString &problem : problemsAndPaperOf(one))
                problems << one.name + ": " + problem;
        if (error.isEmpty()) {
            say(options.parser.isSet("json"), {{"ok", problems.isEmpty()}, {"labels", set.labels.size()}, {"problems", QJsonArray::fromStringList(problems)}},
                problems.isEmpty() ? QString("%1 labels, nothing wrong.").arg(set.labels.size()) : problems.join('\n'));
            return problems.isEmpty() ? 0 : 1;
        }
        QFile file(files.first());
        if (file.open(QIODevice::ReadOnly) && LabelSet::isSet(QJsonDocument::fromJson(file.readAll()).object()))
            return fail(error);
    }
    if (!readLabel(options.parser, &label, &error))
        return fail(error);
    const QStringList problems = problemsAndPaperOf(label);
    say(options.parser.isSet("json"), {{"ok", problems.isEmpty()}, {"problems", QJsonArray::fromStringList(problems)}},
        problems.isEmpty() ? "Nothing wrong." : problems.join('\n'));
    return problems.isEmpty() ? 0 : 1;
}

int list(const QStringList &arguments) {
    Options options("list", "The labels in the library, newest first.", false);
    options.parser.process(arguments);
    const Library library(nullptr);
    QJsonArray labels;
    QStringList lines;
    for (const QVariant &item : library.labels()) {
        const QVariantMap label = item.toMap();
        const QString path = library.pathOf(label["id"].toString());
        labels << QJsonObject{{"id", label["id"].toString()}, {"name", label["name"].toString()}, {"length", label["length"].toInt()},
                              {"width", label["width"].toInt()}, {"file", path}};
        lines << QString("%1x%2  %3").arg(label["length"].toInt()).arg(label["width"].toInt()).arg(label["name"].toString());
    }
    say(options.parser.isSet("json"), {{"labels", labels}}, lines.isEmpty() ? "The library is empty." : lines.join('\n'));
    return 0;
}

int sets(const QStringList &arguments) {
    Options options("sets", "Sets of labels: list them, or add, remove or make one.", false);
    options.parser.addPositionalArgument("what", "add <file>, remove <name>, or make <labels>, which are files or names from `etikett list`.", "[add|remove|make]");
    options.parser.addOption({"name", "What to call the set that is made.", "name"});
    options.parser.addOption({{"o", "output"}, "The file to make.", "file"});
    options.parser.addOption({"force", "Also with Wi-Fi passwords in it."});
    options.parser.process(arguments);
    const bool json = options.parser.isSet("json");
    const QStringList words = options.parser.positionalArguments().mid(1);
    const QString what = words.value(0);
    Library library(nullptr);
    QString error;
    if (what == "add" && words.size() == 2) {
        const LabelSet set = LabelSet::fromFile(words[1], &error);
        const QString id = error.isEmpty() ? library.addSet(set) : QString();
        if (id.isEmpty())
            return fail(error.isEmpty() ? library.error() : error);
        for (const auto &kept : library.sets())
            if (kept.id == id)
                say(json, {{"name", kept.set.name}, {"labels", kept.set.labels.size()}}, QString("Added \"%1\", %2 labels.").arg(kept.set.name).arg(kept.set.labels.size()));
        return 0;
    }
    if (what == "remove" && words.size() == 2) {
        for (const auto &kept : library.sets()) {
            if (kept.set.name.compare(words[1], Qt::CaseInsensitive) != 0)
                continue;
            const QString name = kept.set.name;
            library.removeSet(kept.id);
            if (!library.canRestore())
                return fail(library.error());
            say(json, {{"removed", name}}, QString("\"%1\" is in the trash.").arg(name));
            return 0;
        }
        return fail(QString("There is no set called \"%1\".").arg(words[1]));
    }
    if (what == "make" && words.size() > 1) {
        LabelSet set{options.parser.value("name").simplified(), {}};
        const QString output = options.parser.value("output");
        if (set.name.isEmpty() || output.isEmpty())
            return fail("Give the set a name with --name, and a file with -o.");
        QStringList secret;
        for (const QString &word : words.mid(1)) {
            const QString id = QFileInfo(word).isFile() ? QString() : library.find(word);
            if (id.isEmpty() && !QFileInfo(word).isFile())
                return fail(QString("There is no file and no label in the library called \"%1\".").arg(word));
            const Label label = Label::fromFile(id.isEmpty() ? word : library.pathOf(id), &error);
            if (!error.isEmpty())
                return fail(word + ": " + error);
            if (label.hasPassword())
                secret << word;
            set.labels << label;
        }
        if (!secret.isEmpty() && !options.parser.isSet("force"))
            return fail(QString("Nothing was made: there is a Wi-Fi password in %1. Leave it out, or use --force.").arg(secret.join(", ")));
        if (!set.saveTo(output, &error))
            return fail(error);
        say(json, {{"file", output}, {"name", set.name}, {"labels", set.labels.size()}}, QString("%1, %2 labels.").arg(output).arg(set.labels.size()));
        return 0;
    }
    if (!words.isEmpty())
        return fail("Use etikett sets, etikett sets add <file>, etikett sets remove <name>, or etikett sets make <labels> --name <name> -o <file>.");
    QJsonArray all;
    QStringList lines;
    for (const auto &kept : library.sets()) {
        all << QJsonObject{{"name", kept.set.name}, {"labels", kept.set.labels.size()}};
        lines << QString("%1  (%2)").arg(kept.set.name).arg(kept.set.labels.size());
    }
    say(json, {{"sets", all}}, lines.isEmpty() ? "No sets were added yet." : lines.join('\n'));
    return 0;
}

int templates(const QStringList &arguments) {
    Options options("templates", "The templates in the library, or one of them as a label to change and print.", false);
    options.parser.addPositionalArgument("name", "The name of a template, to get it as JSON.", "[name]");
    options.parser.process(arguments);
    const QStringList names = options.parser.positionalArguments().mid(1);
    if (names.size() > 1)
        return fail("Give one name, in quotes when it has spaces.");
    QJsonArray all;
    QStringList lines;
    QString group;
    const Library library(nullptr);
    QVector<Library::Starter> known;
    for (const auto &kept : library.sets())
        for (const Label &label : kept.set.labels)
            known << Library::Starter{kept.set.name, label.name, label};
    known << Library::starters();
    for (const auto &starter : known) {
        if (!names.isEmpty()) {
            if (starter.name.compare(names.first(), Qt::CaseInsensitive) != 0)
                continue;
            QJsonObject json = starter.label.toJson();
            json.remove("id");
            QTextStream(stdout) << QString::fromUtf8(QJsonDocument(json).toJson());
            return 0;
        }
        if (starter.group != group)
            lines << (lines.isEmpty() ? "" : "\n") + starter.group;
        group = starter.group;
        lines << "  " + starter.name;
        all << QJsonObject{{"group", starter.group}, {"name", starter.name}, {"length", starter.label.length}, {"width", starter.label.width}};
    }
    if (!names.isEmpty())
        return fail(QString("There is no template called \"%1\". `etikett templates` has them all.").arg(names.first()));
    say(options.parser.isSet("json"), {{"templates", all}}, lines.join('\n'));
    return 0;
}

int symbols(const QStringList &arguments) {
    Options options("symbols", "The names of symbols, best match first.", false);
    options.parser.addPositionalArgument("words", "What to look for, in English or the language of your desktop.", "[words]");
    options.parser.process(arguments);
    const QStringList found = Symbols::search(options.parser.positionalArguments().mid(1).join(' '), Translator().language());
    if (found.isEmpty())
        return fail("No symbol by that name.");
    say(options.parser.isSet("json"), {{"symbols", QJsonArray::fromStringList(found)}}, found.join('\n'));
    return 0;
}

int status(const QStringList &arguments) {
    Options options("status", "Connect to the printer and say how it is.", false);
    options.parser.process(arguments);
    const auto link = makeLink(options.parser.isSet("simulate"));
    Printer printer(link.get());
    QEventLoop loop;
    QObject::connect(&printer, &Printer::changed, &loop, [&] {
        if (printer.state() == "ready")
            loop.quit();
    });
    QObject::connect(&printer, &Printer::failed, &loop, [&] { loop.exit(1); });
    QMetaObject::invokeMethod(&loop, [&] { printer.connectPrinter(); }, Qt::QueuedConnection);
    if (loop.exec())
        return fail(printer.problem());
    const QString problem = printer.problem();
    say(options.parser.isSet("json"),
        {{"name", printer.name()}, {"address", printer.address()}, {"firmware", printer.firmware()}, {"battery", printer.battery()},
         {"charging", printer.charging()}, {"autoOffMinutes", printer.autoOff()}, {"ready", problem.isEmpty()}, {"problem", problem}},
        QString("%1, battery %2%%3\n%4").arg(printer.name()).arg(printer.battery()).arg(printer.charging() ? ", charging" : "",
            problem.isEmpty() ? "Ready to print." : problem));
    return 0;
}

int skill(const QStringList &arguments) {
    Options options("skill", "Print the skill for coding agents, or install it.", false);
    options.parser.addPositionalArgument("install", "Copy it to ~/.agents/skills/etikett and link it into ~/.claude/skills.", "[install]");
    options.parser.process(arguments);
    QFile bundled(":/skill.md");
    if (!bundled.open(QIODevice::ReadOnly))
        return fail("The skill is missing from this build.");
    const QByteArray text = bundled.readAll();
    const QStringList words = options.parser.positionalArguments().mid(1);
    if (words.isEmpty()) {
        QTextStream(stdout) << QString::fromUtf8(text);
        return 0;
    }
    if (words != QStringList{"install"})
        return fail("Use etikett skill to print the skill, or etikett skill install.");
    QDir home = QDir::home();
    home.mkpath(".agents/skills/etikett");
    QSaveFile file(home.filePath(".agents/skills/etikett/SKILL.md"));
    if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size() || !file.commit())
        return fail("Can't write " + file.fileName());
    const QString link = home.filePath(".claude/skills/etikett");
    if (!QFileInfo(link).isSymLink() && !QFileInfo::exists(link)
        && (!home.mkpath(".claude/skills") || !QFile::link("../../.agents/skills/etikett", link)))
        return fail("Can't link " + link);
    say(options.parser.isSet("json"), {{"installed", file.fileName()}}, "Installed " + file.fileName());
    return 0;
}

} // namespace

bool Cli::wants(const QStringList &arguments) {
    static const QStringList words{"print", "render", "check", "list", "templates", "sets", "symbols", "status", "skill", "help", "--help", "-h", "--version", "-v"};
    if (arguments.size() < 2)
        return false;
    const QString word = arguments[1];
    // A mistyped command gets an answer here too. A file, there or not, is for the window.
    return words.contains(word) || (word != "open" && word != "quick" && word != "--simulate" && !word.contains('.') && !QFileInfo::exists(word));
}

int Cli::run(const QStringList &arguments) {
    const QString command = arguments[1];
    if (command == "print")
        return print(arguments);
    if (command == "render")
        return render(arguments);
    if (command == "check")
        return check(arguments);
    if (command == "list")
        return list(arguments);
    if (command == "templates")
        return templates(arguments);
    if (command == "sets")
        return sets(arguments);
    if (command == "symbols")
        return symbols(arguments);
    if (command == "status")
        return status(arguments);
    if (command == "skill")
        return skill(arguments);
    if (command == "--version" || command == "-v")
        QTextStream(stdout) << "etikett " << QCoreApplication::applicationVersion() << Qt::endl;
    else if (command.endsWith("help") || command == "-h")
        QTextStream(stdout) << kHelp;
    else
        return fail(QString("There is no command \"%1\". `etikett help` has them all.").arg(command));
    return 0;
}
