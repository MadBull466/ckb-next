#include "flowlayout.h"
#include <QWidget>

FlowLayout::FlowLayout(int horizontalGap, int verticalGap) :
    QLayout(), hGap(horizontalGap), vGap(verticalGap) {
    setContentsMargins(0, 0, 0, 0);
}

FlowLayout::~FlowLayout(){
    while(QLayoutItem* item = takeAt(0))
        delete item;
}

void FlowLayout::addItem(QLayoutItem* item){
    items.append(item);
}

int FlowLayout::count() const {
    return items.size();
}

QLayoutItem* FlowLayout::itemAt(int index) const {
    return items.value(index);
}

QLayoutItem* FlowLayout::takeAt(int index){
    return index >= 0 && index < items.size() ? items.takeAt(index) : nullptr;
}

Qt::Orientations FlowLayout::expandingDirections() const {
    return {};
}

bool FlowLayout::hasHeightForWidth() const {
    return true;
}

int FlowLayout::heightForWidth(int width) const {
    return arrange(QRect(0, 0, width, 0), false);
}

QSize FlowLayout::minimumSize() const {
    // As narrow as the widest item, with every item on its own line
    QSize size;
    for(const QLayoutItem* item : items)
        size = size.expandedTo(item->minimumSize());
    const QMargins m = contentsMargins();
    return size + QSize(m.left() + m.right(), m.top() + m.bottom());
}

QSize FlowLayout::sizeHint() const {
    // Preferably everything on one line
    int width = 0, height = 0;
    for(const QLayoutItem* item : items){
        if(item->isEmpty())
            continue;
        const QSize hint = item->sizeHint();
        width += (width ? hGap : 0) + hint.width();
        height = qMax(height, hint.height());
    }
    const QMargins m = contentsMargins();
    return QSize(width + m.left() + m.right(), height + m.top() + m.bottom());
}

void FlowLayout::setGeometry(const QRect& rect){
    QLayout::setGeometry(rect);
    arrange(rect, true);
}

int FlowLayout::arrange(const QRect& rect, bool apply) const {
    const QRect area = rect.marginsRemoved(contentsMargins());
    int x = area.x(), y = area.y(), lineHeight = 0;
    for(QLayoutItem* item : items){
        if(item->isEmpty())
            continue;
        const QSize hint = item->sizeHint();
        // Start a new line when this item would cross the right edge (never for the first)
        if(x > area.x() && x + hint.width() > area.right() + 1){
            x = area.x();
            y += lineHeight + vGap;
            lineHeight = 0;
        }
        if(apply)
            item->setGeometry(QRect(QPoint(x, y), hint));
        x += hint.width() + hGap;
        lineHeight = qMax(lineHeight, hint.height());
    }
    const QMargins m = contentsMargins();
    return y + lineHeight - rect.y() + m.bottom();
}
