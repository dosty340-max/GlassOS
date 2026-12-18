#include "grid.h"

#include <QCursor>
#include <QFontMetricsF>
#include <QPainter>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {
QFont cellFont()
{
    QFont font(u"Inter"_s);
    font.setPixelSize(13);
    return font;
}
const QRect Everything(0, 0, MaxColumns, MaxRows);
}

Grid::Grid(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    setFlag(ItemClipsChildrenToShape);
    setClip(true);
    setOpaquePainting(true);
    setActiveFocusOnTab(true);
    connect(this, &Grid::lookChanged, this, [this] { update(); });
    connect(this, &Grid::scrolled, this, [this] { update(); });
    connect(this, &Grid::selectionChanged, this, [this] { update(); });
}

void Grid::setBook(Workbook *book)
{
    m_book = book;
    connect(book, &Workbook::changed, this, &Grid::scrolled); // the size may have changed too
    connect(book, &Workbook::sheetChanged, this, [this] {
        m_x = m_y = 0;
        setSelection({ 0, 0 }, { 0, 0 });
        emit scrolled();
    });
    connect(book, &Workbook::revealed, this, [this](const QRect &area) {
        if (!area.contains(m_current))
            select(QRect(area.topLeft(), area.size()));
    });
    emit bookChanged();
}

// Places

double Grid::width(int column) const { return m_book->page().widths.value(column, Workbook::DefaultWidth); }
double Grid::left(int column) const
{
    double x = column * Workbook::DefaultWidth;
    const auto &widths = m_book->page().widths;
    for (auto it = widths.begin(); it != widths.end() && it.key() < column; ++it)
        x += it.value() - Workbook::DefaultWidth;
    return x;
}
int Grid::columnAt(double x) const
{
    double edge = 0;
    int column = 0;
    const auto &widths = m_book->page().widths;
    for (auto it = widths.begin(); it != widths.end(); ++it) { // equal columns up to the next special one
        const double next = edge + (it.key() - column) * Workbook::DefaultWidth;
        if (x < next)
            break;
        if (x < next + it.value())
            return it.key();
        edge = next + it.value();
        column = it.key() + 1;
    }
    return std::clamp(column + int(std::floor((x - edge) / Workbook::DefaultWidth)), 0, MaxColumns - 1);
}
double Grid::headerWidth() const { return 30 + 8 * QString::number(int((m_y + height()) / RowHeight) + 1).size(); }
double Grid::contentWidth() const
{
    const int used = m_book ? m_book->used().width() : 0;
    return m_book ? std::min(left(MaxColumns),
                        std::max({ left(std::min(MaxColumns, used + 10)), left(26), m_x + QQuickItem::width() + 200 }))
                  : 0;
}
double Grid::contentHeight() const
{
    const int used = m_book ? m_book->used().height() : 0;
    return std::min(MaxRows * RowHeight, std::max({ (used + 50) * RowHeight, 100 * RowHeight, m_y + height() + 400 }));
}
void Grid::setContentX(double x)
{
    x = std::clamp(x, 0.0, left(MaxColumns) - 200);
    if (x != m_x) {
        m_x = std::round(x);
        emit scrolled();
    }
}
void Grid::setContentY(double y)
{
    y = std::clamp(y, 0.0, MaxRows * RowHeight - height() + headerHeight());
    if (y != m_y) {
        m_y = std::round(y);
        emit scrolled();
    }
}
QRectF Grid::cellRect(int column, int row) const
{
    return m_book ? QRectF(headerWidth() + left(column) - m_x, headerHeight() + row * RowHeight - m_y, width(column), RowHeight)
                  : QRectF();
}
QPoint Grid::cellAt(QPointF p) const
{
    return { columnAt(p.x() - headerWidth() + m_x),
        std::clamp(int(std::floor((p.y() - headerHeight() + m_y) / RowHeight)), 0, MaxRows - 1) };
}
int Grid::edgeAt(QPointF p) const
{
    if (p.y() > headerHeight() || p.x() < headerWidth())
        return -1;
    const int column = cellAt(p).x();
    const QRectF r = cellRect(column, 0);
    return r.right() - p.x() < 5 ? column : p.x() - r.left() < 5 && column > 0 ? column - 1 : -1;
}
QRectF Grid::fillHandle() const
{
    if (m_selection.width() == MaxColumns || m_selection.height() == MaxRows)
        return {};
    const QRectF r = cellRect(m_selection.right(), m_selection.bottom());
    return QRectF(r.right() - 4, r.bottom() - 4, 8, 8);
}

