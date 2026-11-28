#include "ui/main_window/expandable_search.hpp"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QPainter>

#include <algorithm>

#include "core/translator.hpp"
#include "ui/animation/horizontal_expand.hpp"
#include "ui/core/easing.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/theme_manager.hpp"
#include "ui/widgets/icon_button.hpp"
#include "ui/widgets/search_field.hpp"

namespace sky {

namespace {

constexpr int kBarHeight = 38;
constexpr int kCollapsedWidth = 38;
constexpr int kMinExpandedWidth = 180;
constexpr qreal kRadius = 10.0;

}  // namespace

ExpandableSearch::ExpandableSearch(QWidget *parent)
    : QWidget(parent),
      m_trigger(new IconButton(QStringLiteral("search"), 15, QSize(kCollapsedWidth, kBarHeight),
                               IconButtonStyle{[] { return currentTheme().searchIcon; },
                                               [] { return currentTheme().hoverColor; },
                                               {},
                                               {},
                                               kRadius,
                                               0,
                                               kHoverMs},
                               this)),
      m_field(new SearchField(this)),
      m_clear(new IconButton(QStringLiteral("x"), 16, QSize(28, 28),
                             IconButtonStyle{[] { return currentTheme().searchIcon; },
                                             [] { return currentTheme().fontColor; },
                                             {},
                                             {},
                                             6,
                                             0,
                                             kHoverFastMs},
                             this)),
      m_expand(
          new HorizontalExpand(this, kCollapsedWidth, m_expandedWidth, kHeaderExpandMs, this)) {
    setFixedHeight(kBarHeight);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    m_trigger->setToolTip(tr("Search"));
    m_trigger->setAccessibleName(tr("Search"));

    m_field->setTrailingActionVisible(false);
    m_field->setFixedHeight(kBarHeight);
    m_field->installEventFilter(this);

    m_clear->setToolTip(tr("Close"));
    m_clear->setAccessibleName(tr("Close"));

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_trigger);
    layout->addWidget(m_field, 1);
    layout->addWidget(m_clear);

    connect(m_trigger, &QAbstractButton::clicked, this, [this] { expand(true); });
    connect(m_clear, &QAbstractButton::clicked, this, [this] {
        if (!m_field->text().isEmpty()) {
            m_field->clear();
            m_field->setFocus(Qt::MouseFocusReason);
        } else {
            collapse(true);
        }
    });
    connect(m_field, &QLineEdit::textChanged, this, [this](const QString &value) {
        if (!value.isEmpty() && !isExpanded()) {
            expand(false);
        }
        updateTrailingAction();
        emit textChanged(value);
    });
    connect(m_expand, &HorizontalExpand::progressChanged, this, [this] {
        syncIconAndField();
        update();
    });
    connect(m_expand, &HorizontalExpand::finished, this, [this](bool expanded) {
        syncIconAndField();
        emit expandedChanged(expanded);
        update();
    });
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] { update(); });

    syncIconAndField();
}

void ExpandableSearch::setExpandedWidth(int width) {
    m_expandedWidth = std::max(kMinExpandedWidth, width);
    m_expand->setRange(kCollapsedWidth, m_expandedWidth);
}

void ExpandableSearch::expand(bool focusField) {
    m_expand->setExpanded(true, true);
    syncIconAndField();
    if (focusField) {
        m_field->setFocus(Qt::ShortcutFocusReason);
        m_field->selectAll();
    }
    update();
}

void ExpandableSearch::collapse(bool animated) {
    if (!m_field->text().isEmpty()) {
        m_field->clear();
    }
    m_field->clearFocus();
    m_expand->setExpanded(false, animated);
    syncIconAndField();
    update();
}

bool ExpandableSearch::isExpanded() const {
    return m_expand->isExpanded();
}

bool ExpandableSearch::hasSearchFocus() const {
    return isExpanded() && m_field->hasFocus();
}

QString ExpandableSearch::text() const {
    return m_field->text();
}

void ExpandableSearch::setText(const QString &text) {
    m_field->setText(text);
    if (!text.isEmpty() && !isExpanded()) {
        m_expand->setExpanded(true, false);
        syncIconAndField();
    } else if (text.isEmpty() && isExpanded() && !m_field->hasFocus()) {
        m_expand->setExpanded(false, false);
        syncIconAndField();
    }
}

void ExpandableSearch::setPlaceholderText(const QString &text) {
    m_field->setPlaceholderText(text);
}

QSize ExpandableSearch::sizeHint() const {
    return QSize(m_expand->currentWidth(), kBarHeight);
}

void ExpandableSearch::syncIconAndField() {
    const bool showField = m_expand->isExpanded() || m_expand->progress() > 0.15;
    const bool showClear = showField && m_expand->progress() > 0.55;
    m_trigger->setVisible(!showField);
    m_field->setVisible(showField);
    m_clear->setVisible(showClear);
    if (layout()) {
        layout()->setContentsMargins(0, 0, showClear ? 6 : 0, 0);
    }
}

void ExpandableSearch::updateTrailingAction() {
    m_clear->setToolTip(m_field->text().isEmpty() ? tr("Close") : tr("Close"));
}

void ExpandableSearch::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    preparePainter(painter);
    const Theme &theme = currentTheme();
    const QRectF area = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const QPainterPath path = roundedPath(area, kRadius);
    painter.fillPath(path, theme.searchBg);
    painter.setPen(QPen(hasSearchFocus() ? theme.hoverColor : theme.neutralBorder, 1.0));
    painter.drawPath(path);
}

bool ExpandableSearch::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m_field) {
        if (event->type() == QEvent::KeyPress) {
            auto *key = static_cast<QKeyEvent *>(event);
            if (key->key() == Qt::Key_Escape) {
                collapse(true);
                if (parentWidget()) {
                    parentWidget()->setFocus(Qt::OtherFocusReason);
                }
                return true;
            }
        } else if (event->type() == QEvent::FocusIn) {
            update();
        } else if (event->type() == QEvent::FocusOut) {
            if (m_field->text().isEmpty() && !m_clear->underMouse()) {
                m_expand->setExpanded(false, true);
                syncIconAndField();
            }
            update();
        }
    }
    return QWidget::eventFilter(watched, event);
}

}  // namespace sky
