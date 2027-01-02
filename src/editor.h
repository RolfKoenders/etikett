#pragma once

#include "render.h"

#include <QAbstractListModel>
#include <QTimer>
#include <QUrl>

#include <functional>

// The label being designed. A list of its elements, the last one on top, with
// the selection, undo, and everything the window does to them.
class Editor : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString labelId READ labelId NOTIFY labelChanged)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    Q_PROPERTY(int length READ length WRITE setLength NOTIFY changed)
    Q_PROPERTY(int width READ width WRITE setWidth NOTIFY changed)
    Q_PROPERTY(int paper READ paper WRITE setPaper NOTIFY changed)
    Q_PROPERTY(QString tint READ tint WRITE setTint NOTIFY changed)
    Q_PROPERTY(QColor paperColor READ paperColor NOTIFY changed)
    Q_PROPERTY(int dotsX READ dotsX NOTIFY changed)
    Q_PROPERTY(int dotsY READ dotsY NOTIFY changed)
    Q_PROPERTY(QRect printable READ printable NOTIFY changed)
    Q_PROPERTY(QRect safe READ safe NOTIFY changed)
    Q_PROPERTY(int elementCount READ elementCount NOTIFY changed)
    Q_PROPERTY(bool blank READ blank NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    // The selected element. Of several, what they have in common.
    Q_PROPERTY(QVariantMap current READ current NOTIFY selectionChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
    Q_PROPERTY(QRect selectionBox READ selectionBox NOTIFY selectionChanged)
    Q_PROPERTY(QVariantList guides READ guides NOTIFY guidesChanged)
    // Texts that say what is wrong, one for each element that has something.
    Q_PROPERTY(QStringList problems READ problems NOTIFY problemsChanged)
    Q_PROPERTY(int codeCount READ codeCount NOTIFY problemsChanged)
    Q_PROPERTY(QStringList columns READ columns NOTIFY changed)
    Q_PROPERTY(bool isList READ isList NOTIFY changed)
    Q_PROPERTY(bool usesCounter READ usesCounter NOTIFY changed)
    Q_PROPERTY(int counterStart READ counterStart WRITE setCounterStart NOTIFY changed)
    Q_PROPERTY(int count READ count WRITE setCount NOTIFY changed)
    Q_PROPERTY(int records READ records NOTIFY changed)
    Q_PROPERTY(int record READ record WRITE setRecord NOTIFY changed)

public:
    enum Role { IdRole = Qt::UserRole + 1, TypeRole, XRole, YRole, WRole, HRole, LockedRole, SelectedRole, TitleRole, ProblemRole, SymbolRole, TextRole };

    explicit Editor(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    const Label &label() const { return m_label; }
    const QImage &dots() const { return m_drawing.dots; }

    QString labelId() const { return m_label.id; }
    QString name() const { return m_label.name; }
    void setName(const QString &name);
    int length() const { return m_label.length; }
    void setLength(int length);
    int width() const { return m_label.width; }
    void setWidth(int width);
    int paper() const { return m_label.paper; }
    void setPaper(int paper);
    QString tint() const { return m_label.tint; }
    void setTint(const QString &tint);
    QColor paperColor() const { return Render::tint(m_label.tint); }
    int dotsX() const { return m_label.dotsX(); }
    int dotsY() const { return m_label.dotsY(); }
    QRect printable() const { return m_reach.printable; }
    QRect safe() const { return m_reach.safe; }
    int elementCount() const { return int(m_label.elements.size()); }
    // Nothing that would show on paper, also when an empty text was left behind.
    bool blank() const { return m_label.blank(); }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    QVariantMap current() const;
    int selectedCount() const { return int(m_selection.size()); }
    QRect selectionBox() const;
    QVariantList guides() const { return m_guides; }
    QStringList problems() const;
    int codeCount() const;
    QStringList columns() const { return m_label.columns; }
    bool isList() const { return m_label.isList(); }
    bool usesCounter() const { return m_label.uses("n"); }
    int counterStart() const { return m_label.counterStart; }
    void setCounterStart(int start);
    int count() const { return m_label.count; }
    void setCount(int count);
    int records() const { return m_label.records(); }
    int record() const { return m_record; }
    void setRecord(int record);

    QPoint nudge() const { return m_nudge; }
    void setNudge(const QPoint &nudge);

    void load(const Label &label);
    Q_INVOKABLE void newLabel();

    // Adds an element around a point, or in the best free place when there is
    // none, and selects it. Returns its id.
    Q_INVOKABLE int add(const QString &type, const QVariantMap &properties = {}, const QPointF &at = QPointF(-1, -1));
    Q_INVOKABLE bool addPictureFile(const QUrl &file, const QPointF &at = QPointF(-1, -1));
    Q_INVOKABLE bool replacePicture(const QUrl &file);

    Q_INVOKABLE void select(int id, bool extend = false);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void selectWithin(const QRectF &area);
    Q_INVOKABLE void selectNext(int step);
    Q_INVOKABLE void clearSelection();
    // The topmost element at a point, or 0.
    Q_INVOKABLE int elementAt(double x, double y, bool lockedToo = false) const;
    Q_INVOKABLE bool isSelected(int id) const { return m_selection.contains(id); }

    // Changes the selected elements. Quick changes of the same key, such as
    // typing or a slider, undo as one.
    Q_INVOKABLE void set(const QString &key, const QVariant &value);
    // Of any text or code, selected or not.
    Q_INVOKABLE void setText(int id, const QString &text);
    // On, unless all of them are.
    Q_INVOKABLE void toggle(const QString &key);
    Q_INVOKABLE void nudgeSelection(int dx, int dy);
    // "left", "center", "right", "top", "middle", "bottom": on the label for
    // one element, among themselves for several.
    Q_INVOKABLE void align(const QString &edge);
    // The same room between each of three or more.
    Q_INVOKABLE void spaceOut(bool vertical);
    Q_INVOKABLE void fillLabel();
    Q_INVOKABLE void rotate();
    Q_INVOKABLE void restack(int step);
    Q_INVOKABLE void moveElement(int from, int to);
    Q_INVOKABLE void removeSelection();
    Q_INVOKABLE void duplicateSelection();
    Q_INVOKABLE void copy();
    Q_INVOKABLE void cut();
    // Elements, a picture, or text from anywhere. False when there is none.
    Q_INVOKABLE bool paste(const QPointF &at = QPointF(-1, -1));

    // A drag: begin, any number of moves measured from where it began, end.
    // With copies it is those that move.
    Q_INVOKABLE void beginGesture(bool withCopies = false);
    Q_INVOKABLE void dragBy(double dx, double dy, bool snap);
    // edges: any of "l", "r", "t", "b".
    Q_INVOKABLE void resizeBy(const QString &edges, double dx, double dy, bool snap, bool keepShape);
    Q_INVOKABLE void endGesture();
    Q_INVOKABLE void cancelGesture();

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    // What is wrong with any label of the batch, codes too fine included.
    Q_INVOKABLE QStringList batchProblems() const;
    // The date on the label is that of now again.
    Q_INVOKABLE void refreshTime();

    // With names in the first line, or a list with a label on every line.
    Q_INVOKABLE bool setTable(const QString &text, bool names = true);
    Q_INVOKABLE bool startsWithNames(const QString &text) const { return m_label.startsWithNames(text); }
    Q_INVOKABLE bool loadTable(const QUrl &file);
    Q_INVOKABLE void clearTable();
    Q_INVOKABLE QString tableText() const;

    // The head's lines for the label shown, or for the whole batch.
    Q_INVOKABLE QVariantList pages(bool all) const;
    Q_INVOKABLE QVariantList alignmentPage() const;
    Q_INVOKABLE bool exportPicture(const QUrl &file) const;
    Q_INVOKABLE bool exportLabel(const QUrl &file) const;
    Q_INVOKABLE QString expand(const QString &text) const { return m_label.expand(text, m_record); }

signals:
    void labelChanged();
    void changed();
    void drawn();
    void selectionChanged();
    void guidesChanged();
    void problemsChanged();
    // Something worth keeping changed.
    void edited();

private:
    struct Snapshot {
        Label label;
        QVector<int> selection;
    };

    // Every change goes through here: what it was before is kept for undo,
    // unless the last change was the same kind a moment ago.
    void change(const QString &kind, const std::function<void(Label &)> &edit);
    void restore(const Snapshot &snapshot);
    void refresh();
    void redraw();
    void notifyElements();
    ElementMap *find(int id);
    const ElementMap *find(int id) const;
    QRect freePlace(const QSize &wanted, bool keepShape) const;
    QRect makeRoom(Label &label, const QSize &wanted, bool below) const;
    QVector<ElementMap> selected() const;
    QPoint besideTheRest(const QVector<ElementMap> &items) const;
    void insert(Label &label, const QVector<ElementMap> &items, const QPoint &by);
    QVector<int> candidates(bool vertical, const QVector<int> &except) const;
    void showGuides(const QVector<int> &xs, const QVector<int> &ys);

    Label m_label;
    Render::Drawing m_drawing;
    QHash<int, QString> m_unreadable;
    Reach m_reach;
    QPoint m_nudge;
    int m_record = 0;
    int m_lastId = 0;
    int m_shownRows = 0;
    QVector<int> m_selection;
    QVariantList m_guides;
    QVector<Snapshot> m_undo, m_redo;
    QString m_lastKind;
    QTimer m_sameKind;
    QTimer m_scan;
    bool m_inGesture = false;
    bool m_gestureMoved = false;
    Snapshot m_before;             // for undo
    QVector<ElementMap> m_from;    // where the drag measures from
};
