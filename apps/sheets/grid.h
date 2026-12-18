#pragma once

#include "workbook.h"

#include <QPointer>
#include <QQuickPaintedItem>

// Draws the visible cells and the headers, and turns the mouse and keys into a selection.
// One painted item instead of a thousand small ones: scrolling costs the same in any sheet.
class Grid : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(Workbook *book READ book WRITE setBook NOTIFY bookChanged)
    Q_PROPERTY(bool dark MEMBER m_dark NOTIFY lookChanged)
    Q_PROPERTY(double contentX READ contentX WRITE setContentX NOTIFY scrolled)
    Q_PROPERTY(double contentY READ contentY WRITE setContentY NOTIFY scrolled)
    Q_PROPERTY(double contentWidth READ contentWidth NOTIFY scrolled)
    Q_PROPERTY(double contentHeight READ contentHeight NOTIFY scrolled)
    Q_PROPERTY(double headerWidth READ headerWidth NOTIFY scrolled)
    Q_PROPERTY(double headerHeight READ headerHeight CONSTANT)
    Q_PROPERTY(QPoint current READ current NOTIFY selectionChanged)
    Q_PROPERTY(QRect selection READ selection NOTIFY selectionChanged)
    Q_PROPERTY(bool picking MEMBER m_picking NOTIFY lookChanged) // a click puts a reference into the formula
    Q_PROPERTY(QString formula MEMBER m_formula NOTIFY lookChanged) // whose references get outlines
public:
    explicit Grid(QQuickItem *parent = nullptr);
    Workbook *book() const { return m_book; }
    void setBook(Workbook *book);
    double contentX() const { return m_x; }
    double contentY() const { return m_y; }
    void setContentX(double x);
    void setContentY(double y);
    double contentWidth() const;
    double contentHeight() const;
    double headerWidth() const;
    double headerHeight() const { return 26; }
    QPoint current() const { return m_current; }
    QRect selection() const { return m_selection; }

    Q_INVOKABLE QRectF cellRect(int column, int row) const;
    Q_INVOKABLE void select(const QRect &area); // and shows it
    Q_INVOKABLE void move(int columns, int rows, bool extend = false, bool far = false);
    void paint(QPainter *painter) override;

signals:
    void bookChanged();
    void lookChanged();
    void scrolled();
    void selectionChanged();
    void typed(const QString &text);
    void editRequested();
    void deleteRequested();
    void picked(const QRect &area, bool first);
    void menuRequested(double x, double y);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void timerEvent(QTimerEvent *event) override;
    void geometryChange(const QRectF &now, const QRectF &before) override;

private:
    static constexpr double RowHeight = 25;
    double width(int column) const;
    double left(int column) const; // without scrolling
    int columnAt(double x) const;
    QPoint cellAt(QPointF point) const;
    int edgeAt(QPointF point) const; // the column whose right edge is under the pointer, or -1
    QRectF fillHandle() const;
    void reveal(QPoint cell);
    void setSelection(QPoint anchor, QPoint end);
    void drag(QPointF point);
    QPointer<Workbook> m_book;
    bool m_dark = true, m_picking = false;
    QString m_formula;
    double m_x = 0, m_y = 0;
    QPoint m_current, m_anchor, m_end;
    QRect m_selection { 0, 0, 1, 1 };
    QRect m_fill; // while the corner is being dragged
    enum { Nothing, Cells, Columns, Rows, Edge, Filling, Picking } m_drag = Nothing;
    int m_edge = -1;
    double m_grab = 0;
    QPointF m_pointer;
    int m_timer = 0; // scrolls on while the pointer is dragged outside
};
