#include "ui/main_window/seasonal_opt_in_dialog.hpp"

#include <algorithm>
#include <functional>
#include <memory>

#include <QFontMetricsF>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include "core/string_utils.hpp"
#include "core/translator.hpp"
#include "ui/render/font_loader.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/theme_catalog.hpp"
#include "ui/theme_manager.hpp"
#include "ui/widgets/seasonal_overlay.hpp"
#include "ui/widgets/theme_preview.hpp"

namespace sky {

namespace {

constexpr int kOptInMaxWidth = 620;
constexpr int kPickerMaxWidth = 580;
constexpr qreal kRadius = 16;
constexpr int kPadding = 18;
constexpr int kGridGap = 8;
constexpr int kOptInColumns = 3;
constexpr int kOptInPreviewHeight = 94;
constexpr int kPickerPreviewHeight = 138;
constexpr int kLabelHeight = 18;
constexpr int kFrameMs = 40;
constexpr int kVirtualWidth = 750;
constexpr int kVirtualHeight = 392;

QString cssRgba(const QColor &c)
{
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(c.red())
        .arg(c.green())
        .arg(c.blue())
        .arg(QString::number(c.alphaF(), 'f', 3));
}

// Exact mirror of paintMain() geometry in theme_preview.cpp so drifts, divider props,
// and progress bar decorations align 1:1 with the preview background.
SeasonalOverlay::PreviewLayout makeMainPreviewLayout()
{
    SeasonalOverlay::PreviewLayout layout;
    layout.virtualSize = QSize(kVirtualWidth, kVirtualHeight);
    const qreal w = kVirtualWidth;
    const qreal h = kVirtualHeight;
    const qreal u = h / 50.0;

    const qreal areaTop = u * 3.4;
    const qreal areaHeight = h - areaTop;
    const qreal footerHeight = areaHeight * 0.30;
    const qreal footerTop = h - footerHeight;
    layout.footerTop = footerTop;

    const qreal drawerRight = w * 0.20;
    const qreal contentLeft = drawerRight + u * 3.0;
    const qreal contentRight = w - u * 3.0;
    const qreal contentWidth = contentRight - contentLeft;

    const qreal searchBottom = areaTop + u * 1.6 + u * 3.2;
    const qreal headingTop = searchBottom + u * 1.6;
    const qreal headingBottom = headingTop + u * 0.5 + u * 1.3;
    const qreal cardTop = headingBottom + u * 1.4;
    const qreal cardHeight = (footerTop - cardTop - u * 2.6) / 2.0;
    const qreal cardWidth = contentWidth - u * 1.6;
    layout.cardRects.emplace_back(contentLeft, cardTop, cardWidth, cardHeight);
    layout.cardRects.emplace_back(contentLeft, cardTop + cardHeight + u * 1.2, cardWidth,
                                  cardHeight);

    const qreal trackY = footerTop + footerHeight * 0.43;
    const qreal trackLeft = w * 0.16;
    const qreal trackWidth = w * 0.68;
    const qreal trackHeight = std::max<qreal>(1.5, u * 0.35);
    layout.progressGroove = QRectF(trackLeft, trackY - trackHeight / 2.0, trackWidth, trackHeight);
    layout.progressRatio = 0.42;

    const qreal centerX = w * 0.5;
    const qreal buttonHeight = u * 2.6;
    const qreal buttonWidth = w * 0.13;
    const qreal buttonY = h - u * 1.4 - buttonHeight;
    const qreal gap = u * 1.2;
    for (int i = 0; i < 3; ++i) {
        layout.buttonRects.emplace_back(centerX - buttonWidth * 1.5 - gap + i * (buttonWidth + gap),
                                        buttonY, buttonWidth, buttonHeight);
    }
    return layout;
}

class MiniThemeShot final : public QWidget {
public:
    MiniThemeShot(const ThemeDefinition &definition, const SeasonalOverlay::PreviewLayout &layout,
                  int previewHeight, bool selectable, QWidget *parent)
        : QWidget(parent),
          m_id(definition.id),
          m_name(toQString(trUtf8(fromQString(definition.name).c_str()))),
          m_previewHeight(previewHeight),
          m_selectable(selectable),
          m_light(composeTheme(definition, AppTheme::Light)),
          m_dark(composeTheme(definition, AppTheme::Dark)),
          m_overlay(std::make_unique<SeasonalOverlay>(definition.seasonalEffect, layout))
    {
        setFixedHeight(m_previewHeight + kLabelHeight + 8);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        if (m_selectable) {
            setCursor(Qt::PointingHandCursor);
        }
        connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] {
            m_cache = QPixmap();
            update();
        });
    }

    const QString &themeId() const { return m_id; }

