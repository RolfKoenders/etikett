#include "printer.h"

#include "label.h"
#include "protocol.h"
#include "simulator.h"

#include <QSettings>
#include <QStandardPaths>

namespace {
constexpr int kAnswerTimeout = 3000;
constexpr int kDoneTimeout = 60000;
constexpr int kSearchTimeout = 20000;
// All tries together, so that a printer that is off is reported in time.
constexpr int kConnectTimeout = 30000;
constexpr int kWatchInterval = 15000;
// Asking how it is keeps the printer awake, so after a while without work it
// is let go and can turn itself off.
constexpr int kIdleTimeout = 5 * 60000;
} // namespace

Printer::Printer(Link *link, QObject *parent, double pace) : QObject(parent), m_link(link), m_pace(pace) {
    QSettings settings;
    m_address = settings.value("printer/address").toString();
    m_name = settings.value("printer/name").toString();
    m_density = qBound(0, settings.value("printer/density", 2).toInt(), 2);
    m_nudge = {qBound(-24, settings.value("printer/nudgeX", 0).toInt(), 24), qBound(-24, settings.value("printer/nudgeY", 0).toInt(), 24)};
    if (simulated()) {
        m_address.clear();
        m_name.clear();
    }

    m_radioKnown = m_link->radio() == Link::Radio::On;
    for (QTimer *timer : {&m_answer, &m_quiet, &m_pause, &m_search, &m_settle, &m_idle})
        timer->setSingleShot(true);
    m_watch.setInterval(kWatchInterval);
    m_quiet.setInterval(60);
    m_idle.setInterval(kIdleTimeout);

    connect(m_link, &Link::radioChanged, this, [this] {
        m_radioKnown = true;
        if (m_connectWhenKnown) {
            m_connectWhenKnown = false;
            connectPrinter();
        }
        if (m_link->radio() == Link::Radio::On && m_problem.startsWith("radio"))
            m_problem.clear();
        emit changed();
    });
    connect(m_link, &Link::found, this, [this](const QString &address, const QString &name, int rssi) {
        for (int i = 0; i < m_nearby.size(); ++i)
            if (m_nearby[i].toMap()["address"].toString() == address)
                m_nearby.removeAt(i--);
        m_nearby << QVariantMap{{"address", address}, {"name", name}, {"rssi", rssi}};
        // Wait a moment for a second one before taking the only one there is.
        if (m_state == State::Searching && !m_settle.isActive())
            m_settle.start(int(1200 * m_pace));
        emit changed();
    });
    connect(m_link, &Link::opened, this, &Printer::greet);
    connect(m_link, &Link::failed, this, [this](const QByteArray &problem) { fail(problem); });
    connect(m_link, &Link::lost, this, [this] {
        const bool working = m_state == State::Printing || m_jobWaiting;
        clearSteps();
        if (working) {
            fail("lost");
        } else {
            // It turned itself off, which is nothing to complain about.
            setState(State::Off);
        }
    });
    connect(m_link, &Link::written, this, [this] {
        if (!m_busy)
            return;
        m_written = true;
        if (m_step.reply == Reply::None)
            finishStep();
        else
            check();
    });
    connect(m_link, &Link::received, this, [this](const QByteArray &bytes) {
        if (!m_busy)
            return;
        m_heard += bytes;
        // Trouble in the middle of a label. What was begun has to be ended, or
        // the printer waits for the rest of it.
        if (m_state == State::Printing && m_step.reply == Reply::None) {
            const QByteArray problem = Protocol::reportedProblem(m_heard);
            if (!problem.isEmpty()) {
                stepFailed(problem);
                add({Protocol::end(), Reply::Optional, 0, {}});
            }
            return;
        }
        check();
    });
    connect(&m_quiet, &QTimer::timeout, this, &Printer::finishStep);
    connect(&m_pause, &QTimer::timeout, this, [this] {
        m_busy = false;
        next();
    });
    connect(&m_answer, &QTimer::timeout, this, [this] {
        if (m_step.reply == Reply::Optional)
            finishStep();
        else
            stepFailed(m_step.reply == Reply::Done ? "not-confirmed" : "no-answer");
    });
    connect(&m_search, &QTimer::timeout, this, [this] { fail("not-found"); });
    connect(&m_settle, &QTimer::timeout, this, [this] {
        if (m_state != State::Searching)
            return;
        if (m_nearby.size() == 1) {
            const QVariantMap only = m_nearby.first().toMap();
            connectTo(only["address"].toString(), only["name"].toString());
        } else {
            // More than one: the panel lists them, and keeps looking.
            m_search.stop();
        }
    });
    connect(&m_watch, &QTimer::timeout, this, [this] {
        if (m_state == State::Ready && !m_busy && m_steps.isEmpty())
            look();
    });
    connect(&m_idle, &QTimer::timeout, this, [this] {
        if (m_state == State::Ready)
            disconnectPrinter();
    });
}

