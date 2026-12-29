#pragma once

#include "link.h"

#include <QEventLoopLocker>
#include <QLockFile>
#include <QPoint>
#include <QQueue>
#include <QTimer>
#include <QVariantList>

#include <functional>
#include <memory>

// The printer as the window sees it: finds it, stays connected while it is of
// use, and works through a print one label at a time.
class Printer : public QObject {
    Q_OBJECT
    // "off" (not connected), "searching", "connecting", "ready" or "printing".
    Q_PROPERTY(QString state READ state NOTIFY changed)
    // "unknown", "missing", "off" or "on".
    Q_PROPERTY(QString radio READ radio NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString address READ address NOTIFY changed)
    Q_PROPERTY(bool known READ known NOTIFY changed)
    Q_PROPERTY(QVariantList nearby READ nearby NOTIFY changed)
    Q_PROPERTY(int battery READ battery NOTIFY changed)
    Q_PROPERTY(bool charging READ charging NOTIFY changed)
    Q_PROPERTY(QString firmware READ firmware NOTIFY changed)
    Q_PROPERTY(int autoOff READ autoOff WRITE setAutoOff NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(int done READ done NOTIFY changed)
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(int remaining READ remaining NOTIFY changed)
    // Something is to be printed as soon as the printer is there.
    Q_PROPERTY(bool waiting READ waiting NOTIFY changed)
    Q_PROPERTY(bool simulated READ simulated CONSTANT)
    Q_PROPERTY(int density READ density WRITE setDensity NOTIFY settingsChanged)
    Q_PROPERTY(int nudgeX READ nudgeX WRITE setNudgeX NOTIFY settingsChanged)
    Q_PROPERTY(int nudgeY READ nudgeY WRITE setNudgeY NOTIFY settingsChanged)
    // Whether to look how the printer is now and then.
    Q_PROPERTY(bool watching READ watching WRITE setWatching NOTIFY settingsChanged)

public:
    // Pauses where the printer needs time but gives no answer; tests skip them.
    explicit Printer(Link *link, QObject *parent = nullptr, double pace = 1);
    ~Printer() override;

    QString state() const;
    QString radio() const;
    QString name() const { return m_name; }
    QString address() const { return m_address; }
    bool known() const { return !m_address.isEmpty(); }
    QVariantList nearby() const { return m_nearby; }
    int battery() const { return m_battery; }
    bool charging() const { return m_charging; }
    QString firmware() const { return m_firmware; }
    int autoOff() const { return m_autoOff; }
    void setAutoOff(int minutes);
    QByteArray problemName() const { return m_problem; }
    QString problem() const;
    int done() const { return m_done; }
    int total() const { return int(m_pages.size()) * m_copies; }
    int remaining() const { return total() - m_done; }
    bool waiting() const { return m_jobWaiting; }
    bool simulated() const;
    int density() const { return m_density; }
    void setDensity(int density);
    int nudgeX() const { return m_nudge.x(); }
    int nudgeY() const { return m_nudge.y(); }
    QPoint nudge() const { return m_nudge; }
    void setNudgeX(int dots);
    void setNudgeY(int dots);
    bool watching() const { return m_watching; }
    void setWatching(bool watching);

    // Connects to the printer used last, or to the only one around.
    Q_INVOKABLE void connectPrinter();
    Q_INVOKABLE void connectTo(const QString &address, const QString &name);
    Q_INVOKABLE void disconnectPrinter();
    Q_INVOKABLE void forget();
    Q_INVOKABLE void turnRadioOn();
    // Each page is the head's lines for one label. Connects first if needed.
    Q_INVOKABLE void print(const QVariantList &pages, int copies, int paper);
    // Goes on after a problem, such as a new roll, with the label that failed.
    Q_INVOKABLE void resume();
    // Stops after the label that is being printed.
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void dismissProblem();

signals:
    void changed();
    void settingsChanged();
    void labelStarted(int index, int milliseconds);
    void labelPrinted(int index);
    void finished();
    void failed(const QByteArray &problem);

private:
    enum class State { Off, Searching, Connecting, Greeting, Ready, Printing };
    enum class Reply { None, Wanted, Optional, Done };
    struct Step {
        QByteArray bytes;
        Reply reply = Reply::None;
        int pause = 0;
        std::function<void(const QByteArray &)> then;
    };

    void setState(State state);
    void open();
    void greet();
    void look();
    void add(const Step &step);
    void next();
    void check();
    void finishStep();
    void stepFailed(const QByteArray &problem);
    void startJob();
    void printNext();
    void endJob();
    void fail(const QByteArray &problem);
    void clearSteps();

    Link *m_link;
    double m_pace;
    State m_state = State::Off;
    bool m_radioKnown = false;
    bool m_connectWhenKnown = false;
    QString m_name, m_address;
    QVariantList m_nearby;
    int m_battery = -1;
    bool m_charging = false;
    QString m_firmware;
    int m_autoOff = -1;
    QByteArray m_problem;
    int m_density = 2;
    QPoint m_nudge;
    bool m_watching = false;

    QList<QByteArray> m_pages;
    int m_copies = 1;
    int m_paper = 0;
    int m_done = 0;
    bool m_jobWaiting = false;
    bool m_cancelled = false;
    std::unique_ptr<QLockFile> m_lock;
    // Closing the window leaves the app running until the labels are out.
    std::unique_ptr<QEventLoopLocker> m_unfinished;

    QQueue<Step> m_steps;
    Step m_step;
    bool m_busy = false;
    bool m_written = false;
    QByteArray m_heard;
    QTimer m_answer, m_quiet, m_pause, m_search, m_settle, m_watch, m_idle;
};
