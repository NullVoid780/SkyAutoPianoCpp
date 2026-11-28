#include "ui/main_window/store_pagination.hpp"

#include <QHBoxLayout>
#include <QPushButton>

#include <algorithm>

#include "core/translator.hpp"

namespace sky {

namespace {

constexpr int kGap = 4;

}  // namespace

StorePagination::StorePagination(QWidget *parent) : QWidget(parent), m_row(new QHBoxLayout(this)) {
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_row->setContentsMargins(0, 0, 0, 0);
    m_row->setSpacing(kGap);
}

std::pair<int, int> StorePagination::pageWindow(int current, int total) {
    current = std::min(current, total);
    int start = std::max(1, current - 2);
    const int end = std::min(total, start + 4);
    start = std::max(1, end - 4);
    return {start, end};
}

void StorePagination::setPages(int current, int total, bool busy) {
    while (QLayoutItem *item = m_row->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    setVisible(total > 1);
    if (total <= 1) {
        return;
    }
    current = std::min(current, total);
    const auto addButton = [this](const QString &label, const QString &tip, int page, bool enabled,
                                  bool active) {
        auto *button = new QPushButton(label, this);
        button->setObjectName(active ? QStringLiteral("PageButtonActive")
                                     : QStringLiteral("PageButton"));
        button->setEnabled(enabled);
        button->setCursor(Qt::PointingHandCursor);
        if (!tip.isEmpty()) {
            button->setToolTip(tip);
            button->setAccessibleName(tip);
        }
        connect(button, &QPushButton::clicked, this, [this, page] { emit pageRequested(page); });
        m_row->addWidget(button);
    };
    addButton(QStringLiteral("\u2039"), tr("Prev"), current - 1, !busy && current > 1, false);
    const auto [start, end] = pageWindow(current, total);
    for (int page = start; page <= end; ++page) {
        addButton(QString::number(page), {}, page, !busy && page != current, page == current);
    }
    addButton(QStringLiteral("\u203A"), tr("Next"), current + 1, !busy && current < total, false);
}

}  // namespace sky
