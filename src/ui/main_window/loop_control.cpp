#include "ui/main_window/loop_control.hpp"

#include <QFontMetrics>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>

#include "core/translator.hpp"
#include "ui/core/hover_tracker.hpp"
#include "ui/render/font_loader.hpp"
#include "ui/render/icon_cache.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/theme_manager.hpp"

namespace sky {

namespace {

constexpr int kGlyph = 15;
constexpr int kHeight = 20;
constexpr int kIconGap = 5;
constexpr int kPadX = 4;

QFont modeFont() {
    return FontLoader::font(11, QFont::DemiBold);
}

QString captionText(int seconds) {
    return tr("Delay next: %1s").arg(seconds);
}

}  // namespace

LoopButton::LoopButton(QWidget *parent)
    : QWidget(parent), m_hover(new HoverTracker(this, kHoverFastMs)) {
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setFixedSize(sizeHint());
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    refreshTooltip();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] { update(); });
}

QString LoopButton::labelText(LoopMode mode) const {
    switch (mode) {
    case LoopMode::All:
        return tr("Auto-next");
    case LoopMode::One:
        return tr("Repeat 1");
    case LoopMode::Shuffle:
        return tr("Shuffle");
    case LoopMode::Off:
    default:
        return tr("Off");
    }
}

void LoopButton::refreshTooltip() {
    switch (m_mode) {
    case LoopMode::All:
        setToolTip(tr("Auto-next is on: plays the next song automatically after finishing. Click "
                      "to switch to Repeat 1."));
        break;
    case LoopMode::One:
        setToolTip(tr("Repeat 1 is on: replays this song after finishing. Click to switch to "
                      "Shuffle."));
        break;
    case LoopMode::Shuffle:
        setToolTip(tr("Shuffle is on: plays a random song from the current list after "
                      "finishing. Click to turn off."));
        break;
    case LoopMode::Off:
    default:
        setToolTip(tr("Playback stops after this song ends. Click to enable Auto-next."));
        break;
    }
    setAccessibleName(labelText(m_mode));
}

void LoopButton::setMode(LoopMode mode) {
    m_mode = mode;
    refreshTooltip();
    update();
}

QSize LoopButton::sizeHint() const {
    const QFontMetrics metrics(modeFont());
    int maxTextWidth = 0;
    for (LoopMode mode : {LoopMode::Off, LoopMode::All, LoopMode::One, LoopMode::Shuffle}) {
        maxTextWidth = std::max(maxTextWidth, metrics.horizontalAdvance(labelText(mode)));
    }
    return QSize(std::max(54, kPadX * 2 + kGlyph + kIconGap + maxTextWidth), kHeight);
}

void LoopButton::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint())) {
        emit clicked();
    }
}

void LoopButton::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Space || event->key() == Qt::Key_Return ||
        event->key() == Qt::Key_Enter) {
        emit clicked();
        return;
    }
    QWidget::keyPressEvent(event);
}

void LoopButton::paintEvent(QPaintEvent *) {
    const Theme &theme = currentTheme();
    const bool light = theme.kind == AppTheme::Light;
    const qreal hover = m_hover->progress();

    QColor color;
    switch (m_mode) {
    case LoopMode::All:
        color = light ? blend(theme.accent.blue600, theme.accent.blue700, hover)
                      : blend(theme.accent.blue400, theme.accent.sky400, hover);
        break;
    case LoopMode::One:
        color = light ? blend(theme.loopIconHover, theme.accent.ink900, 0.22)
                      : blend(theme.loopIcon, theme.loopIconHover, hover);
        break;
    case LoopMode::Shuffle:
        color = light ? blend(theme.accent.green600, theme.accent.green700, hover)
                      : blend(theme.accent.emerald500, theme.accent.emerald400, hover);
        break;
    case LoopMode::Off:
    default:
        color = withAlpha(theme.footerText, 0.45 + 0.35 * hover);
        break;
    }

    QPainter painter(this);
    preparePainter(painter);
    const QString text = labelText(m_mode);
    const int textWidth = QFontMetrics(modeFont()).horizontalAdvance(text);
    const int totalWidth = kGlyph + kIconGap + textWidth;
    const qreal startX = (width() - totalWidth) / 2.0;
    const QString icon = m_mode == LoopMode::One       ? QStringLiteral("loop-one")
                         : m_mode == LoopMode::Shuffle ? QStringLiteral("shuffle")
                                                       : QStringLiteral("loop");
    painter.drawPixmap(QPointF(startX, (height() - kGlyph) / 2.0),
                       IconCache::pixmap(icon, kGlyph, color, devicePixelRatioF()));
    painter.setFont(modeFont());
    painter.setPen(color);
    painter.drawText(QRectF(startX + kGlyph + kIconGap, 0, textWidth + 2, height()),
                     Qt::AlignVCenter | Qt::AlignLeft, text);
    if (hasFocus()) {
        painter.setPen(QPen(withAlpha(color, 0.6), 1, Qt::DotLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);
    }
}

LoopControl::LoopControl(QWidget *parent)
    : QWidget(parent), m_button(new LoopButton(this)), m_slider(new QSlider(Qt::Horizontal, this)),
      m_caption(new QLabel(this)) {
    m_slider->setObjectName(QStringLiteral("LoopSlider"));
    m_slider->setRange(0, 5);
    m_slider->setSingleStep(1);
    m_slider->setPageStep(1);
    m_caption->setObjectName(QStringLiteral("DelayCaption"));
    m_caption->setText(captionText(1));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    m_slider->setFixedHeight(8);
    layout->addWidget(m_button, 0, Qt::AlignHCenter);
    layout->addWidget(m_slider, 0, Qt::AlignHCenter);
    layout->addWidget(m_caption, 0, Qt::AlignHCenter);

    connect(m_button, &LoopButton::clicked, this, &LoopControl::cycleRequested);
    connect(m_slider, &QSlider::valueChanged, this, [this](int value) {
        m_caption->setText(captionText(value));
        emit delayChanged(value);
    });
}

void LoopControl::setMode(LoopMode mode) {
    m_button->setMode(mode);
}

void LoopControl::setDelaySeconds(int seconds) {
    const QSignalBlocker blocker(m_slider);
    m_slider->setValue(seconds);
    m_caption->setText(captionText(seconds));
}

}  // namespace sky