// Selection

void Grid::setSelection(QPoint anchor, QPoint end)
{
    m_current = m_anchor = anchor;
    m_end = end;
    m_selection = QRect(QPoint(std::min(anchor.x(), end.x()), std::min(anchor.y(), end.y())),
        QPoint(std::max(anchor.x(), end.x()), std::max(anchor.y(), end.y())));
    emit selectionChanged();
}
void Grid::select(const QRect &area)
{
    const QRect r = area & Everything;
    if (r.isEmpty())
        return;
    setSelection(r.topLeft(), r.bottomRight());
    reveal(r.topLeft());
}
void Grid::reveal(QPoint cell)
{
    const QRectF r = cellRect(cell.x(), cell.y());
    if (r.left() < headerWidth())
        setContentX(m_x - (headerWidth() - r.left()));
    else if (r.right() > QQuickItem::width())
        setContentX(m_x + std::min(r.right() - QQuickItem::width(), r.left() - headerWidth()));
    if (r.top() < headerHeight())
        setContentY(m_y - (headerHeight() - r.top()));
    else if (r.bottom() > height())
        setContentY(m_y + r.bottom() - height());
}
void Grid::move(int columns, int rows, bool extend, bool far)
{
    QPoint p = extend ? m_end : m_current;
    const auto inside = [](QPoint q) { return Everything.contains(q); };
    const auto filled = [&](QPoint q) { return inside(q) && m_book->value(q.x(), q.y()).type != Value::Empty; };
    const QPoint step(columns, rows);
    if (far) { // to the end of the filled cells, or across the gap to the next ones
        const QPoint last(std::max(m_book->used().width(), p.x() + 1), std::max(m_book->used().height(), p.y() + 1));
        const bool along = filled(p) && filled(p + step);
        do
            p += step;
        while (inside(p + step) && p.x() <= last.x() && p.y() <= last.y() && (along ? filled(p + step) : !filled(p)));
        if (p.x() > last.x() || p.y() > last.y())
            p = QPoint(std::min(p.x(), last.x() - 1), std::min(p.y(), last.y() - 1));
    } else {
        p += step;
    }
    p = { std::clamp(p.x(), 0, MaxColumns - 1), std::clamp(p.y(), 0, MaxRows - 1) };
    setSelection(extend ? m_anchor : p, p);
    reveal(p);
}

// Drawing

