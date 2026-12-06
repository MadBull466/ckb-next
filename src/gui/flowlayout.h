#ifndef FLOWLAYOUT_H
#define FLOWLAYOUT_H

#include <QLayout>
#include <QList>

// Lays out its items left to right and moves the ones that do not fit onto the next line,
// like words in a paragraph. Used for the Darkstar light settings on the Lighting tab.
class FlowLayout : public QLayout {
public:
    // horizontalGap: space between items on a line; verticalGap: space between lines
    FlowLayout(int horizontalGap, int verticalGap);
    ~FlowLayout() override;

    void addItem(QLayoutItem* item) override;
    int count() const override;
    QLayoutItem* itemAt(int index) const override;
    QLayoutItem* takeAt(int index) override;

    Qt::Orientations expandingDirections() const override;
    bool hasHeightForWidth() const override;
    int heightForWidth(int width) const override;
    QSize minimumSize() const override;
    QSize sizeHint() const override;
    void setGeometry(const QRect& rect) override;

private:
    // Places the items in rect (only measures when apply is false) and returns the height used
    int arrange(const QRect& rect, bool apply) const;

    QList<QLayoutItem*> items;
    int hGap, vGap;
};

#endif // FLOWLAYOUT_H