    void setSelected(bool selected)
    {
        if (m_selected == selected) {
            return;
        }
        m_selected = selected;
        update();
    }

    void setCallbacks(std::function<void(const QString &)> onSelect,
                      std::function<void(const QString &)> onActivate)
    {
        m_onSelect = std::move(onSelect);
        m_onActivate = std::move(onActivate);
    }

    void advance(qreal dt)
    {
        if (m_overlay) {
            m_overlay->stepPreview(dt);
        }
        update();
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (m_selectable && event->button() == Qt::LeftButton && m_onSelect) {
            m_onSelect(m_id);
        }
        QWidget::mousePressEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (m_selectable && event->button() == Qt::LeftButton && m_onActivate) {
            m_onActivate(m_id);
        }
        QWidget::mouseDoubleClickEvent(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        const Theme &t = currentTheme();
        QPainter painter(this);
        preparePainter(painter);

        const qreal strokeW = m_selected ? 2.0 : 1.0;
        const qreal inset = strokeW * 0.5;
        const QRectF card = QRectF(rect()).adjusted(inset, inset, -inset, -inset);
        const QPainterPath cardPath = roundedPath(card, 10.0);
        painter.fillPath(cardPath, t.settings.cardFill);
        painter.setPen(QPen(m_selected ? m_dark.hoverColor : t.settings.cardBorder, strokeW));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(cardPath);

        const QRectF shot(4.0, 4.0, width() - 8.0, m_previewHeight);
        const qreal dpr = devicePixelRatioF();
        const QSize cacheSize = (shot.size() * dpr).toSize();
        if (!cacheSize.isEmpty() &&
            (m_cache.size() != cacheSize || !qFuzzyCompare(m_cache.devicePixelRatio(), dpr))) {
            m_cache = QPixmap(cacheSize);
            m_cache.setDevicePixelRatio(dpr);
            m_cache.fill(Qt::transparent);
            QPainter cp(&m_cache);
            preparePainter(cp);
            paintThemeSplitPreview(cp, QRectF(QPointF(0, 0), shot.size()), m_light, m_dark, 7.0,
                                   false, std::nullopt, PreviewScene::Main, {}, false);
        }
        if (!m_cache.isNull()) {
            painter.drawPixmap(shot.topLeft(), m_cache);
        }

        if (m_overlay) {
            m_overlay->paintPreview(painter, shot, 7.0, true);
        }

        const qreal labelTop = shot.bottom() + 2.0;
        painter.setPen(Qt::NoPen);
        painter.setBrush(m_dark.hoverColor);
        painter.drawEllipse(QPointF(12.0, labelTop + kLabelHeight * 0.5), 3.0, 3.0);

        const QFont font = FontLoader::font(m_selectable ? 12 : 11, QFont::DemiBold);
        painter.setFont(font);
        painter.setPen(t.fontColor);
        const qreal maxTextW = std::max<qreal>(0.0, width() - (m_selected ? 44.0 : 26.0));
        painter.drawText(QRectF(20.0, labelTop, maxTextW, kLabelHeight),
                         Qt::AlignVCenter | Qt::AlignLeft,
                         QFontMetricsF(font).elidedText(m_name, Qt::ElideRight, maxTextW));

        if (m_selected) {
            const QPointF badge(width() - 14.0, labelTop + kLabelHeight * 0.5);
            painter.setPen(Qt::NoPen);
            painter.setBrush(m_dark.hoverColor);
            painter.drawEllipse(badge, 6.5, 6.5);
            painter.setPen(QPen(Qt::white, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            QPainterPath check;
            check.moveTo(badge.x() - 3.0, badge.y() + 0.1);
            check.lineTo(badge.x() - 0.8, badge.y() + 2.3);
            check.lineTo(badge.x() + 3.2, badge.y() - 2.1);
            painter.drawPath(check);
        }
    }

private:
    QString m_id;
    QString m_name;
    int m_previewHeight;
    bool m_selectable = false;
    bool m_selected = false;
    Theme m_light;
    Theme m_dark;
    std::unique_ptr<SeasonalOverlay> m_overlay;
    QPixmap m_cache;
    std::function<void(const QString &)> m_onSelect;
    std::function<void(const QString &)> m_onActivate;
};

}  // namespace

SeasonalOptInDialog::SeasonalOptInDialog(QWidget *window)
    : Overlay(window),
      m_panel(new QWidget(this)),
      m_title(new QLabel(m_panel)),
      m_subtitle(new QLabel(m_panel)),
      m_grid(new QWidget(m_panel)),
      m_gridLayout(new QGridLayout(m_grid)),
      m_decline(new QPushButton(m_panel)),
      m_enable(new QPushButton(m_panel)),
      m_timer(new QTimer(this))
{
    m_title->setAlignment(Qt::AlignCenter);
    m_subtitle->setAlignment(Qt::AlignCenter);
    m_subtitle->setWordWrap(true);
    m_decline->setCursor(Qt::PointingHandCursor);
    m_enable->setCursor(Qt::PointingHandCursor);
    m_decline->setFixedHeight(34);
    m_enable->setFixedHeight(34);

    m_gridLayout->setContentsMargins(0, 0, 0, 0);
    m_gridLayout->setHorizontalSpacing(kGridGap);
    m_gridLayout->setVerticalSpacing(kGridGap);

    auto *buttons = new QHBoxLayout();
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(10);
    buttons->addStretch();
    buttons->addWidget(m_decline);
    buttons->addWidget(m_enable);
    buttons->addStretch();

    auto *column = new QVBoxLayout(m_panel);
    column->setContentsMargins(kPadding, kPadding, kPadding, kPadding);
    column->setSpacing(0);
    column->addWidget(m_title);
    column->addSpacing(4);
    column->addWidget(m_subtitle);
    column->addSpacing(10);
    column->addWidget(m_grid);
    column->addSpacing(12);
    column->addLayout(buttons);

    m_timer->setInterval(kFrameMs);
    connect(m_timer, &QTimer::timeout, this, &SeasonalOptInDialog::tick);

    applyTextAndStyles();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
            [this] { applyTextAndStyles(); });

    connect(m_enable, &QPushButton::clicked, this, [this] {
        if (m_pickerMode) {
            finishPicker(m_selectedId);
        } else {
            finish(true);
        }
    });
    connect(m_decline, &QPushButton::clicked, this, [this] {
        if (m_pickerMode) {
            finishPicker(QString());
        } else {
            finish(false);
        }
    });
    connect(this, &Overlay::closed, this, [this] {
        m_timer->stop();
        if (!m_answered) {
            m_answered = true;
            if (m_pickerMode) {
                emit themeChosen(QString(), m_shownIds);
            } else {
                emit decided(false);
            }
        }
    });
}

void SeasonalOptInDialog::applyTextAndStyles()
{
    if (m_pickerMode) {
        m_title->setText(tr("Choose a Seasonal Theme"));
        m_subtitle->setText(
            tr("Multiple seasonal themes are active right now. Pick the one you want to use — "
               "your previous theme will be restored when the season ends."));
        m_decline->setText(tr("Not now"));
        m_enable->setText(tr("Use Theme"));
    } else {
        m_title->setText(tr("New: Seasonal Themes"));
        m_subtitle->setText(
            tr("Celebrate holidays with themed colors, live effects, and interactive decorations. "
               "You can enable or disable this anytime in Settings → Themes."));
        m_decline->setText(tr("No thanks"));
        m_enable->setText(tr("Enable Seasonal Themes"));
    }

    const Theme &t = currentTheme();
    const QColor accent = t.hoverColor;
    const qreal luma = 0.299 * accent.redF() + 0.587 * accent.greenF() + 0.114 * accent.blueF();
    const QColor onAccent = luma > 0.62 ? QColor("#111827") : QColor("#ffffff");
    m_title->setStyleSheet(
        QStringLiteral("color: %1; font-size: 18px; font-weight: 700; background: transparent;")
            .arg(t.fontColor.name()));
    m_subtitle->setStyleSheet(
        QStringLiteral("color: %1; font-size: 12px; background: transparent;")
            .arg(t.settings.cardDescText.name()));
    m_decline->setStyleSheet(
        QStringLiteral("QPushButton { background: %1; color: %2; border: 1px solid %3;"
                       " border-radius: 9px; padding: 0 18px; font-size: 13px;"
                       " font-weight: 600; }"
                       " QPushButton:hover { background: %4; }")
            .arg(cssRgba(t.settings.cancelFill), cssRgba(t.settings.cancelText),
                 cssRgba(t.settings.cancelBorder), cssRgba(t.settings.subtleHoverFill)));
    m_enable->setStyleSheet(
        QStringLiteral("QPushButton { background: %1; color: %2; border: none;"
                       " border-radius: 9px; padding: 0 20px; font-size: 13px;"
                       " font-weight: 600; }"
                       " QPushButton:hover { background: %3; }")
            .arg(cssRgba(accent), cssRgba(onAccent), cssRgba(accent.lighter(112))));
}

void SeasonalOptInDialog::rebuildCards(const std::vector<ThemeDefinition> &themes, bool selectable,
                                       int previewHeight)
{
    while (QLayoutItem *item = m_gridLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    m_shots.clear();
    m_shownIds.clear();
    m_selectedId.clear();

    const int columns =
        selectable ? std::max(1, std::min(kOptInColumns, static_cast<int>(themes.size())))
                   : kOptInColumns;
    const SeasonalOverlay::PreviewLayout layout = makeMainPreviewLayout();
    m_shots.reserve(themes.size());
    m_shownIds.reserve(themes.size());

    for (std::size_t i = 0; i < themes.size(); ++i) {
        const int row = static_cast<int>(i) / columns;
        const int col = static_cast<int>(i) % columns;
        auto *shot = new MiniThemeShot(themes[i], layout, previewHeight, selectable, m_grid);
        if (selectable) {
            shot->setCallbacks([this](const QString &id) { selectCard(id); },
                               [this](const QString &id) {
                                   selectCard(id);
                                   finishPicker(id);
                               });
        }
        m_shots.push_back(shot);
        m_shownIds.push_back(themes[i].id);
        m_gridLayout->addWidget(shot, row, col);
    }

    if (selectable && !m_shownIds.empty()) {
        selectCard(m_shownIds.front());
    }
    const int cardHeight = previewHeight + kLabelHeight + 8;
    const int rows = static_cast<int>((themes.size() + columns - 1) / columns);
    m_grid->setFixedHeight(rows * cardHeight + std::max(0, rows - 1) * kGridGap);
    m_gridLayout->activate();
    m_grid->updateGeometry();
    m_panel->updateGeometry();
    if (auto *panelLayout = m_panel->layout()) {
        panelLayout->activate();
    }
}

void SeasonalOptInDialog::selectCard(const QString &themeId)
{
    m_selectedId = themeId;
    for (QWidget *shot : m_shots) {
        if (auto *mini = static_cast<MiniThemeShot *>(shot)) {
            mini->setSelected(mini->themeId() == themeId);
        }
    }
}

void SeasonalOptInDialog::present()
{
    m_pickerMode = false;
    m_answered = false;
    rebuildCards(seasonalThemes(), false, kOptInPreviewHeight);
    applyTextAndStyles();
    open();
    if (isVisible()) {
        m_timer->start();
    }
}

void SeasonalOptInDialog::presentPicker(const std::vector<ThemeDefinition> &themes)
{
    if (themes.empty()) {
        return;
    }
    m_pickerMode = true;
    m_answered = false;
    rebuildCards(themes, true, kPickerPreviewHeight);
    applyTextAndStyles();
    open();
    if (isVisible()) {
        m_timer->start();
    }
}

void SeasonalOptInDialog::tick()
{
    constexpr qreal kDt = kFrameMs / 1000.0;
    for (QWidget *shot : m_shots) {
        if (auto *mini = static_cast<MiniThemeShot *>(shot)) {
            mini->advance(kDt);
        }
    }
}

void SeasonalOptInDialog::showEvent(QShowEvent *event)
{
    Overlay::showEvent(event);
    if (!m_timer->isActive()) {
        m_timer->start();
    }
}

void SeasonalOptInDialog::hideEvent(QHideEvent *event)
{
    Overlay::hideEvent(event);
    m_timer->stop();
}

void SeasonalOptInDialog::finish(bool enable)
{
    if (m_answered) {
        return;
    }
    m_answered = true;
    m_timer->stop();
    close();
    emit decided(enable);
}

void SeasonalOptInDialog::finishPicker(const QString &themeId)
{
    if (m_answered) {
        return;
    }
    m_answered = true;
    m_timer->stop();
    const std::vector<QString> shown = m_shownIds;
    close();
    emit themeChosen(themeId, shown);
}

QColor SeasonalOptInDialog::dimColor() const
{
    return currentTheme().update.changelogDim;
}

ShadowSpec SeasonalOptInDialog::panelShadow() const
{
    return currentTheme().update.changelogShadow;
}

QRect SeasonalOptInDialog::panelGeometry() const
{
    const int maxW = m_pickerMode ? kPickerMaxWidth : kOptInMaxWidth;
    const int width = std::min(maxW, static_cast<int>(this->width() * 0.92));
    m_panel->setFixedWidth(width);
    int desiredH = m_panel->sizeHint().height();
    if (auto *layout = m_panel->layout()) {
        desiredH = layout->hasHeightForWidth() ? layout->totalHeightForWidth(width)
                                               : std::max(desiredH, layout->totalSizeHint().height());
    }
    const int height = std::min(static_cast<int>(this->height() * 0.92), desiredH);
    return QRect((this->width() - width) / 2, (this->height() - height) / 2, width, height);
}

void SeasonalOptInDialog::paintPanel(QPainter &painter, const QRectF &rect)
{
    const Theme &theme = currentTheme();
    const QPainterPath path = roundedPath(rect, kRadius);
    painter.fillPath(path, theme.confirmFill);
    painter.setPen(QPen(theme.update.changelogBorder, 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(path);
}

}  // namespace sky