void Grid::paint(QPainter *painter)
{
    if (!m_book)
        return;
    const QColor paper = m_dark ? 0x202329 : 0xffffff, head = m_dark ? 0x2a2e36 : 0xf3f5f9, line = m_dark ? 0x343943 : 0xe2e5eb,
                 text = m_dark ? 0xf5f6f8 : 0x16181d, quiet = m_dark ? 0xa5a9b1 : 0x62666f, accent = 0x2f7cf6;
    const double w = QQuickItem::width(), h = height(), hw = headerWidth(), hh = headerHeight();
    painter->fillRect(QRectF(0, 0, w, h), paper);
    const QFont font = cellFont();
    const QPoint first = cellAt({ hw, hh }), last = cellAt({ w, h });

    painter->setClipRect(QRectF(hw, hh, w - hw, h - hh));
    for (int c = first.x(); c <= last.x(); ++c) {
        const QRectF r = cellRect(c, first.y());
        for (int row = first.y(); row <= last.y(); ++row)
            if (const QRgb fill = m_book->styleOf(c, row).fill)
                painter->fillRect(cellRect(c, row).adjusted(-1, -1, 0, 0), QColor::fromRgb(fill));
        painter->fillRect(QRectF(r.right() - 1, hh, 1, h - hh), line);
    }
    for (int row = first.y(); row <= last.y(); ++row)
        painter->fillRect(QRectF(hw, cellRect(0, row).bottom() - 1, w - hw, 1), line);

    const QFontMetricsF metrics(font);
    for (int row = first.y(); row <= last.y(); ++row) {
        // long text runs on over empty neighbours, so start a little to the left of the window
        for (int c = std::max(0, first.x() - 8); c <= last.x(); ++c) {
            const Value v = m_book->value(c, row);
            if (v.type == Value::Empty)
                continue;
            const Style &style = m_book->styleOf(c, row);
            QRectF r = cellRect(c, row).adjusted(6, 0, -7, 0);
            QString shown = m_book->format(v, style).left(1000);
            shown.replace(u'\n', u' ');
            QFont own = font;
            own.setBold(style.bold);
            own.setItalic(style.italic);
            painter->setFont(own);
            const bool number = v.type == Value::Number;
            const double needed = (style.bold || style.italic ? QFontMetricsF(own) : metrics).horizontalAdvance(shown);
            int align = style.align ? style.align : number ? 3 : v.type == Value::Text ? 1 : 2;
            if (needed > r.width() + 1) {
                if (number) {
                    shown = QString(std::max(1, int(r.width() / metrics.horizontalAdvance(u'#'))), u'#');
                } else {
                    if (align == 1)
                        for (int next = c + 1;
                            next <= last.x() && needed > r.width() && m_book->value(next, row).type == Value::Empty; ++next)
                            r.setRight(cellRect(next, row).right() - 7);
                    shown = painter->fontMetrics().elidedText(shown, Qt::ElideRight, int(r.width()) + 2);
                    align = 1;
                }
            }
            const QColor colour = v.isError() ? QColor(m_dark ? 0xff6369 : 0xe5484d)
                : style.color                 ? QColor::fromRgb(style.color)
                : style.fill                  ? QColor(qGray(style.fill) > 140 ? 0x16181d : 0xf5f6f8)
                                              : text;
            painter->setPen(colour);
            painter->drawText(r,
                Qt::AlignVCenter | Qt::TextSingleLine
                    | (align == 3        ? Qt::AlignRight
                            : align == 2 ? Qt::AlignHCenter
                                         : Qt::AlignLeft),
                shown);
        }
    }

    const auto rectOf = [&](const QRect &area) {
        // not from far away cells: their coordinates are beyond what the painter draws well
        const QRect near = area & QRect(first - QPoint(1, 1), last + QPoint(1, 1));
        return near.isEmpty()
            ? QRectF()
            : cellRect(near.left(), near.top()).united(cellRect(near.right(), near.bottom())).adjusted(-1, -1, 0, 0);
    };
    const auto outline = [&](const QRectF &r, const QColor &color, double width, Qt::PenStyle style = Qt::SolidLine) {
        painter->setPen(QPen(color, width, style, Qt::FlatCap, Qt::MiterJoin));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(r.adjusted(0.5, 0.5, -0.5, -0.5));
    };
    if (const QRectF r = rectOf(m_selection); !r.isEmpty()) {
        if (m_selection.size() != QSize(1, 1)) {
            QColor tint = accent;
            tint.setAlphaF(m_dark ? 0.22f : 0.14f);
            QRegion region(r.toAlignedRect());
            region -= cellRect(m_current.x(), m_current.y()).toAlignedRect();
            for (const QRect &part : region)
                painter->fillRect(part, tint);
        }
        outline(r, accent, 2);
        if (m_formula.isEmpty() && !fillHandle().isEmpty()) {
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(QPen(paper, 1.5));
            painter->setBrush(accent);
            painter->drawEllipse(fillHandle());
            painter->setRenderHint(QPainter::Antialiasing, false);
        }
    }
    if (!m_fill.isEmpty())
        outline(rectOf(m_fill), accent, 1, Qt::DashLine);
    static const QColor marks[] = { 0x2e9e5b, 0x8a6df5, 0xe07a2f, 0xd6479a, 0x1a9bb0 };
    int n = 0;
    for (const Area &a : Formulas::areas(m_formula))
        if (a.sheet.isEmpty())
            outline(rectOf(QRect(QPoint(a.left, a.top), QPoint(a.right, a.bottom))), marks[n++ % 5], 2);

    // headers
    painter->setClipRect(QRectF(0, 0, w, h));
    painter->fillRect(QRectF(0, 0, w, hh), head);
    painter->fillRect(QRectF(0, 0, hw, h), head);
    QFont small = font;
    small.setPixelSize(12);
    painter->setFont(small);
    QColor chosen = accent;
    chosen.setAlphaF(m_dark ? 0.30f : 0.16f);
    const auto header = [&](const QRectF &r, const QString &name, bool inside) {
        if (inside)
            painter->fillRect(r, chosen);
        painter->setPen(inside ? text : quiet);
        painter->drawText(r, Qt::AlignCenter, name);
    };
    painter->setClipRect(QRectF(hw, 0, w - hw, hh));
    for (int c = first.x(); c <= last.x(); ++c) {
        const QRectF r(cellRect(c, 0).left(), 0, width(c), hh);
        header(r.adjusted(0, 0, -1, -1), Formulas::columnName(c), c >= m_selection.left() && c <= m_selection.right());
        painter->fillRect(QRectF(r.right() - 1, 6, 1, hh - 12), line);
    }
    painter->setClipRect(QRectF(0, hh, hw, h - hh));
    for (int row = first.y(); row <= last.y(); ++row)
        header(QRectF(0, cellRect(0, row).top(), hw - 1, RowHeight - 1), QString::number(row + 1),
            row >= m_selection.top() && row <= m_selection.bottom());
    painter->setClipping(false);
    painter->fillRect(QRectF(0, hh - 1, w, 1), line);
    painter->fillRect(QRectF(hw - 1, 0, 1, h), line);
}

