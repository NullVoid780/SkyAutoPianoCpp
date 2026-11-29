#include "ui/main_window/drop_overlay.hpp"

#include <QFontMetricsF>
#include <QPainter>
#include <QTimer>
#include <QVariantAnimation>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "core/translator.hpp"
#include "ui/render/backdrop_blur.hpp"
#include "ui/render/font_loader.hpp"
#include "ui/render/icon_cache.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/theme_manager.hpp"

namespace sky {

namespace {

constexpr int kEnterMs = 240;
constexpr int kExitMs = 180;
constexpr int kSettleMs = 360;
constexpr int kHoldMs = 720;
constexpr int kMarchMs = 1100;

constexpr qreal kBlurRadius = 16;
constexpr qreal kVeilAlpha = 0.74;
constexpr qreal kFrameInset = 12;
constexpr qreal kFrameTravel = 10;
constexpr qreal kFrameRadius = 18;
constexpr qreal kFrameStroke = 1.5;
constexpr qreal kDash = 5;
constexpr qreal kDashGap = 4;
constexpr qreal kFrameFillAlpha = 0.05;
constexpr qreal kContentRise = 12;

constexpr qreal kTileSize = 64;
constexpr qreal kTileRadius = 20;
constexpr int kGlyphSize = 28;
constexpr qreal kTilePulse = 0.08;
constexpr qreal kTileTintAlpha = 0.18;

constexpr int kTitlePx = 18;
constexpr int kBodyPx = 13;
constexpr int kChipPx = 11;
constexpr qreal kMaxTextWidth = 360;
constexpr qreal kTextPadding = 24;
constexpr qreal kTileGap = 18;
constexpr qreal kTitleGap = 6;
constexpr qreal kChipsGap = 16;
constexpr qreal kChipHeight = 24;
constexpr qreal kChipPadX = 10;
constexpr qreal kChipSpacing = 6;

constexpr std::array<const char *, 4> kFormatNames = {"JSON", "TXT", "SkySheet", "MIDI"};

QFont titleFont() {
    return FontLoader::font(kTitlePx, QFont::Bold);
}

QFont bodyFont() {
    return FontLoader::font(kBodyPx, QFont::Normal);
}

QFont chipFont() {
    return FontLoader::font(kChipPx, QFont::Medium);
}

qreal wrappedHeight(const QFont &font, qreal width, const QString &text) {
    return QFontMetricsF(font)
        .boundingRect(QRectF(0, 0, width, 1e6), Qt::TextWordWrap | Qt::AlignHCenter, text)
        .height();
}

QString readyTitle(int count) {
    if (count <= 0) {
        return tr("Drop to import");
    }
    return trCount(count, trNoop("Drop to import 1 sheet"), trNoop("Drop to import %1 sheets"));
}

QString importingTitle(int count) {
    return trCount(count, trNoop("Importing 1 sheet…"), trNoop("Importing %1 sheets…"));
}

void drawGlyph(QPainter &painter, const QRectF &tile, const QString &id, const QColor &color,
               qreal opacity, qreal dpr) {
    if (opacity <= 0.001) {
        return;
    }
    const QPixmap glyph = IconCache::pixmap(id, kGlyphSize, color, dpr);
    const QPointF origin(tile.center().x() - kGlyphSize / 2.0,
                         tile.center().y() - kGlyphSize / 2.0);
    painter.save();
    painter.setOpacity(painter.opacity() * opacity);
    painter.drawPixmap(origin, glyph);
    painter.restore();
}

}  // namespace

DropOverlay::DropOverlay(QWidget *window)
    : QWidget(window), m_window(window), m_presence(makeAnimation(&m_presenceValue)),
      m_tone(makeAnimation(&m_toneValue)), m_settle(makeAnimation(&m_settleValue)),
      m_march(makeAnimation(&m_marchValue)), m_hold(new QTimer(this)) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setFocusPolicy(Qt::NoFocus);

    m_march->setStartValue(0.0);
    m_march->setEndValue(kDash + kDashGap);
    m_march->setDuration(kMarchMs);
    m_march->setLoopCount(-1);

    connect(m_presence, &QVariantAnimation::finished, this, [this] {
        if (m_presented) {
            return;
        }
        hide();
        m_backdrop.reset();
        m_confirmed = false;
        m_settleValue = 0;
    });

    m_hold->setSingleShot(true);
    connect(m_hold, &QTimer::timeout, this, &DropOverlay::dismiss);
    hide();
}

DropOverlay::~DropOverlay() = default;

