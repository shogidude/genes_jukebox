// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <QtWidgets>

namespace gene {
// A small action row that grows vertically when buttons no longer fit.
class WrapLayout : public QLayout {
public:
  explicit WrapLayout(QWidget *parent) : QLayout(parent) {
    setContentsMargins(8, 8, 8, 12);
    setSpacing(6);
  }
  ~WrapLayout() override {
    while (auto item = takeAt(0))
      delete item;
  }
  void addItem(QLayoutItem *item) override { items << item; }
  int count() const override { return items.size(); }
  QLayoutItem *itemAt(int index) const override { return items.value(index); }
  QLayoutItem *takeAt(int index) override {
    return index >= 0 && index < items.size() ? items.takeAt(index) : nullptr;
  }
  Qt::Orientations expandingDirections() const override { return {}; }
  bool hasHeightForWidth() const override { return true; }
  int heightForWidth(int width) const override {
    return arrange(QRect(0, 0, width, 0), false);
  }
  QSize minimumSize() const override {
    QSize size;
    for (auto item : items)
      if (!item->isEmpty())
        size = size.expandedTo(item->minimumSize());
    auto margins = contentsMargins();
    return size + QSize(margins.left() + margins.right(),
                        margins.top() + margins.bottom());
  }
  QSize sizeHint() const override { return minimumSize(); }
  void setGeometry(const QRect &rect) override {
    QLayout::setGeometry(rect);
    const int required = arrange(rect, true);
    if (parentWidget() && parentWidget()->minimumHeight() != required)
      parentWidget()->setMinimumHeight(required);
  }

private:
  QList<QLayoutItem *> items;
  int arrange(const QRect &outer, bool place) const {
    auto margins = contentsMargins();
    auto rect = outer.adjusted(margins.left(), margins.top(), -margins.right(),
                               -margins.bottom());
    int x = rect.x(), y = rect.y(), rowHeight = 0;
    for (auto item : items) {
      if (item->isEmpty())
        continue;
      const auto size = item->sizeHint();
      if (x > rect.x() && x + size.width() > rect.right() + 1) {
        x = rect.x();
        y += rowHeight + spacing();
        rowHeight = 0;
      }
      if (place)
        item->setGeometry(QRect(QPoint(x, y), size));
      x += size.width() + spacing();
      rowHeight = qMax(rowHeight, size.height());
    }
    return y - rect.y() + rowHeight + margins.top() + margins.bottom();
  }
};
} // namespace gene