// Mouse and keys

void Grid::mousePressEvent(QMouseEvent *event)
{
    const QPointF p = event->position();
    const QPoint cell = cellAt(p);
    const bool extend = event->modifiers() & Qt::ShiftModifier;
    if (m_picking && event->button() == Qt::LeftButton && p.x() > headerWidth() && p.y() > headerHeight()) {
        m_drag = Picking;
        m_anchor = cell;
        emit picked(QRect(cell, QSize(1, 1)), true);
        return;
    }
    forceActiveFocus(Qt::MouseFocusReason);
    if (event->button() == Qt::RightButton) {
        if (p.y() < headerHeight() && !(m_selection.height() == MaxRows && m_selection.contains(cell.x(), 0)))
            setSelection({ cell.x(), 0 }, { cell.x(), MaxRows - 1 });
        else if (p.x() < headerWidth() && !(m_selection.width() == MaxColumns && m_selection.contains(0, cell.y())))
            setSelection({ 0, cell.y() }, { MaxColumns - 1, cell.y() });
        else if (!m_selection.contains(cell))
            setSelection(cell, cell);
        emit menuRequested(p.x(), p.y());
        return;
    }
    if (p.x() < headerWidth() && p.y() < headerHeight()) {
        setSelection({ 0, 0 }, { MaxColumns - 1, MaxRows - 1 });
    } else if (const int edge = edgeAt(p); edge >= 0) {
        m_drag = Edge;
        m_edge = edge;
        m_grab = width(edge) - p.x();
    } else if (fillHandle().adjusted(-4, -4, 4, 4).contains(p)) {
        m_drag = Filling;
        m_fill = m_selection;
    } else if (p.y() < headerHeight()) {
        m_drag = Columns;
        setSelection({ extend ? m_anchor.x() : cell.x(), 0 }, { cell.x(), MaxRows - 1 });
    } else if (p.x() < headerWidth()) {
        m_drag = Rows;
        setSelection({ 0, extend ? m_anchor.y() : cell.y() }, { MaxColumns - 1, cell.y() });
    } else {
        m_drag = Cells;
        setSelection(extend ? m_anchor : cell, cell);
        if (!extend)
            reveal(cell);
    }
    m_pointer = p;
    if (m_drag != Edge && m_drag != Nothing)
        m_timer = startTimer(40);
}

