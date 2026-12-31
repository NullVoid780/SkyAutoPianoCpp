#include "ui/settings_window/save_button.hpp"

#include <QFocusEvent>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QPainter>

#include "core/translator.hpp"
#include "ui/core/hover_tracker.hpp"
#include "ui/render/font_loader.hpp"
#include "ui/render/icon_cache.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/render/shadow_painter.hpp"
#include "ui/theme_manager.hpp"

namespace sky {

namespace {

constexpr int kGlyph = 16;
constexpr int kPadX = 18;
constexpr int kGap = 8;
constexpr int kShadowX = 8;
constexpr int kShadowY = 4;

QFont labelFont()
{
    return FontLoader::font(14, QFont::DemiBold);
}

}  // namespace

SaveButton::SaveButton(QWidget *parent)
    : QAbstractButton(parent), m_hover(new HoverTracker(this, kHoverSlowMs, Easing::Ease))
{
    setText(tr("Save"));
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setToolTip(tr("Save (Ctrl+S)"));
    setAccessibleName(tr("Save"));
    setFixedSize(sizeHint());
    connect(m_hover, &HoverTracker::changed, this, [this] {
        update();
        emit bodyMoved();
    });
    connect(this, &QAbstractButton::pressed, this, [this] {
        update();
        emit bodyMoved();
    });
    connect(this, &QAbstractButton::released, this, [this] {
        update();
        emit bodyMoved();
    });
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] { update(); });
}

QSize SaveButton::sizeHint() const
{
    const int textW = QFontMetrics(labelFont()).horizontalAdvance(text()) + 6;
    return QSize(kShadowX * 2 + kPadX * 2 + kGlyph + kGap + textW,
                 kHeight + kLift + kShadowY * 2);
}

QRectF SaveButton::bodyRect() const
{
    const qreal lift = isDown() ? 0.0 : kLift * m_hover->progress();
    return QRectF(kShadowX, kLift - lift + kShadowY, width() - kShadowX * 2, kHeight);
}

bool SaveButton::hitButton(const QPoint &pos) const
{
    return bodyRect().contains(QPointF(pos));
}

void SaveButton::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        click();
        return;
    }
    QAbstractButton::keyPressEvent(event);
}

void SaveButton::focusInEvent(QFocusEvent *event)
{
    m_keyboardFocus =
        event->reason() == Qt::TabFocusReason || event->reason() == Qt::BacktabFocusReason;
    QAbstractButton::focusInEvent(event);
}

void SaveButton::focusOutEvent(QFocusEvent *event)
{
    m_keyboardFocus = false;
    QAbstractButton::focusOutEvent(event);
}

void SaveButton::paintEvent(QPaintEvent *)
{
    const Theme &theme = currentTheme();
    const SettingsPalette &s = theme.settings;
    QPainter painter(this);
    preparePainter(painter);
    const QRectF body = bodyRect();
    const qreal radius = body.height() / 2.0;
    ShadowPainter::paint(painter, body, radius, theme.shadowPopover);
    painter.fillPath(roundedPath(body, radius), s.saveStart);

    const qreal iconLeft = body.left() + kPadX;
    painter.drawPixmap(QPointF(iconLeft, body.center().y() - kGlyph / 2.0),
                       IconCache::pixmap(QStringLiteral("floppy"), kGlyph, theme.accent.white,
                                         devicePixelRatioF()));
    painter.setFont(labelFont());
    painter.setPen(theme.accent.white);
    painter.drawText(body.adjusted(kPadX + kGlyph + kGap, 0, -kPadX, 0),
                     Qt::AlignVCenter | Qt::AlignLeft, text());
    if (hasFocus() && m_keyboardFocus) {
        paintFocusRing(painter, body.adjusted(3, 3, -3, -3), radius - 3, theme.accent.white);
    }
}

}  // namespace sky
