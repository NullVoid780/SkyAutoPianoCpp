#include "ui/settings_window/setting_card.hpp"

#include <QComboBox>
#include <QAbstractButton>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

#include "ui/render/icon_cache.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/render/shadow_painter.hpp"
#include "ui/theme_manager.hpp"

namespace sky {

namespace {

constexpr int kPadding = 20;
constexpr int kTile = 44;
constexpr qreal kTileRadius = 10;
constexpr int kGlyph = 20;
constexpr int kTextGap = 16;
constexpr int kTitleGap = 4;
constexpr int kWarningGap = 8;
constexpr int kSelectMargin = 14;
constexpr qreal kLift = 0;

}  // namespace

SettingCard::SettingCard(const QString &iconId, const QString &title, const QString &description, QWidget *control,
                         Variant variant, QWidget *parent)
    : CardFrame(kLift, 0, true, parent), m_iconId(iconId), m_variant(variant), m_warning(new QLabel(this))
{
    setPadding(QMargins(kPadding, kPadding, kPadding, kPadding));

    auto *titleLabel = new QLabel(title, this);
    titleLabel->setObjectName(QStringLiteral("SettingTitle"));
    m_title = titleLabel;
    auto *descriptionLabel = new QLabel(this);
    descriptionLabel->setObjectName(QStringLiteral("SettingDescription"));
    descriptionLabel->setTextFormat(Qt::RichText);
    descriptionLabel->setWordWrap(true);
    descriptionLabel->setText(QStringLiteral("<div style=\"line-height:20px\">%1</div>").arg(description));
    m_warning->setObjectName(QStringLiteral("SettingWarning"));
    m_warning->setWordWrap(true);
    m_warning->hide();

    auto *copy = new QVBoxLayout();
    copy->setSpacing(0);
    copy->addWidget(titleLabel);
    copy->addSpacing(kTitleGap);
    copy->addWidget(descriptionLabel);
    copy->addWidget(m_warning);
    m_warning->setContentsMargins(0, kWarningGap, 0, 0);

    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    row->addSpacing(kTile + kTextGap);
    row->addLayout(copy, 1);
    if (control) {
        control->setParent(this);
        const auto *button = qobject_cast<QAbstractButton *>(control);
        if (control->accessibleName().isEmpty() && !(button && !button->text().isEmpty())) {
            control->setAccessibleName(title);
            control->setAccessibleDescription(description);
        }
        if (qobject_cast<QComboBox *>(control)) {
            row->addSpacing(kSelectMargin);
        }
        row->addWidget(control, 0, Qt::AlignVCenter);
    }
    setMinimumHeight(kTile + kPadding * 2 + static_cast<int>(kLift));
}

void SettingCard::setWarningText(const QString &text)
{
    m_warning->setText(text);
    m_warning->setVisible(!text.isEmpty());
}

void SettingCard::setModified(bool modified)
{
    if (m_modified != modified) {
        m_modified = modified;
        update();
    }
}

std::vector<ShadowSpec> SettingCard::hoverShadows() const
{
    return {};
}

void SettingCard::paintCard(QPainter &painter, const QRectF &body, qreal hover)
{
    const Theme &theme = currentTheme();
    const SettingsPalette &s = theme.settings;
    const QRectF frame = body.adjusted(0.5, 0.5, -0.5, -0.5);
    const QPainterPath path = roundedPath(frame, 12);
    const bool warning = m_variant == Variant::Warning;
    painter.fillPath(path, warning ? s.warnFillStart : s.cardFill);
    painter.setPen(QPen(warning ? s.warnBorder : blend(s.cardBorder, s.cardHoverBorder, hover), 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(path);

    const QRectF tile(body.left() + kPadding, body.center().y() - kTile / 2.0, kTile, kTile);
    painter.fillPath(roundedPath(tile, kTileRadius), warning ? s.warnTileStart : s.subtleFill);
    painter.drawPixmap(QPointF(tile.center().x() - kGlyph / 2.0, tile.center().y() - kGlyph / 2.0),
                       IconCache::pixmap(m_iconId, kGlyph, warning ? s.tileGlyph : theme.fontColor,
                                         devicePixelRatioF()));
    if (m_modified && m_title) {
        const QRect titleRect = m_title->geometry();
        const int textW = m_title->fontMetrics().horizontalAdvance(m_title->text());
        const qreal dotX = titleRect.left() + textW + 11.0;
        const qreal dotY = titleRect.center().y();
        painter.setPen(Qt::NoPen);
        painter.setBrush(s.warnText);
        painter.drawEllipse(QRectF(dotX - 4.0, dotY - 4.0, 8.0, 8.0));
    }
}

}  // namespace sky