Printer::~Printer() = default;

bool Printer::simulated() const {
    return qobject_cast<SimulatedLink *>(m_link);
}

QString Printer::state() const {
    switch (m_state) {
    case State::Off: return "off";
    case State::Searching: return "searching";
    case State::Connecting:
    case State::Greeting: return "connecting";
    case State::Ready: return "ready";
    case State::Printing: return "printing";
    }
    return {};
}

QString Printer::radio() const {
    const Link::Radio radio = m_link->radio();
    if (radio == Link::Radio::On)
        return "on";
    if (!m_radioKnown)
        return "unknown";
    return radio == Link::Radio::Off ? "off" : "missing";
}

QString Printer::problem() const {
    if (m_problem.isEmpty())
        return {};
    if (m_problem == "cover-open")
        return tr("The printer's cover is open");
    if (m_problem == "no-paper")
        return tr("The printer is out of labels");
    if (m_problem == "too-hot")
        return tr("The print head is too hot, give it a minute");
    if (m_problem == "battery-empty")
        return tr("The printer's battery is empty");
    if (m_problem == "not-found")
        return tr("Can't find the printer. Is it on and close by?");
    if (m_problem == "refused")
        return tr("The printer won't connect. Turn it off and on, and close other apps that use it");
    if (m_problem == "no-service")
        return tr("This device doesn't talk like a Fichero label printer");
    if (m_problem == "radio-off")
        return tr("Bluetooth is off");
    if (m_problem == "radio-blocked")
        return tr("Bluetooth can't be turned on. Is it blocked by a switch or airplane mode?");
    if (m_problem == "lost")
        return tr("The connection to the printer was lost");
    if (m_problem == "wrong-model")
        return tr("This printer is another model (%1), which Etikett can't drive").arg(m_name);
    if (m_problem == "in-use")
        return tr("Another Etikett is printing right now");
    if (m_problem == "nothing")
        return tr("There is nothing on the label to print");
    if (m_problem == "endless")
        return tr("Can't print on endless paper yet, it has no gap to stop at. Choose another paper");
    if (m_problem == "not-confirmed")
        return tr("The printer didn't confirm the label. Check whether it came out");
    return tr("The printer doesn't answer");
}

void Printer::setState(State state) {
    m_state = state;
    if (state != State::Printing && !m_jobWaiting)
        m_unfinished.reset();
    if (state == State::Ready) {
        m_idle.start();
        if (m_watching)
            m_watch.start();
    } else {
        m_idle.stop();
        m_watch.stop();
    }
    emit changed();
}

void Printer::setDensity(int density) {
    density = qBound(0, density, 2);
    if (density == m_density)
        return;
    m_density = density;
    QSettings().setValue("printer/density", density);
    emit settingsChanged();
}

void Printer::setNudgeX(int dots) {
    m_nudge.setX(qBound(-24, dots, 24));
    QSettings().setValue("printer/nudgeX", m_nudge.x());
    emit settingsChanged();
}

void Printer::setNudgeY(int dots) {
    m_nudge.setY(qBound(-24, dots, 24));
    QSettings().setValue("printer/nudgeY", m_nudge.y());
    emit settingsChanged();
}

void Printer::setWatching(bool watching) {
    if (watching == m_watching)
        return;
    m_watching = watching;
    if (watching && m_state == State::Ready)
        m_watch.start();
    else
        m_watch.stop();
    emit settingsChanged();
}

void Printer::setAutoOff(int minutes) {
    if (m_state != State::Ready)
        return;
    minutes = qBound(1, minutes, 480);
    add({Protocol::setAutoOff(minutes), Reply::Optional, 50, [this, minutes](const QByteArray &answer) {
             if (answer.contains("OK")) {
                 m_autoOff = minutes;
                 emit changed();
             }
         }});
}