void Grid::drag(QPointF p)
{
    const QPoint cell = cellAt(p);
    const auto span = [](QPoint a, QPoint b) {
        return QRect(
            QPoint(std::min(a.x(), b.x()), std::min(a.y(), b.y())), QPoint(std::max(a.x(), b.x()), std::max(a.y(), b.y())));
    };
    if (m_drag == Edge) {
        m_book->setWidth(m_edge, p.x() + m_grab);
    } else if (m_drag == Picking) {
        emit picked(span(m_anchor, cell), false);
    } else if (m_drag == Filling) { // down or to the right, whichever the pointer is further in
        const int down = cell.y() - m_selection.bottom(), right = cell.x() - m_selection.right();
        m_fill = m_selection;
        if (down > 0 && down * RowHeight >= right * Workbook::DefaultWidth)
            m_fill.setBottom(cell.y());
        else if (right > 0)
            m_fill.setRight(cell.x());
        update();
    } else if (m_drag != Nothing) {
        const QPoint end(m_drag == Rows ? MaxColumns - 1 : cell.x(), m_drag == Columns ? MaxRows - 1 : cell.y());
        if (end != m_end)
            setSelection(m_anchor, end);
    }
}
void Grid::mouseMoveEvent(QMouseEvent *event)
{
    m_pointer = event->position();
    drag(m_pointer);
}
void Grid::timerEvent(QTimerEvent *)
{
    const double x = m_pointer.x() > QQuickItem::width() ? 24 : m_pointer.x() < headerWidth() && m_drag != Rows ? -24 : 0;
    const double y = m_pointer.y() > height() ? 25 : m_pointer.y() < headerHeight() && m_drag != Columns ? -25 : 0;
    if (x || y) {
        setContentX(m_x + x);
        setContentY(m_y + y);
        drag(m_pointer);
    }
}
void Grid::mouseReleaseEvent(QMouseEvent *)
{
    if (m_timer)
        killTimer(m_timer);
    m_timer = 0;
    if (m_drag == Filling) {
        const QRect to = m_fill;
        m_fill = {};
        m_book->fill(m_selection, to);
        setSelection(to.topLeft(), to.bottomRight());
    }
    m_drag = Nothing;
}
void Grid::mouseDoubleClickEvent(QMouseEvent *event)
{
    const QPointF p = event->position();
    if (const int column = edgeAt(p); column >= 0) { // as wide as the longest text
        double widest = 24;
        const QFontMetricsF metrics(cellFont());
        for (int row = 0; row < std::min(m_book->used().height(), 5000); ++row)
            widest = std::max(widest,
                metrics.horizontalAdvance(m_book->shown(column, row)) * (m_book->styleOf(column, row).bold ? 1.08 : 1) + 20);
        m_book->setWidth(column, std::min(widest, 500.0));
    } else if (p.x() > headerWidth() && p.y() > headerHeight() && !m_picking) {
        emit editRequested();
    }
}
void Grid::hoverMoveEvent(QHoverEvent *event)
{
    const QPointF p = event->position();
    setCursor(edgeAt(p) >= 0                                  ? Qt::SplitHCursor
            : fillHandle().adjusted(-4, -4, 4, 4).contains(p) ? Qt::CrossCursor
                                                              : Qt::ArrowCursor);
}
void Grid::wheelEvent(QWheelEvent *event)
{
    QPointF by = event->pixelDelta().isNull() ? QPointF(event->angleDelta()) / 120 * RowHeight * 3 : QPointF(event->pixelDelta());
    if (event->modifiers() & Qt::ShiftModifier && !by.x())
        by = by.transposed();
    setContentX(m_x - by.x());
    setContentY(m_y - by.y());
}
void Grid::keyPressEvent(QKeyEvent *event)
{
    if (!hasActiveFocus()) // left over from the editor in the cell
        return event->ignore();
    const bool shift = event->modifiers() & Qt::ShiftModifier, control = event->modifiers() & Qt::ControlModifier;
    const int page = std::max(1, int((height() - headerHeight()) / RowHeight) - 1);
    const QSize used = m_book->used();
    switch (event->key()) {
    case Qt::Key_Left:
        return move(-1, 0, shift, control);
    case Qt::Key_Right:
        return move(1, 0, shift, control);
    case Qt::Key_Up:
        return move(0, -1, shift, control);
    case Qt::Key_Down:
        return move(0, 1, shift, control);
    case Qt::Key_PageUp:
        return move(0, -page, shift);
    case Qt::Key_PageDown:
        return move(0, page, shift);
    case Qt::Key_Home:
        return move(-MaxColumns, control ? -MaxRows : 0, shift);
    case Qt::Key_End:
        return move(std::max(0, used.width() - 1) - m_end.x(), control ? std::max(0, used.height() - 1) - m_end.y() : 0, shift);
    case Qt::Key_Tab:
        return move(1, 0);
    case Qt::Key_Backtab:
        return move(-1, 0);
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return move(0, shift ? -1 : 1);
    case Qt::Key_F2:
        emit editRequested();
        return;
    case Qt::Key_Delete:
    case Qt::Key_Backspace:
        emit deleteRequested();
        return;
    default:
        break;
    }
    const QString text = event->text();
    if (!text.isEmpty() && text[0].isPrint() && !control && !(event->modifiers() & Qt::MetaModifier))
        emit typed(text);
    else
        event->ignore();
}
void Grid::geometryChange(const QRectF &now, const QRectF &before)
{
    QQuickPaintedItem::geometryChange(now, before);
    emit scrolled();
}