QVariantAnimation *DropOverlay::makeAnimation(qreal *value) {
    auto *animation = new QVariantAnimation(this);
    connect(animation, &QVariantAnimation::valueChanged, this, [this, value](const QVariant &v) {
        *value = v.toReal();
        update();
    });
    return animation;
}

void DropOverlay::animate(QVariantAnimation *animation, qreal from, qreal to, int durationMs,
                          Easing easing) {
    animation->stop();
    animation->setStartValue(from);
    animation->setEndValue(to);
    animation->setDuration(durationMs);
    animation->setEasingCurve(easingCurve(easing));
    animation->start();
}

void DropOverlay::syncMarch() {
    const bool marching = m_presented && m_mode == Mode::Ready && !m_confirmed;
    if (marching && m_march->state() != QAbstractAnimation::Running) {
        m_march->start();
    } else if (!marching) {
        m_march->stop();
    }
}

void DropOverlay::syncToWindow() {
    setGeometry(m_window->rect());
    if (m_backdrop) {
        m_backdrop->invalidate();
    }
    if (isVisible()) {
        raise();
    }
}

void DropOverlay::present(Mode mode, int sheetCount, bool skipsOtherFiles) {
    m_hold->stop();
    const bool fresh = !isVisible() || m_presenceValue <= 0.0;
    m_mode = mode;
    m_count = sheetCount;
    m_skipsOthers = skipsOtherFiles;
    m_confirmed = false;
    m_settle->stop();
    m_settleValue = 0;

    const qreal tone = mode == Mode::Rejected ? 1.0 : 0.0;
    if (fresh) {
        m_tone->stop();
        m_toneValue = tone;
    } else {
        animate(m_tone, m_toneValue, tone, kHoverMs, Easing::Ease);
    }

    if (!isVisible()) {
        setGeometry(m_window->rect());
        m_backdrop = std::make_unique<BackdropBlur>(this, kBlurRadius);
        m_backdrop->capture();
        show();
    }
    raise();
    m_presented = true;
    animate(m_presence, m_presenceValue, 1.0, kEnterMs, Easing::EaseOut);
    syncMarch();
    update();
}

void DropOverlay::confirm(int sheetCount) {
    if (!m_presented) {
        present(Mode::Ready, sheetCount, false);
    }
    m_count = sheetCount;
    m_confirmed = true;
    if (m_mode != Mode::Ready) {
        m_mode = Mode::Ready;
        animate(m_tone, m_toneValue, 0.0, kHoverMs, Easing::Ease);
    }
    animate(m_settle, m_settleValue, 1.0, kSettleMs, Easing::EaseOut);
    syncMarch();
    m_hold->start(kHoldMs);
}

void DropOverlay::dismiss() {
    m_hold->stop();
    if (!m_presented) {
        return;
    }
    m_presented = false;
    animate(m_presence, m_presenceValue, 0.0, kExitMs, Easing::Ease);
    syncMarch();
}

QString DropOverlay::title() const {
    if (m_mode == Mode::Rejected) {
        return tr("These files can't be imported");
    }
    return readyTitle(m_count);
}

QString DropOverlay::subtitle() const {
    if (m_mode == Mode::Rejected) {
        return tr("Drop sheet files in one of these formats.");
    }
    if (m_skipsOthers) {
        return tr("Files in other formats are skipped.");
    }
    return tr("Sheets are added to your library.");
}