void Printer::connectPrinter() {
    if (m_state != State::Off)
        return;
    m_problem.clear();
    if (!m_radioKnown) {
        // Just started: BlueZ hasn't said yet what there is.
        m_connectWhenKnown = true;
        return;
    }
    if (known()) {
        open();
        return;
    }
    if (m_link->radio() != Link::Radio::On) {
        fail("radio-off");
        return;
    }
    m_nearby.clear();
    setState(State::Searching);
    m_search.start(kSearchTimeout);
    m_link->startScan();
}

void Printer::connectTo(const QString &address, const QString &name) {
    if (m_state != State::Off && m_state != State::Searching) {
        clearSteps();
        m_link->close();
    }
    m_address = address;
    m_name = name;
    open();
}

void Printer::open() {
    m_search.start(kConnectTimeout);
    m_settle.stop();
    m_link->stopScan();
    m_problem.clear();
    setState(State::Connecting);
    m_link->open(m_address);
}

void Printer::disconnectPrinter() {
    clearSteps();
    m_search.stop();
    m_settle.stop();
    m_link->stopScan();
    m_link->close();
    m_jobWaiting = m_connectWhenKnown = false;
    m_lock.reset();
    setState(State::Off);
}

void Printer::forget() {
    disconnectPrinter();
    m_address.clear();
    m_name.clear();
    m_firmware.clear();
    m_battery = -1;
    m_nearby.clear();
    if (!simulated()) {
        QSettings settings;
        settings.remove("printer/address");
        settings.remove("printer/name");
    }
    emit changed();
}

void Printer::turnRadioOn() {
    m_link->turnRadioOn();
}

void Printer::greet() {
    m_search.stop();
    setState(State::Greeting);
    add({Protocol::model(), Reply::Wanted, 0, [this](const QByteArray &answer) {
             const QByteArray model = answer.trimmed();
             if (!model.toUpper().startsWith("D11")) {
                 m_name = QString::fromLatin1(model);
                 stepFailed("wrong-model");
                 return;
             }
             if (!simulated()) {
                 QSettings settings;
                 settings.setValue("printer/address", m_address);
                 settings.setValue("printer/name", m_name);
             }
         }});
    add({Protocol::firmware(), Reply::Optional, 0, [this](const QByteArray &answer) { m_firmware = QString::fromLatin1(answer.trimmed()); }});
    add({Protocol::autoOff(), Reply::Optional, 0, [this](const QByteArray &answer) {
             if (answer.size() == 2)
                 m_autoOff = quint8(answer[0]) << 8 | quint8(answer[1]);
         }});
    look();
}

void Printer::look() {
    add({Protocol::battery(), Reply::Optional, 0, [this](const QByteArray &answer) {
             if (answer.size() >= 2 && quint8(answer.back()) <= 100)
                 m_battery = quint8(answer.back());
         }});
    add({Protocol::status(), Reply::Wanted, 0, [this](const QByteArray &answer) {
             const quint8 status = quint8(answer.back());
             m_charging = status & Protocol::Charging;
             const QByteArray problem = Protocol::statusProblem(status);
             // A closed cover or a new roll clears its own complaint, but not
             // one about a print that still waits to be continued.
             if (!problem.isEmpty() || (remaining() == 0 && m_problem != "nothing" && m_problem != "endless"))
                 m_problem = problem;
             if (m_state == State::Greeting) {
                 setState(State::Ready);
                 if (m_jobWaiting)
                     startJob();
             } else {
                 emit changed();
             }
         }});
}

void Printer::add(const Step &step) {
    m_steps.enqueue(step);
    next();
}

void Printer::next() {
    if (m_busy || m_steps.isEmpty())
        return;
    m_step = m_steps.dequeue();
    m_busy = true;
    m_written = false;
    m_heard.clear();
    if (m_step.reply != Reply::None)
        m_answer.start(m_step.reply == Reply::Done ? kDoneTimeout : kAnswerTimeout);
    m_link->write(m_step.bytes);
}

void Printer::check() {
    if (!m_written || m_heard.isEmpty() || m_step.reply == Reply::None)
        return;
    if (m_step.reply == Reply::Done) {
        const QByteArray problem = Protocol::reportedProblem(m_heard);
        if (!problem.isEmpty())
            stepFailed(problem);
        else if (Protocol::isDone(m_heard))
            finishStep();
        return;
    }
    // Answers come in pieces and don't say where they end.
    m_quiet.start();
}

void Printer::finishStep() {
    m_answer.stop();
    m_quiet.stop();
    m_written = false;
    const auto then = m_step.then;
    // Still busy meanwhile, so what `then` adds waits for the pause.
    if (then)
        then(m_heard);
    if (m_busy)
        m_pause.start(int(m_step.pause * m_pace));
}

