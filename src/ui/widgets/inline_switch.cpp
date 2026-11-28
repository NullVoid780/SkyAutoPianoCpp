#include "ui/widgets/inline_switch.hpp"

#include <QFontMetricsF>
#include <QPainter>
#include <QSignalBlocker>
#include <QVariantAnimation>

#include "core/translator.hpp"
#include "ui/core/easing.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/render/shadow_painter.hpp"
#include "ui/theme_manager.hpp"

namespace sky {

namespace {

constexpr qreal kPadX = 4;
constexpr qreal kTrackWidth = 26;
constexpr qreal kTrackHeight = 16;
constexpr qreal kKnob = 12;
constexpr qreal kKnobInset = (kTrackHeight - kKnob) / 2.0;
constexpr qreal kKnobTravel = kTrackWidth - kKnob - kKnobInset * 2.0;
constexpr qreal kTrackGap = 8;
constexpr qreal kStateWidth = 30;
constexpr int kHeight = 24;

QFont switchFont(bool bold) {
    QFont font(QStringLiteral("Arial"));
    font.setPixelSize(12);
    font.setBold(bold);
    return font;
}

qreal textGap() {
    return 0.3 * 12;
}

}  // namespace

InlineSwitch::InlineSwitch(const QString &label, QWidget *parent)
    : QAbstractButton(parent), m_animation(new QVariantAnimation(this)) {
    setText(label);
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    m_animation->setDuration(kLongPressKnobMs);
    m_animation->setEasingCurve(easingCurve(Easing::EaseOut));
    connect(m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        m_position = value.toReal();
        update();
    });
}

QSize InlineSwitch::sizeHint() const {
    const qreal textWidth = QFontMetricsF(switchFont(false)).horizontalAdvance(text());
    return QSize(qCeil(kPadX * 2 + kTrackWidth + kTrackGap + textWidth + textGap() + kStateWidth),
                 kHeight);
}

void InlineSwitch::setCheckedSilently(bool checked) {
    if (m_userToggling && isChecked() == checked) {
        return;
    }
    const QSignalBlocker blocker(this);
    const bool sameState = (isChecked() == checked);
    setChecked(checked);
    if (sameState && m_animation->state() == QAbstractAnimation::Running) {
        return;
    }
    m_animation->stop();
    m_position = checked ? 1.0 : 0.0;
    update();
}

void InlineSwitch::checkStateSet() {
    if (!m_userToggling) {
        animate();
    }
}

void InlineSwitch::nextCheckState() {
    m_userToggling = true;
    QAbstractButton::nextCheckState();
    m_userToggling = false;
    animate();
}

void InlineSwitch::animate() {
    m_animation->stop();
    m_animation->setStartValue(m_position);
    m_animation->setEndValue(isChecked() ? 1.0 : 0.0);
    m_animation->start();
}

void InlineSwitch::paintEvent(QPaintEvent *) {
    const Theme &theme = currentTheme();
    QPainter painter(this);
    preparePainter(painter);

    const qreal top = (height() - kTrackHeight) / 2.0;
    const QRectF track(kPadX, top, kTrackWidth, kTrackHeight);
    paintPill(painter, track, blend(theme.switchTrackOff, theme.hoverColor, m_position));

    const QRectF knob(kPadX + kKnobInset + kKnobTravel * m_position, top + kKnobInset, kKnob,
                      kKnob);
    for (const ShadowSpec &shadow :
         {ShadowSpec{1, {0, 3}, withAlpha(theme.switchKnobShadow, 0.5)},
          ShadowSpec{2, {0, 2}, theme.switchKnobShadow},
          ShadowSpec{3, {0, 3}, withAlpha(theme.switchKnobShadow, 0.5)}}) {
        ShadowPainter::paint(painter, knob, kKnob / 2.0, shadow);
    }
    paintPill(painter, knob, theme.switchKnob);

    painter.setFont(switchFont(false));
    painter.setPen(theme.footerText);
    const qreal textLeft = kPadX + kTrackWidth + kTrackGap;
    const qreal textWidth = QFontMetricsF(painter.font()).horizontalAdvance(text());
    const QRectF textRect(textLeft, top, textWidth + 1, kTrackHeight);
    painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, text());

    const QRectF stateRect(textLeft + textWidth + textGap(), 0, kStateWidth, height());
    painter.save();
    painter.setClipRect(stateRect);
    painter.setFont(switchFont(true));
    QColor offColor = theme.footerText;
    offColor.setAlphaF(1.0 - m_position);
    painter.setPen(offColor);
    painter.drawText(stateRect.translated(0, height() * m_position),
                     Qt::AlignVCenter | Qt::AlignLeft, tr("Off"));
    QColor onColor = theme.hoverColor;
    onColor.setAlphaF(m_position);
    painter.setPen(onColor);
    painter.drawText(stateRect.translated(0, -height() * (1.0 - m_position)),
                     Qt::AlignVCenter | Qt::AlignLeft, tr("On"));
    painter.restore();

    if (hasFocus()) {
        painter.setPen(QPen(withAlpha(theme.hoverColor, 0.6), 1, Qt::DotLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(track.adjusted(-2.5, -2.5, 2.5, 2.5), 10, 10);
    }
}

}  // namespace sky