void DropOverlay::paintEvent(QPaintEvent *) {
    if (BackdropBlur::isCapturing() || m_presenceValue <= 0.0) {
        return;
    }
    const Theme &theme = currentTheme();
    const qreal presence = std::clamp(m_presenceValue, 0.0, 1.0);
    const qreal settle = std::clamp(m_settleValue, 0.0, 1.0);
    const qreal dpr = devicePixelRatioF();

    QPainter painter(this);
    preparePainter(painter);
    painter.setOpacity(presence);
    if (m_backdrop) {
        painter.drawPixmap(0, 0, m_backdrop->pixmap());
    }
    painter.fillRect(rect(), withAlpha(theme.background, kVeilAlpha));

    const QColor tone = blend(theme.hoverColor, theme.errorColor, m_toneValue);
    const qreal inset = kFrameInset + (1.0 - presence) * kFrameTravel;
    const QRectF frame = QRectF(rect()).adjusted(inset, inset, -inset, -inset);
    const QRectF stroke =
        frame.adjusted(kFrameStroke / 2, kFrameStroke / 2, -kFrameStroke / 2, -kFrameStroke / 2);
    painter.fillPath(roundedPath(frame, kFrameRadius),
                     withAlpha(tone, kFrameFillAlpha * (1.0 + settle)));

    painter.setBrush(Qt::NoBrush);
    if (settle < 1.0) {
        QPen dashed(withAlpha(tone, 0.7), kFrameStroke, Qt::CustomDashLine, Qt::RoundCap);
        dashed.setDashPattern({kDash, kDashGap});
        dashed.setDashOffset(-m_marchValue);
        painter.save();
        painter.setOpacity(painter.opacity() * (1.0 - settle));
        painter.setPen(dashed);
        painter.drawPath(roundedPath(stroke, kFrameRadius));
        painter.restore();
    }
    if (settle > 0.0) {
        painter.save();
        painter.setOpacity(painter.opacity() * settle);
        painter.setPen(QPen(withAlpha(tone, 0.8), kFrameStroke));
        painter.drawPath(roundedPath(stroke, kFrameRadius));
        painter.restore();
    }

    const qreal textWidth =
        std::max(120.0, std::min(kMaxTextWidth, frame.width() - kTextPadding * 2));
    const QString before = title();
    const QString after = importingTitle(m_count);
    const QString body = subtitle();
    const qreal titleHeight =
        std::max(wrappedHeight(titleFont(), textWidth, before),
                 m_confirmed ? wrappedHeight(titleFont(), textWidth, after) : 0.0);
    const qreal bodyHeight = wrappedHeight(bodyFont(), textWidth, body);
    const qreal total =
        kTileSize + kTileGap + titleHeight + kTitleGap + bodyHeight + kChipsGap + kChipHeight;
    const qreal rise = (1.0 - presence) * kContentRise;
    qreal y = frame.center().y() - total / 2.0 + rise;
    const qreal centerX = frame.center().x();

    const qreal pulse = 1.0 + kTilePulse * std::sin(std::numbers::pi * settle);
    const qreal tileSize = kTileSize * pulse;
    const QRectF tile(centerX - tileSize / 2.0, y + (kTileSize - tileSize) / 2.0, tileSize,
                      tileSize);
    painter.fillPath(roundedPath(tile, kTileRadius * pulse),
                     blend(withAlpha(tone, kTileTintAlpha), tone, settle));
    const qreal idle = 1.0 - settle;
    drawGlyph(painter, tile, QStringLiteral("download"), theme.hoverColor,
              idle * (1.0 - m_toneValue), dpr);
    drawGlyph(painter, tile, QStringLiteral("exclamation-triangle"), theme.errorColor,
              idle * m_toneValue, dpr);
    drawGlyph(painter, tile, QStringLiteral("check-lg"), theme.accent.white, settle, dpr);
    y += kTileSize + kTileGap;

    const QRectF titleRect(centerX - textWidth / 2.0, y, textWidth, titleHeight);
    const int textFlags = Qt::TextWordWrap | Qt::AlignHCenter | Qt::AlignTop;
    painter.setFont(titleFont());
    painter.setPen(theme.fontColor);
    painter.save();
    painter.setOpacity(painter.opacity() * (m_confirmed ? idle : 1.0));
    painter.drawText(titleRect, textFlags, before);
    painter.restore();
    if (m_confirmed) {
        painter.save();
        painter.setOpacity(painter.opacity() * settle);
        painter.drawText(titleRect, textFlags, after);
        painter.restore();
    }
    y += titleHeight + kTitleGap;

    painter.setFont(bodyFont());
    painter.setPen(withAlpha(theme.fontColor, 0.68));
    painter.drawText(QRectF(centerX - textWidth / 2.0, y, textWidth, bodyHeight), textFlags, body);
    y += bodyHeight + kChipsGap;

    const QFontMetricsF chipMetrics(chipFont());
    std::array<qreal, kFormatNames.size()> chipWidths{};
    qreal rowWidth = kChipSpacing * static_cast<qreal>(kFormatNames.size() - 1);
    for (std::size_t i = 0; i < kFormatNames.size(); ++i) {
        chipWidths[i] =
            std::ceil(chipMetrics.horizontalAdvance(QString::fromLatin1(kFormatNames[i]))) +
            kChipPadX * 2;
        rowWidth += chipWidths[i];
    }
    painter.save();
    painter.setOpacity(painter.opacity() * idle);
    painter.setFont(chipFont());
    qreal x = centerX - rowWidth / 2.0;
    for (std::size_t i = 0; i < kFormatNames.size(); ++i) {
        const QRectF chip(x, y, chipWidths[i], kChipHeight);
        paintPill(painter, chip, withAlpha(theme.fontColor, 0.07));
        painter.setPen(withAlpha(theme.fontColor, 0.72));
        painter.drawText(chip, Qt::AlignCenter, QString::fromLatin1(kFormatNames[i]));
        x += chipWidths[i] + kChipSpacing;
    }
    painter.restore();
}

}  // namespace sky