void Printer::stepFailed(const QByteArray &problem) {
    clearSteps();
    fail(problem);
}

void Printer::clearSteps() {
    m_steps.clear();
    m_busy = false;
    m_answer.stop();
    m_quiet.stop();
    m_pause.stop();
}

void Printer::fail(const QByteArray &problem) {
    m_problem = problem;
    m_search.stop();
    m_settle.stop();
    m_link->stopScan();
    m_jobWaiting = false;
    m_lock.reset();
    // With no paper or an open cover the printer is still there.
    const bool there = m_state == State::Printing && problem != "lost" && problem != "no-answer";
    if (!there)
        m_link->close();
    setState(there ? State::Ready : State::Off);
    emit failed(problem);
}

void Printer::dismissProblem() {
    m_problem.clear();
    m_pages.clear();
    m_done = 0;
    emit changed();
}

void Printer::print(const QVariantList &pages, int copies, int paper) {
    if (m_state == State::Printing || m_jobWaiting)
        return;
    m_pages.clear();
    for (const QVariant &page : pages) {
        const QByteArray lines = page.toByteArray();
        if (lines.count('\0') != lines.size())
            m_pages << lines;
    }
    m_copies = qBound(1, copies, 99);
    m_paper = paper;
    m_done = 0;
    // Every print ends with a search for the next gap, and on endless paper that
    // feeds some 30 cm. Until another way is tried on the printer, it's refused.
    const bool endless = paper == Label::Continuous;
    if (endless)
        m_pages.clear();
    if (m_pages.isEmpty()) {
        m_problem = endless ? "endless" : "nothing";
        emit changed();
        emit failed(m_problem);
        return;
    }
    resume();
}

void Printer::resume() {
    if (remaining() < 1 || m_state == State::Printing)
        return;
    m_problem.clear();
    m_jobWaiting = true;
    m_unfinished = std::make_unique<QEventLoopLocker>();
    m_cancelled = false;
    if (m_state == State::Ready)
        startJob();
    else if (m_state == State::Off)
        connectPrinter();
    emit changed();
}

void Printer::startJob() {
    m_jobWaiting = false;
    // Two at once would weave their dots into one label.
    if (!simulated()) {
        m_lock = std::make_unique<QLockFile>(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/etikett-printing.lock");
        if (!m_lock->tryLock(0)) {
            m_lock.reset();
            m_unfinished.reset();
            m_problem = "in-use";
            emit changed();
            emit failed(m_problem);
            return;
        }
    }
    setState(State::Printing);
    add({Protocol::setDensity(m_density), Reply::Optional, 100, {}});
    printNext();
}

void Printer::printNext() {
    if (m_cancelled || m_done >= total()) {
        endJob();
        return;
    }
    // Whole sets, as people sort them: 1 2 3, 1 2 3.
    const QByteArray lines = m_pages[m_done % m_pages.size()];
    const int rows = int(lines.size() / 12);
    add({Protocol::status(), Reply::Wanted, 0, [this](const QByteArray &answer) {
             const QByteArray problem = Protocol::statusProblem(quint8(answer.back()));
             if (!problem.isEmpty())
                 stepFailed(problem);
         }});
    add({Protocol::setPaper(m_paper), Reply::Optional, 50, {}});
    add({Protocol::wake(), Reply::None, 50, {}});
    add({Protocol::begin(), Reply::None, 50, [this, rows](const QByteArray &) {
             emit labelStarted(m_done, 900 + rows * 6);
         }});
    add({Protocol::raster(lines), Reply::None, 500, {}});
    add({Protocol::nextLabel(), Reply::None, 300, {}});
    add({Protocol::end(), Reply::Done, 0, [this](const QByteArray &) {
             ++m_done;
             emit labelPrinted(m_done - 1);
             emit changed();
             printNext();
         }});
}

void Printer::endJob() {
    m_pages.clear();
    m_done = 0;
    m_lock.reset();
    setState(State::Ready);
    look();
    emit finished();
}

void Printer::cancel() {
    if (m_state == State::Printing) {
        m_cancelled = true;
    } else if (m_jobWaiting) {
        m_pages.clear();
        m_done = 0;
        disconnectPrinter();
    } else if (m_state == State::Searching || m_state == State::Connecting || m_state == State::Greeting) {
        disconnectPrinter();
    }
    emit changed();
}
