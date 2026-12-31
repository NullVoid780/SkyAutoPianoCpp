#include "ui/widgets/seasonal_overlay.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <random>

#include <QAbstractButton>
#include <QAbstractItemDelegate>
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QCursor>
#include <QEvent>
#include <QLinearGradient>
#include <QMetaObject>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QScrollBar>
#include <QSlider>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QTimer>

#include "ui/render/paint_utils.hpp"
#include "ui/theme_manager.hpp"

namespace sky {

namespace {

constexpr int kFrameMs = 40;
constexpr qreal kTwoPi = 6.283185307179586;
constexpr int kMaxParticles = 180;
constexpr int kMaxSparks = 180;
constexpr int kSurfaceRefreshFrames = 14;
constexpr qreal kMaxSlope = 2.1;
constexpr qreal kFloorMaxSlope = 1.8;
constexpr qreal kSnowGravity = 460.0;
constexpr qreal kFooterFloorMaxDepth = 10.0;
constexpr qreal kWindowFloorMaxDepth = 24.0;

enum GlowIndex {
    kGlowWhite = 0,
    kGlowAmber = 1,
    kGlowGold = 2,
    kGlowTeal = 3,
    kGlowPink = 4,
    kGlowRed = 5
};

QPixmap makeGlowSprite(const QColor &color, int size = 36)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    const qreal half = size * 0.5;
    QRadialGradient g(QPointF(half, half), half);
    g.setColorAt(0.0, withAlpha(color, 1.0));
    g.setColorAt(0.42, withAlpha(color, 0.36));
    g.setColorAt(1.0, withAlpha(color, 0.0));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(QPointF(half, half), half, half);
    return pm;
}

void drawGlow(QPainter &painter, const QPixmap &sprite, const QPointF &center, qreal radius,
              qreal alpha)
{
    if (alpha <= 0.01) {
        return;
    }
    const qreal d = radius * 2.0;
    painter.save();
    painter.setOpacity(std::clamp<qreal>(alpha, 0.0, 1.0));
    painter.drawPixmap(QRectF(center.x() - radius, center.y() - radius, d, d), sprite,
                       sprite.rect());
    painter.restore();
}

int particleCountFor(SeasonalEffect effect)
{
    switch (effect) {
    case SeasonalEffect::Snow:
        return 44;
    case SeasonalEffect::Confetti:
        return 26;
    case SeasonalEffect::Petals:
        return 24;
    case SeasonalEffect::Leaves:
        return 20;
    case SeasonalEffect::Hearts:
        return 16;
    case SeasonalEffect::Bats:
        return 7;
    case SeasonalEffect::Lanterns:
        return 18;
    case SeasonalEffect::Rain:
        return 58;
    case SeasonalEffect::Fireflies:
        return 26;
    case SeasonalEffect::None:
        return 0;
    }
    return 0;
}

std::mt19937 &sharedRng()
{
    static std::mt19937 rng(0x5E450A1U);
    return rng;
}

qreal randUnit()
{
    static std::uniform_real_distribution<qreal> dist(0.0, 1.0);
    return dist(sharedRng());
}

qreal smoothStep(qreal t)
{
    const qreal c = std::clamp<qreal>(t, 0.0, 1.0);
    return c * c * (3.0 - 2.0 * c);
}

qreal wrapMod(qreal value, qreal max)
{
    if (max <= 0.0) {
        return 0.0;
    }
    const qreal r = std::fmod(value, max);
    return r < 0.0 ? (r + max) : r;
}

QPixmap makeBokehSprite(int size, const QColor &core, const QColor &halo, qreal coreStop)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal half = size * 0.5;
    QRadialGradient grad(QPointF(half, half), half);
    grad.setColorAt(0.0, core);
    grad.setColorAt(coreStop, withAlpha(core, core.alphaF() * 0.72));
    grad.setColorAt(0.62, withAlpha(halo, halo.alphaF() * 0.30));
    grad.setColorAt(1.0, withAlpha(halo, 0.0));
    p.setPen(Qt::NoPen);
    p.setBrush(grad);
    p.drawEllipse(QPointF(half, half), half, half);
    return pm;
}

QPixmap makeCrystalSprite(int size, const QColor &core, const QColor &halo)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal half = size * 0.5;

    QRadialGradient glow(QPointF(half, half), half);
    glow.setColorAt(0.0, withAlpha(core, 0.55));
    glow.setColorAt(0.45, withAlpha(halo, 0.22));
    glow.setColorAt(1.0, withAlpha(halo, 0.0));
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawEllipse(QPointF(half, half), half, half);

    p.translate(half, half);
    const qreal arm = half * 0.72;
    QPen pen(withAlpha(core, 0.92), std::max<qreal>(1.6, size * 0.048), Qt::SolidLine,
             Qt::RoundCap);
    p.setPen(pen);
    for (int i = 0; i < 6; ++i) {
        p.save();
        p.rotate(i * 60.0);
        p.drawLine(QPointF(0, 0), QPointF(0, -arm));
        const qreal branchY = -arm * 0.56;
        const qreal branchLen = arm * 0.28;
        p.drawLine(QPointF(0, branchY), QPointF(-branchLen * 0.85, branchY - branchLen * 0.55));
        p.drawLine(QPointF(0, branchY), QPointF(branchLen * 0.85, branchY - branchLen * 0.55));
        p.restore();
    }
    p.setPen(Qt::NoPen);
    p.setBrush(core);
    p.drawEllipse(QPointF(0, 0), size * 0.06, size * 0.06);
    return pm;
}

void drawSparkle(QPainter &painter, const QPointF &center, qreal radius, const QColor &color)
{
    QPainterPath path;
    path.moveTo(center.x(), center.y() - radius);
    path.quadTo(center.x(), center.y(), center.x() + radius, center.y());
    path.quadTo(center.x(), center.y(), center.x(), center.y() + radius);
    path.quadTo(center.x(), center.y(), center.x() - radius, center.y());
    path.quadTo(center.x(), center.y(), center.x(), center.y() - radius);
    painter.fillPath(path, color);
}

void drawHeart(QPainter &painter, qreal size, const QColor &color)
{
    QPainterPath path;
    path.moveTo(0, size * 0.42);
    path.cubicTo(-size * 0.48, size * 0.06, -size * 0.52, -size * 0.36, -size * 0.24,
                 -size * 0.42);
    path.cubicTo(-size * 0.08, -size * 0.45, 0.0, -size * 0.30, 0.0, -size * 0.22);
    path.cubicTo(0.0, -size * 0.30, size * 0.08, -size * 0.45, size * 0.24, -size * 0.42);
    path.cubicTo(size * 0.52, -size * 0.36, size * 0.48, size * 0.06, 0.0, size * 0.42);
    painter.fillPath(path, color);
}

// Sharp gothic bat silhouette with pointed ears and scalloped wing membranes.
void drawGothicBat(QPainter &painter, qreal size, qreal flap, const QColor &color)
{
    const qreal s = size;
    const qreal wingYScale = 1.0 + std::sin(flap) * 0.32;
    const qreal tipLift = std::sin(flap) * s * 0.22;

    QPainterPath path;
    path.moveTo(0.0, s * 0.34);
    path.lineTo(s * 0.07, s * 0.20);
    path.quadTo(s * 0.14, s * 0.16, s * 0.16, s * 0.10);
    path.quadTo(s * 0.28, (s * 0.05) * wingYScale, s * 0.38, s * 0.14 * wingYScale);
    path.quadTo(s * 0.44, (-s * 0.02) * wingYScale, s * 0.56, s * 0.03 * wingYScale);
    path.quadTo(s * 0.62, (-s * 0.12) * wingYScale, s * 0.78, (-s * 0.10) * wingYScale - tipLift * 0.4);
    path.quadTo(s * 0.80, (-s * 0.22) * wingYScale - tipLift * 0.6, s * 1.0,
                (-s * 0.30) * wingYScale - tipLift);
    path.cubicTo(s * 0.68, (-s * 0.33) * wingYScale - tipLift * 0.5, s * 0.38,
                 (-s * 0.28) * wingYScale, s * 0.21, s * 0.02);
    path.quadTo(s * 0.15, -s * 0.10, s * 0.12, -s * 0.14);
    path.quadTo(s * 0.14, -s * 0.24, s * 0.11, -s * 0.30);
    path.quadTo(s * 0.07, -s * 0.22, s * 0.03, -s * 0.18);
    path.quadTo(0.0, -s * 0.20, -s * 0.03, -s * 0.18);
    path.quadTo(-s * 0.07, -s * 0.22, -s * 0.11, -s * 0.30);
    path.quadTo(-s * 0.14, -s * 0.24, -s * 0.12, -s * 0.14);
    path.quadTo(-s * 0.15, -s * 0.10, -s * 0.21, s * 0.02);
    path.cubicTo(-s * 0.38, (-s * 0.28) * wingYScale, -s * 0.68,
                 (-s * 0.33) * wingYScale - tipLift * 0.5, -s * 1.0,
                 (-s * 0.30) * wingYScale - tipLift);
    path.quadTo(-s * 0.80, (-s * 0.22) * wingYScale - tipLift * 0.6, -s * 0.78,
                (-s * 0.10) * wingYScale - tipLift * 0.4);
    path.quadTo(-s * 0.62, (-s * 0.12) * wingYScale, -s * 0.56, s * 0.03 * wingYScale);
    path.quadTo(-s * 0.44, (-s * 0.02) * wingYScale, -s * 0.38, s * 0.14 * wingYScale);
    path.quadTo(-s * 0.28, (s * 0.05) * wingYScale, -s * 0.16, s * 0.10);
    path.quadTo(-s * 0.14, s * 0.16, -s * 0.07, s * 0.20);
    path.closeSubpath();
    painter.fillPath(path, color);
}

void drawSakuraPetal(QPainter &painter, qreal size, const QColor &color)
{
    const qreal s = size;
    QPainterPath path;
    path.moveTo(0.0, s * 0.52);
    path.cubicTo(s * 0.46, s * 0.22, s * 0.48, -s * 0.32, s * 0.18, -s * 0.52);
    path.lineTo(0.0, -s * 0.34);
    path.lineTo(-s * 0.18, -s * 0.52);
    path.cubicTo(-s * 0.48, -s * 0.32, -s * 0.46, s * 0.22, 0.0, s * 0.52);
    painter.fillPath(path, color);
}

void drawSakuraBlossom(QPainter &painter, const QPointF &center, qreal radius, qreal rotationDeg,
                       const QColor &petal, const QColor &core)
{
    painter.save();
    painter.translate(center);
    painter.rotate(rotationDeg);
    painter.setPen(Qt::NoPen);
    for (int i = 0; i < 5; ++i) {
        painter.save();
        painter.rotate(i * 72.0);
        painter.translate(0.0, -radius * 0.62);
        drawSakuraPetal(painter, radius * 0.92, petal);
        painter.restore();
    }
    painter.setBrush(core);
    painter.drawEllipse(QPointF(0, 0), radius * 0.22, radius * 0.22);
    painter.restore();
}

void drawMapleLeaf(QPainter &painter, qreal size, const QColor &color)
{
    const qreal s = size * 0.55;
    QPainterPath path;
    path.moveTo(0.0, -s * 1.0);
    path.lineTo(s * 0.22, -s * 0.36);
    path.lineTo(s * 0.46, -s * 0.48);
    path.lineTo(s * 0.36, -s * 0.12);
    path.lineTo(s * 0.96, -s * 0.06);
    path.lineTo(s * 0.52, s * 0.26);
    path.lineTo(s * 0.66, s * 0.50);
    path.lineTo(s * 0.22, s * 0.46);
    path.lineTo(s * 0.20, s * 0.64);
    path.lineTo(s * 0.04, s * 0.60);
    path.lineTo(s * 0.03, s * 1.02);
    path.lineTo(-s * 0.03, s * 1.02);
    path.lineTo(-s * 0.04, s * 0.60);
    path.lineTo(-s * 0.20, s * 0.64);
    path.lineTo(-s * 0.22, s * 0.46);
    path.lineTo(-s * 0.66, s * 0.50);
    path.lineTo(-s * 0.52, s * 0.26);
    path.lineTo(-s * 0.96, -s * 0.06);
    path.lineTo(-s * 0.36, -s * 0.12);
    path.lineTo(-s * 0.46, -s * 0.48);
    path.lineTo(-s * 0.22, -s * 0.36);
    path.closeSubpath();
    painter.fillPath(path, color);
}

void drawGinkgoLeaf(QPainter &painter, qreal size, const QColor &color)
{
    const qreal s = size * 0.58;
    QPainterPath path;
    path.moveTo(0.0, s * 0.42);
    path.lineTo(0.0, s * 0.96);
    path.moveTo(0.0, s * 0.42);
    path.lineTo(-s * 0.78, -s * 0.18);
    path.cubicTo(-s * 0.52, -s * 0.74, -s * 0.14, -s * 0.62, -s * 0.03, -s * 0.38);
    path.lineTo(0.0, -s * 0.16);
    path.lineTo(s * 0.03, -s * 0.38);
    path.cubicTo(s * 0.14, -s * 0.62, s * 0.52, -s * 0.74, s * 0.78, -s * 0.18);
    path.closeSubpath();
    painter.fillPath(path, color);
    painter.save();
    painter.setPen(QPen(color, std::max<qreal>(0.9, size * 0.06), Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(0.0, s * 0.36), QPointF(0.0, s * 0.94));
    painter.restore();
}

void drawAcorn(QPainter &painter, const QPointF &pos, qreal size, const QColor &nut,
               const QColor &cap)
{
    painter.save();
    painter.translate(pos);
    painter.setPen(Qt::NoPen);
    painter.setBrush(nut);
    painter.drawEllipse(QPointF(0, size * 0.18), size * 0.40, size * 0.48);
    QPainterPath capPath;
    capPath.moveTo(-size * 0.48, size * 0.02);
    capPath.quadTo(0, -size * 0.48, size * 0.48, size * 0.02);
    capPath.closeSubpath();
    painter.fillPath(capPath, cap);
    painter.setPen(QPen(cap, 1.1, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(0, -size * 0.22), QPointF(0, -size * 0.45));
    painter.restore();
}

void drawPineSprig(QPainter &painter, const QPointF &origin, qreal angleDeg, qreal length,
                   const QColor &needleColor, const QColor &tipColor, const QColor &berryColor)
{
    painter.save();
    painter.translate(origin);
    painter.rotate(angleDeg);
    painter.setPen(QPen(needleColor, 1.35, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(0, 0), QPointF(length, 0));

    const int pairs = 8;
    for (int i = 1; i <= pairs; ++i) {
        const qreal t = static_cast<qreal>(i) / (pairs + 1);
        const qreal x = length * t;
        const qreal nLen = (1.0 - t * 0.42) * 14.0;
        painter.setPen(QPen(i % 2 == 0 ? needleColor : tipColor, 1.15, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(x, 0), QPointF(x + nLen * 0.65, -nLen * 0.78));
        painter.drawLine(QPointF(x, 0), QPointF(x + nLen * 0.65, nLen * 0.78));
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(berryColor);
    painter.drawEllipse(QPointF(length * 0.18, -3.5), 2.8, 2.8);
    painter.drawEllipse(QPointF(length * 0.25, 2.4), 2.5, 2.5);
    painter.drawEllipse(QPointF(length * 0.12, 3.2), 2.3, 2.3);
    painter.setBrush(withAlpha(QColor(255, 255, 255), 0.5));
    painter.drawEllipse(QPointF(length * 0.16, -4.3), 0.9, 0.9);
    painter.drawEllipse(QPointF(length * 0.23, 1.6), 0.8, 0.8);
    painter.restore();
}

void drawShelfShadow(QPainter &painter, qreal cx, qreal shelfY, qreal rx, qreal ry, bool dark)
{
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, dark ? 95 : 52));
    painter.drawEllipse(QPointF(cx, shelfY + 0.5), rx, ry);
}

void drawMiniPineTree(QPainter &painter, qreal cx, qreal shelfY, qreal height, qreal time,
                      bool dark)
{
    painter.save();
    const qreal w = height * 0.68;
    // Trunk.
    painter.setPen(Qt::NoPen);
    painter.setBrush(dark ? QColor("#5d4037") : QColor("#4e342e"));
    painter.drawRect(QRectF(cx - 2.6, shelfY - 5.5, 5.2, 6.0));

    // Three layered evergreen tiers.
    const QColor deep = dark ? QColor("#1f5a3f") : QColor("#1b4d36");
    const QColor mid = dark ? QColor("#2a6f50") : QColor("#256347");
    const QColor snow = dark ? QColor(242, 248, 255, 232) : QColor(255, 255, 255, 240);
    for (int t = 0; t < 3; ++t) {
        const qreal baseY = shelfY - 4.5 - t * (height * 0.25);
        const qreal topY = baseY - height * (0.44 - t * 0.05);
        const qreal halfW = (w * 0.5) * (1.0 - t * 0.22);
        QPainterPath tier;
        tier.moveTo(cx, topY);
        tier.lineTo(cx + halfW, baseY);
        tier.lineTo(cx - halfW, baseY);
        tier.closeSubpath();
        painter.fillPath(tier, t % 2 == 0 ? deep : mid);

        // Soft snow cap hugging the top tip of each tier.
        QPainterPath cap;
        const qreal cy = topY + (baseY - topY) * 0.36;
        const qreal chw = halfW * 0.38;
        cap.moveTo(cx, topY);
        cap.lineTo(cx + chw, cy);
        cap.quadTo(cx, cy + 2.2, cx - chw, cy);
        cap.closeSubpath();
        painter.fillPath(cap, snow);
    }

    // Tiny golden topper star + two quiet ornaments.
    const qreal pulse = 0.72 + 0.28 * std::sin(time * 2.4);
    drawSparkle(painter, QPointF(cx, shelfY - height - 2.0), 4.6 + pulse * 0.8,
                withAlpha(QColor("#f6c96e"), 0.85 + 0.15 * pulse));
    painter.setBrush(dark ? QColor("#e05353") : QColor("#c62828"));
    painter.drawEllipse(QPointF(cx - 4.5, shelfY - 12.0), 1.8, 1.8);
    painter.setBrush(dark ? QColor("#f6c96e") : QColor("#d99a1e"));
    painter.drawEllipse(QPointF(cx + 3.8, shelfY - 18.0), 1.6, 1.6);
    painter.restore();
}

void drawGiftBox(QPainter &painter, qreal cx, qreal shelfY, qreal w, qreal h, const QColor &box,
                 const QColor &ribbon, bool dark)
{
    painter.save();
    painter.setPen(Qt::NoPen);
    const QRectF body(cx - w * 0.5, shelfY - h, w, h);
    painter.setBrush(box);
    painter.drawRoundedRect(body, 2.0, 2.0);
    // Slightly wider lid.
    const QRectF lid(cx - w * 0.56, shelfY - h - 2.5, w * 1.12, 4.4);
    painter.setBrush(box.lighter(dark ? 115 : 108));
    painter.drawRoundedRect(lid, 1.4, 1.4);
    // Vertical & horizontal ribbon.
    painter.setBrush(ribbon);
    painter.drawRect(QRectF(cx - 1.6, shelfY - h - 2.5, 3.2, h + 2.5));
    painter.drawRect(QRectF(body.left(), body.center().y() - 1.4, w, 2.8));
    // Crisp bow loops on top.
    QPainterPath bow;
    const qreal topY = lid.top();
    bow.moveTo(cx, topY);
    bow.cubicTo(cx - 6.0, topY - 7.5, cx - 8.5, topY - 1.0, cx, topY);
    bow.cubicTo(cx + 6.0, topY - 7.5, cx + 8.5, topY - 1.0, cx, topY);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(ribbon, 1.6, Qt::SolidLine, Qt::RoundCap));
    painter.drawPath(bow);
    painter.restore();
}

void drawChampagneFlutes(QPainter &painter, qreal cx, qreal shelfY, qreal time, bool dark)
{
    const QColor glass = dark ? QColor(228, 240, 255, 185) : QColor(72, 85, 105, 175);
    const QColor wine = dark ? QColor(246, 206, 98, 210) : QColor(214, 162, 32, 195);
    const QColor highlight = dark ? QColor(255, 255, 255, 215) : QColor(255, 255, 255, 235);

    auto drawOne = [&](qreal xOffset, qreal angleDeg) {
        painter.save();
        painter.translate(cx + xOffset, shelfY - 1.0);
        painter.rotate(angleDeg);
        // Foot + stem.
        painter.setPen(QPen(glass, 1.4, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(-5.5, 0.0), QPointF(5.5, 0.0));
        painter.drawLine(QPointF(0.0, 0.0), QPointF(0.0, -11.5));
        // Wine fill inside flute.
        QPainterPath fill;
        fill.moveTo(-4.0, -23.0);
        fill.lineTo(4.0, -23.0);
        fill.lineTo(3.2, -13.0);
        fill.quadTo(0.0, -11.2, -3.2, -13.0);
        fill.closeSubpath();
        painter.fillPath(fill, wine);
        // Glass bowl outline.
        QPainterPath bowl;
        bowl.moveTo(-4.6, -28.0);
        bowl.lineTo(-3.4, -12.8);
        bowl.quadTo(0.0, -10.8, 3.4, -12.8);
        bowl.lineTo(4.6, -28.0);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(glass, 1.25, Qt::SolidLine, Qt::RoundCap));
        painter.drawPath(bowl);
        // Glint stripe.
        painter.setPen(QPen(highlight, 0.9, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(-2.2, -25.0), QPointF(-1.8, -16.0));
        painter.restore();
    };

    drawOne(-9.0, 14.0);
    drawOne(9.0, -14.0);

    // Subtle clink sparkle between rims.
    const qreal pulse = 0.55 + 0.45 * std::sin(time * 3.0);
    drawSparkle(painter, QPointF(cx, shelfY - 31.0), 4.2 + pulse * 2.0,
                withAlpha(QColor("#fff3c4"), 0.65 + 0.30 * pulse));
}

void drawLoveLetter(QPainter &painter, qreal cx, qreal shelfY, qreal sway, bool dark)
{
    painter.save();
    painter.translate(cx, shelfY - 12.0);
    painter.rotate(-6.0 + sway * 0.25);
    const qreal w = 30.0;
    const qreal h = 20.0;
    const QRectF body(-w * 0.5, -h * 0.5, w, h);

    // Small rose card peeking out top.
    painter.setPen(Qt::NoPen);
    painter.setBrush(dark ? QColor("#f48fb1") : QColor("#ec6c98"));
    painter.drawRoundedRect(QRectF(-w * 0.34, -h * 0.72, w * 0.68, h * 0.55), 2.0, 2.0);

    // Envelope body.
    painter.setBrush(dark ? QColor("#fff1f4") : QColor("#fff9fb"));
    painter.setPen(QPen(dark ? QColor("#f0b6c9") : QColor("#d998b0"), 1.0));
    painter.drawRoundedRect(body, 2.2, 2.2);

    // Flap lines.
    QPainterPath flap;
    flap.moveTo(body.left() + 1.0, body.top() + 1.0);
    flap.lineTo(0.0, 1.8);
    flap.lineTo(body.right() - 1.0, body.top() + 1.0);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(dark ? QColor("#e39ab2") : QColor("#cc809c"), 1.1));
    painter.drawPath(flap);

    // Wax heart seal.
    painter.save();
    painter.translate(0.0, 2.2);
    painter.setPen(Qt::NoPen);
    drawHeart(painter, 8.8, dark ? QColor("#e11d64") : QColor("#c81856"));
    painter.restore();
    painter.restore();
}

void drawSpringPlanter(QPainter &painter, qreal cx, qreal shelfY, qreal sway, bool dark)
{
    painter.save();
    const QColor stemCol = dark ? QColor("#4f9468") : QColor("#3a7a52");
    const QColor petal = dark ? QColor("#f8b4ce") : QColor("#e87aa2");
    const QColor core = dark ? QColor("#ffe6bf") : QColor("#c94a7a");

    // Stems gently swaying from inside pot.
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(stemCol, 1.8, Qt::SolidLine, Qt::RoundCap));
    QPainterPath s1;
    s1.moveTo(cx - 3.0, shelfY - 12.0);
    s1.quadTo(cx - 10.0, shelfY - 22.0, cx - 8.5 + sway * 0.5, shelfY - 30.0);
    painter.drawPath(s1);
    QPainterPath s2;
    s2.moveTo(cx + 3.0, shelfY - 12.0);
    s2.quadTo(cx + 9.0, shelfY - 21.0, cx + 8.5 + sway * 0.5, shelfY - 26.5);
    painter.drawPath(s2);

    // Two small leaves.
    painter.setPen(Qt::NoPen);
    painter.save();
    painter.translate(cx - 8.0, shelfY - 17.0);
    painter.rotate(-52.0);
    drawSakuraPetal(painter, 7.2, stemCol);
    painter.restore();
    painter.save();
    painter.translate(cx + 8.5, shelfY - 16.5);
    painter.rotate(48.0);
    drawSakuraPetal(painter, 6.8, stemCol);
    painter.restore();

    // Two blooming sakura flowers.
    drawSakuraBlossom(painter, QPointF(cx - 8.5 + sway * 0.5, shelfY - 30.5), 7.8, 12.0, petal,
                      core);
    drawSakuraBlossom(painter, QPointF(cx + 8.5 + sway * 0.5, shelfY - 27.0), 6.8, -20.0, petal,
                      core);

    // Cozy terracotta pot.
    QPainterPath pot;
    pot.moveTo(cx - 11.5, shelfY - 11.0);
    pot.lineTo(cx + 11.5, shelfY - 11.0);
    pot.lineTo(cx + 8.5, shelfY);
    pot.lineTo(cx - 8.5, shelfY);
    pot.closeSubpath();
    painter.fillPath(pot, dark ? QColor("#b86b4b") : QColor("#a85d3d"));
    painter.setBrush(dark ? QColor("#cd7e5c") : QColor("#bc6f4e"));
    painter.drawRoundedRect(QRectF(cx - 13.0, shelfY - 14.5, 26.0, 4.2), 1.5, 1.5);
    painter.restore();
}

void drawAutumnMugAndPumpkin(QPainter &painter, qreal cx, qreal shelfY, qreal time, bool dark)
{
    // Cozy warm mug on the left.
    painter.save();
    const qreal mx = cx - 8.0;
    const QColor mug = dark ? QColor("#c8723a") : QColor("#b05a26");
    const QColor rim = dark ? QColor("#f5d7b0") : QColor("#e8c8a0");
    const QColor steam = dark ? QColor(248, 228, 204, 115) : QColor(120, 86, 60, 95);
    // Handle.
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(mug, 2.2, Qt::SolidLine, Qt::RoundCap));
    painter.drawArc(QRectF(mx + 3.0, shelfY - 16.0, 10.0, 10.5), -90 * 16, 180 * 16);
    // Mug body.
    painter.setPen(Qt::NoPen);
    painter.setBrush(mug);
    painter.drawRoundedRect(QRectF(mx - 10.0, shelfY - 19.0, 19.0, 19.0), 3.0, 3.0);
    painter.setBrush(rim);
    painter.drawEllipse(QPointF(mx - 0.5, shelfY - 18.8), 9.0, 2.2);
    // Rising steam wisps.
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(steam, 1.3, Qt::SolidLine, Qt::RoundCap));
    for (int i = 0; i < 2; ++i) {
        const qreal sx = mx - 4.0 + i * 7.0;
        const qreal wave = std::sin(time * 2.1 + i * 1.9) * 2.6;
        QPainterPath wisp;
        wisp.moveTo(sx, shelfY - 22.0);
        wisp.quadTo(sx + wave, shelfY - 28.0, sx - wave * 0.7, shelfY - 34.0);
        painter.drawPath(wisp);
    }
    painter.restore();

    // Small uncarved harvest pumpkin resting beside the mug.
    painter.save();
    const qreal px = cx + 19.0;
    const qreal r = 9.5;
    painter.setPen(Qt::NoPen);
    painter.setBrush(dark ? QColor("#4d6b38") : QColor("#385426"));
    painter.drawRoundedRect(QRectF(px - 1.5, shelfY - r * 1.8, 3.0, 4.5), 1.2, 1.2);
    painter.setBrush(dark ? QColor("#b85d1e") : QColor("#9e4812"));
    painter.drawEllipse(QPointF(px - 4.0, shelfY - r * 0.78), 5.8, 7.6);
    painter.drawEllipse(QPointF(px + 4.0, shelfY - r * 0.78), 5.8, 7.6);
    painter.setBrush(dark ? QColor("#d97b3a") : QColor("#c46320"));
    painter.drawEllipse(QPointF(px, shelfY - r * 0.78), 5.2, 8.0);
    painter.restore();
}

void drawLuckyEnvelopeAndMandarins(QPainter &painter, qreal cx, qreal shelfY, qreal sway, bool dark)
{
    // Tilted red lucky envelope (hóngbāo).
    painter.save();
    painter.translate(cx - 8.0, shelfY - 14.0);
    painter.rotate(-8.0 + sway * 0.25);
    const QColor red = dark ? QColor("#c92a22") : QColor("#b8201a");
    const QColor gold = dark ? QColor("#f5c542") : QColor("#d49e16");
    const QRectF body(-10.0, -14.0, 20.0, 28.0);
    painter.setPen(QPen(gold, 0.9));
    painter.setBrush(red);
    painter.drawRoundedRect(body, 2.2, 2.2);
    QPainterPath flap;
    flap.moveTo(body.left(), body.top() + 2.0);
    flap.quadTo(0.0, -2.0, body.right(), body.top() + 2.0);
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(flap);
    // Gold diamond seal.
    QPainterPath seal;
    seal.moveTo(0, -6.5);
    seal.lineTo(4.2, -2.2);
    seal.lineTo(0, 2.1);
    seal.lineTo(-4.2, -2.2);
    seal.closeSubpath();
    painter.fillPath(seal, gold);
    painter.restore();

    // Pair of mandarin oranges with fresh leaves.
    painter.save();
    const QColor orange = dark ? QColor("#e88628") : QColor("#d67218");
    const QColor leaf = dark ? QColor("#3f7d4c") : QColor("#2f663a");
    const QPointF m1(cx + 12.0, shelfY - 7.5);
    const QPointF m2(cx + 22.0, shelfY - 6.0);
    painter.setPen(Qt::NoPen);
    painter.setBrush(orange.darker(112));
    painter.drawEllipse(m2, 6.8, 6.0);
    painter.setBrush(orange);
    painter.drawEllipse(m1, 8.2, 7.2);
    painter.setBrush(withAlpha(QColor(255, 232, 185), 0.45));
    painter.drawEllipse(m1 + QPointF(-2.6, -2.8), 2.2, 1.4);
    painter.translate(m1 + QPointF(0.0, -7.2));
    painter.rotate(32.0);
    drawSakuraPetal(painter, 6.8, leaf);
    painter.restore();
}

void drawTiltedUmbrella(QPainter &painter, qreal cx, qreal shelfY, qreal time, bool dark)
{
    painter.save();
    painter.translate(cx, shelfY - 12.0);
    painter.rotate(-22.0);
    const QColor canopy = dark ? QColor("#4d82a4") : QColor("#3b6e8c");
    const QColor rib = dark ? QColor("#8cc0de") : QColor("#284f68");
    const QColor wood = dark ? QColor("#a17452") : QColor("#785036");

    // Shaft + J-handle.
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(wood, 2.0, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(0.0, -18.0), QPointF(0.0, 9.0));
    painter.drawArc(QRectF(0.0, 5.0, 6.8, 7.0), 180 * 16, 180 * 16);

    // Scalloped canopy dome.
    QPainterPath dome;
    dome.moveTo(-18.5, -2.0);
    dome.cubicTo(-16.0, -19.5, 16.0, -19.5, 18.5, -2.0);
    dome.quadTo(12.2, -5.2, 6.2, -2.0);
    dome.quadTo(0.0, -5.2, -6.2, -2.0);
    dome.quadTo(-12.2, -5.2, -18.5, -2.0);
    dome.closeSubpath();
    painter.fillPath(dome, canopy);
    painter.setPen(QPen(rib, 0.95));
    painter.drawLine(QPointF(0.0, -16.2), QPointF(-6.2, -2.0));
    painter.drawLine(QPointF(0.0, -16.2), QPointF(6.2, -2.0));
    painter.restore();

    // Subtle puddle ripple directly under the umbrella edge.
    const qreal prog = std::fmod(time * 0.65, 1.0);
    painter.save();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(withAlpha(dark ? QColor(175, 218, 242) : QColor(68, 120, 154),
                                  (1.0 - prog) * 0.55),
                        1.1));
    painter.drawEllipse(QPointF(cx + 12.0, shelfY), 3.0 + prog * 11.0, 0.8 + prog * 2.6);
    painter.restore();
}

void drawFireflyJar(QPainter &painter, qreal cx, qreal shelfY, qreal time,
                    const QPixmap &goldGlow, bool dark)
{
    painter.save();
    const qreal pulse = 0.65 + 0.35 * std::sin(time * 2.5);
    const QPointF center(cx, shelfY - 14.5);
    drawGlow(painter, goldGlow, center, 26.0, (dark ? 0.36 : 0.22) * pulse);

    // Glass jar body.
    const QRectF jar(cx - 10.5, shelfY - 25.0, 21.0, 25.0);
    painter.setBrush(dark ? QColor(235, 248, 255, 28) : QColor(200, 224, 212, 68));
    painter.setPen(QPen(dark ? QColor(200, 228, 224, 155) : QColor(58, 92, 74, 155), 1.25));
    painter.drawRoundedRect(jar, 5.2, 5.2);

    // Neck + cork lid.
    painter.setPen(Qt::NoPen);
    painter.setBrush(dark ? QColor("#a17852") : QColor("#855f3d"));
    painter.drawRoundedRect(QRectF(cx - 7.5, shelfY - 29.0, 15.0, 5.0), 1.6, 1.6);

    // Three softly bobbing golden fireflies trapped inside.
    for (int i = 0; i < 3; ++i) {
        const qreal fx = cx + std::sin(time * (1.4 + i * 0.4) + i * 2.1) * 5.2;
        const qreal fy = shelfY - 9.0 - i * 4.5 + std::cos(time * (1.7 + i * 0.3) + i) * 2.2;
        const qreal glow = 0.50 + 0.50 * std::sin(time * 3.1 + i * 1.8);
        drawGlow(painter, goldGlow, QPointF(fx, fy), 6.2, 0.72 * glow);
        painter.setBrush(withAlpha(QColor(255, 248, 198), 0.78 + 0.22 * glow));
        painter.drawEllipse(QPointF(fx, fy), 1.5, 1.5);
    }

    // Crisp vertical glass specular reflection.
    painter.setPen(QPen(QColor(255, 255, 255, dark ? 115 : 155), 1.15, Qt::SolidLine,
                        Qt::RoundCap));
    painter.drawLine(QPointF(cx - 7.2, shelfY - 20.0), QPointF(cx - 7.2, shelfY - 7.0));
    painter.restore();
}

void drawPropBounceTransform(QPainter &painter, qreal cx, qreal shelfY, qreal bounce, qreal sway)
{
    const qreal clamped = std::clamp<qreal>(bounce, -0.35, 1.0);
    const qreal lift = std::max<qreal>(0.0, clamped) * 7.5;
    const qreal squashY = 1.0 + clamped * 0.14;
    const qreal squashX = 1.0 - clamped * 0.09;
    const qreal tilt = clamped * 6.5 + sway * 0.45;
    painter.translate(cx, shelfY - lift);
    painter.rotate(tilt);
    painter.scale(squashX, squashY);
    painter.translate(-cx, -shelfY);
}

void drawMiniSnowman(QPainter &painter, qreal cx, qreal shelfY, qreal sway, bool dark)
{
    painter.save();
    const QColor snow = dark ? QColor("#f4f8ff") : QColor("#ffffff");
    const QColor shade = dark ? QColor("#b8cee4") : QColor("#c5d9ec");
    const QColor scarf = dark ? QColor("#d94343") : QColor("#c62828");
    const QColor hat = dark ? QColor("#1f2937") : QColor("#334155");

    painter.setPen(QPen(shade, 0.9));
    painter.setBrush(snow);
    painter.drawEllipse(QPointF(cx, shelfY - 9.0), 10.5, 9.0);
    painter.drawEllipse(QPointF(cx, shelfY - 21.5), 7.6, 7.0);

    // Coal buttons & eyes.
    painter.setPen(Qt::NoPen);
    painter.setBrush(hat);
    painter.drawEllipse(QPointF(cx, shelfY - 10.5), 1.3, 1.3);
    painter.drawEllipse(QPointF(cx, shelfY - 6.0), 1.3, 1.3);
    painter.drawEllipse(QPointF(cx - 2.6, shelfY - 23.0), 1.15, 1.15);
    painter.drawEllipse(QPointF(cx + 2.6, shelfY - 23.0), 1.15, 1.15);

    // Carrot nose.
    QPainterPath nose;
    nose.moveTo(cx, shelfY - 21.2);
    nose.lineTo(cx + 5.8, shelfY - 20.0);
    nose.lineTo(cx, shelfY - 19.2);
    nose.closeSubpath();
    painter.fillPath(nose, QColor("#e8832a"));

    // Cozy waving scarf.
    painter.setBrush(scarf);
    painter.drawRoundedRect(QRectF(cx - 6.8, shelfY - 16.5, 13.6, 3.6), 1.6, 1.6);
    QPainterPath tail;
    tail.moveTo(cx + 3.2, shelfY - 14.5);
    tail.quadTo(cx + 7.5 + sway * 0.6, shelfY - 11.0, cx + 8.5 + sway * 1.1, shelfY - 7.5);
    tail.lineTo(cx + 5.2 + sway * 1.1, shelfY - 6.8);
    tail.quadTo(cx + 4.4 + sway * 0.6, shelfY - 10.5, cx + 1.0, shelfY - 14.2);
    tail.closeSubpath();
    painter.fillPath(tail, scarf.darker(110));

    // Tiny top hat.
    painter.setBrush(hat);
    painter.drawRoundedRect(QRectF(cx - 8.2, shelfY - 28.8, 16.4, 2.8), 1.2, 1.2);
    painter.drawRoundedRect(QRectF(cx - 5.2, shelfY - 36.2, 10.4, 8.2), 1.4, 1.4);
    painter.setBrush(scarf);
    painter.drawRect(QRectF(cx - 5.2, shelfY - 30.2, 10.4, 2.0));
    painter.restore();
}

void drawCandleTrio(QPainter &painter, qreal cx, qreal shelfY, qreal time,
                    const QPixmap &amberGlow, bool dark)
{
    painter.save();
    struct Candle {
        qreal dx, w, h;
        QColor wax;
    };
    const Candle candles[3] = {
        {-11.0, 7.5, 22.0, dark ? QColor("#efe6d5") : QColor("#e3d5bc")},
        {0.0, 9.0, 31.0, dark ? QColor("#f5ebda") : QColor("#eadcc5")},
        {11.5, 7.0, 17.0, dark ? QColor("#e8c89c") : QColor("#d9b482")},
    };
    for (int i = 0; i < 3; ++i) {
        const qreal x = cx + candles[i].dx;
        const qreal topY = shelfY - candles[i].h;
        painter.setPen(Qt::NoPen);
        painter.setBrush(candles[i].wax);
        painter.drawRoundedRect(QRectF(x - candles[i].w * 0.5, topY, candles[i].w, candles[i].h),
                                1.6, 1.6);
        // Wax drip.
        painter.setBrush(candles[i].wax.lighter(108));
        painter.drawRoundedRect(QRectF(x - candles[i].w * 0.25, topY, 2.4, 5.5 + (i % 2) * 3.0),
                                1.2, 1.2);
        // Wick.
        painter.setPen(QPen(QColor("#3c2a1e"), 1.0));
        painter.drawLine(QPointF(x, topY), QPointF(x, topY - 3.0));
        // Flickering flame + cached halo.
        const qreal f = 0.72 + 0.28 * std::sin(time * (6.2 + i * 1.1) + i * 1.9);
        const qreal swayX = std::sin(time * 4.5 + i * 2.1) * 0.9;
        drawGlow(painter, amberGlow, QPointF(x + swayX, topY - 6.0), 11.0,
                 (dark ? 0.52 : 0.30) * f);
        painter.setPen(Qt::NoPen);
        QPainterPath flame;
        flame.moveTo(x, topY - 2.2);
        flame.quadTo(x - 3.2, topY - 6.2, x + swayX, topY - 9.8 * (0.9 + 0.1 * f));
        flame.quadTo(x + 3.2, topY - 6.2, x, topY - 2.2);
        painter.fillPath(flame, QColor("#ffb74d"));
        painter.setBrush(QColor("#fff3c4"));
        painter.drawEllipse(QPointF(x + swayX * 0.4, topY - 5.2), 1.4, 2.1);
    }
    painter.restore();
}

void drawMidnightClock(QPainter &painter, qreal cx, qreal shelfY, qreal time, bool dark)
{
    painter.save();
    const qreal r = 13.5;
    const QPointF center(cx, shelfY - r - 2.0);
    const QColor gold = dark ? QColor("#f2c14e") : QColor("#c5941f");
    const QColor face = dark ? QColor("#181e36") : QColor("#fffdf6");
    const QColor ink = dark ? QColor("#f5f1e4") : QColor("#1d2238");

    // Tiny feet.
    painter.setPen(QPen(gold, 2.0, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(cx - 7.5, shelfY - 4.0), QPointF(cx - 10.5, shelfY - 0.5));
    painter.drawLine(QPointF(cx + 7.5, shelfY - 4.0), QPointF(cx + 10.5, shelfY - 0.5));

    // Clock body.
    painter.setBrush(face);
    painter.setPen(QPen(gold, 2.0));
    painter.drawEllipse(center, r, r);

    // 4 cardinal ticks.
    painter.setPen(QPen(withAlpha(ink, 0.72), 1.2, Qt::SolidLine, Qt::RoundCap));
    for (int i = 0; i < 4; ++i) {
        const qreal a = i * (kTwoPi * 0.25);
        painter.drawLine(center + QPointF(std::cos(a) * (r - 4.2), std::sin(a) * (r - 4.2)),
                         center + QPointF(std::cos(a) * (r - 2.0), std::sin(a) * (r - 2.0)));
    }
    // Hands near midnight with live ticking second hand.
    painter.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(center, center + QPointF(-1.8, -6.4));
    painter.setPen(QPen(ink, 1.2, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(center, center + QPointF(1.2, -9.2));
    const qreal secAngle = -1.5708 + std::floor(std::fmod(time, 60.0)) * (kTwoPi / 60.0);
    painter.setPen(QPen(gold, 0.9, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(center,
                     center + QPointF(std::cos(secAngle) * 9.8, std::sin(secAngle) * 9.8));
    painter.setPen(Qt::NoPen);
    painter.setBrush(gold);
    painter.drawEllipse(center, 1.6, 1.6);
    painter.restore();
}

void drawHeartBalloons(QPainter &painter, qreal cx, qreal shelfY, qreal time, qreal sway, bool dark)
{
    painter.save();
    const qreal bobA = std::sin(time * 1.9) * 2.5;
    const qreal bobB = std::sin(time * 1.6 + 1.4) * 2.2;
    const QPointF knot(cx, shelfY - 1.0);
    const QPointF b1(cx - 8.5 + sway * 1.3, shelfY - 28.0 + bobA);
    const QPointF b2(cx + 8.5 + sway * 1.0, shelfY - 22.0 + bobB);

    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(dark ? QColor(245, 208, 222, 125) : QColor(156, 68, 98, 125), 0.95));
    QPainterPath s1;
    s1.moveTo(knot);
    s1.quadTo(cx - 2.0 + sway * 0.5, shelfY - 14.0, b1.x(), b1.y() + 4.5);
    painter.drawPath(s1);
    QPainterPath s2;
    s2.moveTo(knot);
    s2.quadTo(cx + 2.0 + sway * 0.4, shelfY - 11.0, b2.x(), b2.y() + 3.5);
    painter.drawPath(s2);

    painter.setPen(Qt::NoPen);
    painter.save();
    painter.translate(b2);
    painter.rotate(10.0 + sway * 0.6);
    drawHeart(painter, 15.0, dark ? QColor("#f4729e") : QColor("#ec487d"));
    painter.restore();

    painter.save();
    painter.translate(b1);
    painter.rotate(-9.0 + sway * 0.7);
    drawHeart(painter, 18.0, dark ? QColor("#e11d64") : QColor("#cc1a5a"));
    painter.setBrush(QColor(255, 255, 255, 115));
    painter.drawEllipse(QPointF(-3.2, -3.6), 1.8, 1.1);
    painter.restore();
    painter.restore();
}

void drawDangoDish(QPainter &painter, qreal cx, qreal shelfY, bool dark)
{
    painter.save();
    // Small ceramic plate.
    painter.setPen(QPen(dark ? QColor("#cbd5e1") : QColor("#94a3b8"), 0.9));
    painter.setBrush(dark ? QColor("#f1ece6") : QColor("#f8f5f0"));
    painter.drawEllipse(QPointF(cx, shelfY - 3.0), 17.5, 4.0);

    // Tilted bamboo skewer with pink, white, green dango.
    painter.translate(cx, shelfY - 10.0);
    painter.rotate(-22.0);
    painter.setPen(QPen(dark ? QColor("#c8a97e") : QColor("#a17f52"), 1.6, Qt::SolidLine,
                        Qt::RoundCap));
    painter.drawLine(QPointF(-16.0, 0.0), QPointF(16.0, 0.0));
    painter.setPen(QPen(QColor(0, 0, 0, dark ? 40 : 28), 0.7));
    const QColor cols[3] = {QColor("#f6a6c1"), QColor("#fffdf9"), QColor("#8cc084")};
    for (int i = 0; i < 3; ++i) {
        const qreal dx = -8.0 + i * 8.0;
        painter.setBrush(cols[i]);
        painter.drawEllipse(QPointF(dx, 0.0), 4.6, 4.3);
        painter.setBrush(QColor(255, 255, 255, 120));
        painter.drawEllipse(QPointF(dx - 1.4, -1.6), 1.3, 0.9);
    }
    painter.restore();
}

void drawBookStack(QPainter &painter, qreal cx, qreal shelfY, bool dark)
{
    painter.save();
    painter.setPen(Qt::NoPen);
    const QColor page = dark ? QColor("#efe6d5") : QColor("#f5eee0");
    // Bottom book.
    painter.setBrush(dark ? QColor("#7c3f26") : QColor("#6e3620"));
    painter.drawRoundedRect(QRectF(cx - 17.0, shelfY - 7.5, 34.0, 7.5), 1.8, 1.8);
    painter.setBrush(page);
    painter.drawRect(QRectF(cx - 14.5, shelfY - 5.9, 30.0, 4.3));
    // Middle book.
    painter.setBrush(dark ? QColor("#a85828") : QColor("#964a1c"));
    painter.drawRoundedRect(QRectF(cx - 14.0, shelfY - 14.0, 28.0, 6.8), 1.8, 1.8);
    painter.setBrush(page);
    painter.drawRect(QRectF(cx - 11.8, shelfY - 12.6, 24.4, 3.8));
    // Bookmark ribbon draping gently.
    painter.setBrush(dark ? QColor("#e2a648") : QColor("#c7851c"));
    painter.drawRect(QRectF(cx + 6.5, shelfY - 11.0, 2.2, 11.0));
    // Tiny acorn perched on top.
    drawAcorn(painter, QPointF(cx - 2.0, shelfY - 18.2), 8.2,
              dark ? QColor("#c8783a") : QColor("#a85822"),
              dark ? QColor("#5d3a24") : QColor("#4e2f1d"));
    painter.restore();
}

void drawGoldIngot(QPainter &painter, qreal cx, qreal shelfY, qreal time, bool dark)
{
    painter.save();
    const QColor gold = dark ? QColor("#f5c542") : QColor("#d49e16");
    const QColor shade = dark ? QColor("#c78e14") : QColor("#a87408");
    const QColor shine = QColor("#fff3c4");

    // Stacked coins on the right.
    painter.setPen(QPen(shade, 0.8));
    for (int i = 0; i < 3; ++i) {
        painter.setBrush(i % 2 == 0 ? gold : gold.darker(108));
        painter.drawEllipse(QPointF(cx + 12.0, shelfY - 3.0 - i * 3.6), 7.5, 2.6);
    }

    // Classic boat-shaped yuanbao ingot.
    QPainterPath base;
    base.moveTo(cx - 18.0, shelfY - 8.0);
    base.quadTo(cx - 16.0, shelfY, cx - 2.0, shelfY);
    base.quadTo(cx + 11.0, shelfY, cx + 13.0, shelfY - 8.0);
    base.quadTo(cx - 2.5, shelfY - 4.0, cx - 18.0, shelfY - 8.0);
    base.closeSubpath();
    painter.setPen(QPen(shade, 0.9));
    painter.fillPath(base, gold);
    painter.drawPath(base);

    // Center raised dome.
    painter.setBrush(shine.darker(108));
    painter.drawEllipse(QPointF(cx - 2.5, shelfY - 8.6), 7.4, 5.2);

    const qreal pulse = 0.55 + 0.45 * std::sin(time * 2.6);
    drawSparkle(painter, QPointF(cx - 5.5, shelfY - 12.0), 3.4 + pulse,
                withAlpha(shine, 0.72 + 0.25 * pulse));
    painter.restore();
}

void drawRainBoots(QPainter &painter, qreal cx, qreal shelfY, bool dark)
{
    painter.save();
    const QColor yellow = dark ? QColor("#e8b938") : QColor("#d9a31c");
    const QColor darkY = yellow.darker(118);
    const QColor sole = dark ? QColor("#334155") : QColor("#1e293b");

    auto drawOne = [&](qreal x, const QColor &col) {
        QPainterPath boot;
        boot.moveTo(x - 5.0, shelfY - 22.0);
        boot.lineTo(x + 4.5, shelfY - 22.0);
        boot.lineTo(x + 4.5, shelfY - 6.0);
        boot.quadTo(x + 11.5, shelfY - 5.5, x + 12.0, shelfY - 1.5);
        boot.lineTo(x - 5.0, shelfY - 1.5);
        boot.closeSubpath();
        painter.setPen(QPen(sole, 0.8));
        painter.fillPath(boot, col);
        painter.drawPath(boot);
        // Top cuff & sole.
        painter.setPen(Qt::NoPen);
        painter.setBrush(sole);
        painter.drawRoundedRect(QRectF(x - 5.5, shelfY - 2.4, 18.0, 2.6), 1.0, 1.0);
        painter.setBrush(col.lighter(115));
        painter.drawRoundedRect(QRectF(x - 5.6, shelfY - 23.0, 10.7, 2.8), 1.0, 1.0);
    };

    drawOne(cx - 9.0, darkY);
    drawOne(cx + 2.0, yellow);
    painter.restore();
}

void drawCampLantern(QPainter &painter, qreal cx, qreal shelfY, qreal time,
                     const QPixmap &goldGlow, bool dark)
{
    painter.save();
    const qreal pulse = 0.72 + 0.28 * std::sin(time * 2.8 + 0.9);
    const QColor metal = dark ? QColor("#2c4a3e") : QColor("#243e33");
    const QPointF center(cx, shelfY - 13.0);
    drawGlow(painter, goldGlow, center, 24.0, (dark ? 0.42 : 0.24) * pulse);

    // Handle loop.
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(metal, 1.4, Qt::SolidLine, Qt::RoundCap));
    painter.drawArc(QRectF(cx - 6.0, shelfY - 31.0, 12.0, 10.0), 0, 180 * 16);
    // Warm glass chamber.
    painter.setPen(QPen(metal, 1.2));
    painter.setBrush(withAlpha(QColor("#ffe082"), dark ? 0.78 : 0.65));
    painter.drawRoundedRect(QRectF(cx - 7.5, shelfY - 21.0, 15.0, 15.5), 3.0, 3.0);
    // Inner glowing core.
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(255, 250, 210, 225));
    painter.drawEllipse(QPointF(cx, shelfY - 13.2), 3.0 * (0.9 + 0.1 * pulse), 4.2);
    // Base & roof cap.
    painter.setBrush(metal);
    painter.drawRoundedRect(QRectF(cx - 9.5, shelfY - 5.5, 19.0, 5.5), 1.8, 1.8);
    painter.drawRoundedRect(QRectF(cx - 9.2, shelfY - 24.2, 18.4, 3.8), 1.6, 1.6);
    painter.restore();
}

void drawJackOLantern(QPainter &painter, const QPointF &center, qreal r, qreal glowPulse,
                      bool dark)
{
    painter.save();
    painter.translate(center);
    const QColor glow(255, 178, 72);
    if (dark) {
        QRadialGradient aura(QPointF(0, 0), r * 2.4);
        aura.setColorAt(0.0, withAlpha(glow, 0.24 * glowPulse));
        aura.setColorAt(1.0, QColor(0, 0, 0, 0));
        painter.setBrush(aura);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(0, 0), r * 2.4, r * 2.4);
    }
    // Stem.
    painter.setPen(Qt::NoPen);
    painter.setBrush(dark ? QColor("#3e5932") : QColor("#2f4a24"));
    painter.drawRoundedRect(QRectF(-r * 0.15, -r * 1.18, r * 0.30, r * 0.42), 1.5, 1.5);
    // Pumpkin body.
    const QColor shell = dark ? QColor("#cc6420") : QColor("#b85214");
    const QColor rib = dark ? QColor("#9e4610") : QColor("#8f3808");
    painter.setBrush(rib);
    painter.drawEllipse(QPointF(-r * 0.38, 0), r * 0.62, r * 0.78);
    painter.drawEllipse(QPointF(r * 0.38, 0), r * 0.62, r * 0.78);
    painter.setBrush(shell);
    painter.drawEllipse(QPointF(0, 0), r * 0.56, r * 0.82);
    // Glowing triangle eyes & grin.
    const QColor flame = withAlpha(QColor(255, 224, 130), 0.72 + 0.28 * glowPulse);
    QPainterPath face;
    face.moveTo(-r * 0.40, -r * 0.22);
    face.lineTo(-r * 0.14, -r * 0.22);
    face.lineTo(-r * 0.27, -r * 0.02);
    face.closeSubpath();
    face.moveTo(r * 0.14, -r * 0.22);
    face.lineTo(r * 0.40, -r * 0.22);
    face.lineTo(r * 0.27, -r * 0.02);
    face.closeSubpath();
    face.moveTo(-r * 0.42, r * 0.18);
    face.quadTo(0, r * 0.54, r * 0.42, r * 0.18);
    face.quadTo(0, r * 0.32, -r * 0.42, r * 0.18);
    painter.fillPath(face, flame);
    painter.restore();
}

void drawPaperLantern(QPainter &painter, const QPointF &anchor, qreal stringLen, qreal swayDeg,
                      qreal radius, qreal pulse, bool dark)
{
    painter.save();
    painter.translate(anchor);
    painter.rotate(swayDeg);
    const QColor gold = dark ? QColor("#f5c542") : QColor("#c99618");
    const QColor red = dark ? QColor("#c93228") : QColor("#b32820");
    painter.setPen(QPen(withAlpha(gold, 0.72), 1.0));
    painter.drawLine(QPointF(0, 0), QPointF(0, stringLen));

    const QPointF center(0, stringLen + radius * 1.05);
    if (dark) {
        QRadialGradient aura(center, radius * 2.5);
        aura.setColorAt(0.0, withAlpha(QColor(255, 168, 72), 0.24 * pulse));
        aura.setColorAt(1.0, QColor(0, 0, 0, 0));
        painter.setBrush(aura);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(center, radius * 2.5, radius * 2.5);
    }
    QRadialGradient body(center, radius * 1.1);
    body.setColorAt(0.0, dark ? QColor("#f06848") : QColor("#de4c35"));
    body.setColorAt(1.0, red);
    painter.setPen(Qt::NoPen);
    painter.setBrush(body);
    painter.drawEllipse(center, radius * 1.08, radius * 0.92);

    // Subtle vertical lantern ribs.
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(withAlpha(gold, 0.34), 0.8));
    painter.drawEllipse(center, radius * 0.56, radius * 0.90);

    // Top & bottom gold caps + tassel.
    painter.setPen(Qt::NoPen);
    painter.setBrush(gold);
    painter.drawRoundedRect(
        QRectF(-radius * 0.42, center.y() - radius * 0.96, radius * 0.84, radius * 0.22), 1.2, 1.2);
    painter.drawRoundedRect(
        QRectF(-radius * 0.42, center.y() + radius * 0.74, radius * 0.84, radius * 0.22), 1.2, 1.2);
    painter.setPen(QPen(withAlpha(gold, 0.85), 1.4, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(0, center.y() + radius * 0.96), QPointF(0, center.y() + radius * 1.85));
    painter.restore();
}

void drawTinySpider(QPainter &painter, const QPointF &pos, qreal size, const QColor &color)
{
    painter.save();
    painter.translate(pos);
    painter.setPen(QPen(color, 1.05, Qt::SolidLine, Qt::RoundCap));
    painter.setBrush(Qt::NoBrush);
    for (int side : {-1, 1}) {
        painter.drawLine(QPointF(side * size * 0.35, -size * 0.15),
                         QPointF(side * size * 1.05, -size * 0.55));
        painter.drawLine(QPointF(side * size * 0.42, 0.0), QPointF(side * size * 1.15, -size * 0.05));
        painter.drawLine(QPointF(side * size * 0.38, size * 0.20),
                         QPointF(side * size * 1.05, size * 0.45));
        painter.drawLine(QPointF(side * size * 0.28, size * 0.35),
                         QPointF(side * size * 0.85, size * 0.82));
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(QPointF(0, size * 0.22), size * 0.44, size * 0.52);
    painter.drawEllipse(QPointF(0, -size * 0.28), size * 0.28, size * 0.28);
    painter.restore();
}

void drawWebCorner(QPainter &painter, const QPointF &anchor, qreal startDeg, qreal endDeg,
                   qreal radius, int spokes, const QColor &color)
{
    const int n = std::clamp(spokes, 2, 8);
    painter.save();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(color, 1.0));
    std::array<qreal, 8> angles{};
    for (int i = 0; i < n; ++i) {
        const qreal t = static_cast<qreal>(i) / (n - 1);
        angles[i] = (startDeg + (endDeg - startDeg) * t) * 0.0174532925;
        painter.drawLine(anchor,
                         QPointF(anchor.x() + std::cos(angles[i]) * radius,
                                 anchor.y() + std::sin(angles[i]) * radius));
    }
    for (qreal frac : {0.28, 0.50, 0.72, 0.94}) {
        const qreal r = radius * frac;
        for (int i = 0; i + 1 < n; ++i) {
            const QPointF p1(anchor.x() + std::cos(angles[i]) * r,
                             anchor.y() + std::sin(angles[i]) * r);
            const QPointF p2(anchor.x() + std::cos(angles[i + 1]) * r,
                             anchor.y() + std::sin(angles[i + 1]) * r);
            const QPointF mid = (p1 + p2) * 0.5;
            const QPointF ctrl = anchor + (mid - anchor) * 0.80;
            QPainterPath arc;
            arc.moveTo(p1);
            arc.quadTo(ctrl, p2);
            painter.drawPath(arc);
        }
    }
    painter.restore();
}

void drawDividerGlint(QPainter &painter, qreal y, qreal width, qreal time, const QColor &color)
{
    if (y < 0.0 || width < 100.0) {
        return;
    }
    const qreal phase = std::fmod(time * 0.16, 1.0);
    const qreal x = -90.0 + phase * (width + 180.0);
    QLinearGradient glint(QPointF(x - 65.0, y), QPointF(x + 65.0, y));
    glint.setColorAt(0.0, withAlpha(color, 0.0));
    glint.setColorAt(0.5, color);
    glint.setColorAt(1.0, withAlpha(color, 0.0));
    painter.setPen(Qt::NoPen);
    painter.fillRect(QRectF(x - 65.0, y - 0.5, 130.0, 2.0), glint);
}

bool containsAny(const char *haystack, std::initializer_list<const char *> needles)
{
    if (!haystack) {
        return false;
    }
    for (const char *needle : needles) {
        if (std::strstr(haystack, needle) != nullptr) {
            return true;
        }
    }
    return false;
}

bool isClippedAway(const QWidget *widget, const QWidget *root, QRectF &outRect,
                   bool *topEdgeClipped = nullptr)
{
    if (!widget || !widget->isVisible() || widget->width() <= 0 || widget->height() <= 0) {
        return true;
    }
    const QPoint topLeft = widget->mapTo(root, QPoint(0, 0));
    const qreal rawTop = topLeft.y();
    QRectF r(topLeft.x(), topLeft.y(), widget->width(), widget->height());
    const QWidget *cur = widget->parentWidget();
    while (cur && cur != root) {
        if (!cur->isVisible()) {
            return true;
        }
        const QPoint ct = cur->mapTo(root, QPoint(0, 0));
        r = r.intersected(QRectF(ct.x(), ct.y(), cur->width(), cur->height()));
        if (r.width() < 20.0 || r.height() < 6.0) {
            return true;
        }
        cur = cur->parentWidget();
    }
    r = r.intersected(QRectF(0, 0, root->width(), root->height()));
    if (r.width() < 20.0 || r.height() < 6.0) {
        return true;
    }
    if (topEdgeClipped) {
        *topEdgeClipped = (rawTop < r.top() - 1.5);
    }
    outRect = r;
    return false;
}

}  // namespace

SeasonalOverlay::SeasonalOverlay(QWidget *owner) : QWidget(owner), m_timer(new QTimer(this))
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_TranslucentBackground);
    setFocusPolicy(Qt::NoFocus);

    if (owner) {
        owner->installEventFilter(this);
        m_lastWinPos = owner->pos();
        m_hasWinPos = true;
    }

    m_timer->setInterval(kFrameMs);
    connect(m_timer, &QTimer::timeout, this, &SeasonalOverlay::step);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
            &SeasonalOverlay::refreshEffect);
    syncToWindow();
    refreshEffect();
}

SeasonalOverlay::SeasonalOverlay(SeasonalEffect effect, const PreviewLayout &layout)
    : QWidget(nullptr),
      m_effect(effect),
      m_preview(true),
      m_previewProgressGroove(layout.progressGroove),
      m_previewProgressRatio(layout.progressRatio)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_TranslucentBackground);
    setFocusPolicy(Qt::NoFocus);

    const QSize sz = layout.virtualSize.isValid() ? layout.virtualSize : QSize(750, 392);
    resize(sz);
    m_lastSize = sz;
    m_footerTop = layout.footerTop;
    m_effectsEnabled = (effect != SeasonalEffect::None);
    m_fireworkCooldown = 2.4;

    if (m_effect == SeasonalEffect::None) {
        return;
    }

    seedParticles(particleCountFor(m_effect));
    if (m_effect == SeasonalEffect::Snow) {
        const qreal w = sz.width();
        const qreal h = sz.height();
        int fakeId = 1;
        auto addSurface = [&](const QRectF &edge, const QRectF &clip, qreal maxDepth,
                              qreal cornerInset, qreal drape, bool isFloor, bool isButton) {
            Surface s;
            s.edge = edge;
            s.clipRect = clip;
            s.maxDepth = maxDepth;
            s.cornerInset = cornerInset;
            s.drape = drape;
            s.isFloor = isFloor;
            s.isButton = isButton;
            s.seedPhase = fakeId * 1.37;
            seedInitialSnow(s);
            SurfaceKey key{reinterpret_cast<const QWidget *>(static_cast<std::uintptr_t>(fakeId)),
                           0};
            m_surfaces.emplace(key, std::move(s));
            ++fakeId;
        };

        if (m_footerTop >= 0.0) {
            addSurface(QRectF(0.0, m_footerTop, w, 1.0), QRectF(0.0, 0.0, w, h), 9.0, 0.0, 2.0,
                       false, false);
        }
        addSurface(QRectF(0.0, h, w, 1.0), QRectF(0.0, 0.0, w, h), kFooterFloorMaxDepth, 0.0, 0.0,
                   true, false);
        for (const QRectF &r : layout.cardRects) {
            addSurface(QRectF(r.left(), r.top(), r.width(), 1.0), r.adjusted(0.0, -28.0, 0.0, 12.0),
                       8.0, 10.0, 2.0, false, false);
        }
        for (const QRectF &r : layout.buttonRects) {
            addSurface(QRectF(r.left(), r.top(), r.width(), 1.0), r.adjusted(0.0, -24.0, 0.0, 10.0),
                       6.0, 8.0, 1.6, false, true);
        }
    } else if (m_effect == SeasonalEffect::Leaves) {
        seedCornerLeaves();
    } else if (m_effect == SeasonalEffect::Petals) {
        seedRestingPetals();
    } else if (m_effect == SeasonalEffect::Confetti) {
        spawnFirework(sz.width() * 0.78, sz.height() * 0.25, true);
        spawnFirework(sz.width() * 0.22, sz.height() * 0.22, false);
    }

    // Warm up ambient sparks, ripples, and falling motion so frame 1 already looks alive.
    for (int i = 0; i < 18; ++i) {
        advance(0.04, true);
    }
}

void SeasonalOverlay::ensureSnowSprites(bool dark)
{
    const int slot = dark ? 1 : 0;
    if (m_spritesReady[slot]) {
        return;
    }
    const QColor core = dark ? QColor(255, 255, 255, 255) : QColor(125, 168, 212, 235);
    const QColor halo = dark ? QColor(215, 235, 255, 230) : QColor(158, 198, 232, 200);
    m_snowSprites[slot][0] = makeBokehSprite(24, core, halo, 0.22);
    m_snowSprites[slot][1] = makeBokehSprite(32, core, halo, 0.30);
    m_snowSprites[slot][2] = makeCrystalSprite(48, core, halo);
    m_spritesReady[slot] = true;
}

void SeasonalOverlay::ensureGlowSprites()
{
    if (m_glowsReady) {
        return;
    }
    m_glowSprites[kGlowWhite] = makeGlowSprite(QColor(230, 244, 255));
    m_glowSprites[kGlowAmber] = makeGlowSprite(QColor(248, 168, 72));
    m_glowSprites[kGlowGold] = makeGlowSprite(QColor(246, 206, 98));
    m_glowSprites[kGlowTeal] = makeGlowSprite(QColor(92, 224, 212));
    m_glowSprites[kGlowPink] = makeGlowSprite(QColor(244, 114, 152));
    m_glowSprites[kGlowRed] = makeGlowSprite(QColor(214, 78, 78));
    m_glowsReady = true;
}

void SeasonalOverlay::ensureVignetteCache(bool dark)
{
    const int slot = dark ? 1 : 0;
    if (m_vignetteSize[slot] == size() && m_vignetteEffect[slot] == m_effect &&
        !m_vignetteCache[slot].isNull()) {
        return;
    }
    m_vignetteSize[slot] = size();
    m_vignetteEffect[slot] = m_effect;
    if (width() <= 0 || height() <= 0) {
        m_vignetteCache[slot] = QPixmap();
        return;
    }
    m_vignetteCache[slot] = QPixmap(size());
    m_vignetteCache[slot].fill(Qt::transparent);
    QPainter p(&m_vignetteCache[slot]);
    p.setPen(Qt::NoPen);
    const qreal w = width();
    const qreal h = height();
    if (m_effect == SeasonalEffect::Snow) {
        const qreal r = std::min<qreal>(210.0, w * 0.28);
        const QColor frost = dark ? QColor(200, 228, 255) : QColor(150, 190, 225);
        for (const QPointF &corner : {QPointF(0, 0), QPointF(w, 0), QPointF(0, h), QPointF(w, h)}) {
            QRadialGradient fg(corner, r);
            fg.setColorAt(0.0, withAlpha(frost, 1.0));
            fg.setColorAt(1.0, withAlpha(frost, 0.0));
            p.setBrush(fg);
            p.drawEllipse(corner, r, r);
        }
    } else if (m_effect == SeasonalEffect::Hearts) {
        const qreal r = std::min<qreal>(230.0, w * 0.35);
        const QColor blush = dark ? QColor(244, 114, 152, 28) : QColor(225, 29, 98, 16);
        for (const QPointF &corner : {QPointF(0, h), QPointF(w, h)}) {
            QRadialGradient glow(corner, r);
            glow.setColorAt(0.0, blush);
            glow.setColorAt(1.0, QColor(0, 0, 0, 0));
            p.setBrush(glow);
            p.drawEllipse(corner, r, r);
        }
    } else if (m_effect == SeasonalEffect::Bats) {
        const QPointF moonCenter(w - 58.0, 44.0);
        const qreal moonR = 20.0;
        if (dark) {
            QRadialGradient halo(moonCenter, moonR * 2.5);
            halo.setColorAt(0.0, QColor(232, 224, 248, 34));
            halo.setColorAt(1.0, QColor(0, 0, 0, 0));
            p.setBrush(halo);
            p.drawEllipse(moonCenter, moonR * 2.5, moonR * 2.5);
        }
        p.setRenderHint(QPainter::Antialiasing, true);
        QPainterPath outer;
        outer.addEllipse(moonCenter, moonR, moonR);
        QPainterPath cutout;
        cutout.addEllipse(moonCenter + QPointF(-7.5, -4.5), moonR * 0.86, moonR * 0.86);
        p.fillPath(outer.subtracted(cutout),
                   dark ? QColor(242, 236, 222, 168) : QColor(112, 86, 138, 92));
    }
}

void SeasonalOverlay::syncTimerState()
{
    if (m_preview || !m_timer) {
        return;
    }
    const QWidget *owner = parentWidget();
    const bool active = m_effectsEnabled && m_effect != SeasonalEffect::None && isVisible() &&
                        owner && owner->isVisible() && !owner->isMinimized() &&
                        owner->isActiveWindow();
    if (active) {
        if (!m_timer->isActive()) {
            m_elapsed.restart();
            m_timer->start();
        }
    } else {
        m_timer->stop();
    }
}

void SeasonalOverlay::setEffectsEnabled(bool enabled)
{
    if (m_preview) {
        m_effectsEnabled = enabled;
        return;
    }
    if (m_effectsEnabled == enabled) {
        return;
    }
    m_effectsEnabled = enabled;
    if (!m_effectsEnabled) {
        m_timer->stop();
        hide();
        return;
    }
    m_effect = SeasonalEffect::None;
    refreshEffect();
}

void SeasonalOverlay::celebrate()
{
    if (!m_effectsEnabled || m_effect == SeasonalEffect::None || !isVisible()) {
        return;
    }
    pokeProp(false, 1.12);
    pokeProp(true, 1.12);
    update();
}

void SeasonalOverlay::resetTransientMotion()
{
    m_hasWinPos = false;
    m_hasCursor = false;
    m_pendingShakeX = 0.0;
    m_pendingShakeY = 0.0;
    m_winVx = 0.0;
    m_winVy = 0.0;
    m_turbulence = 0.0;
    m_swayVel = 0.0;
}

void SeasonalOverlay::handleOwnerResize()
{
    const QSize newSize = size();
    if (newSize.width() <= 0 || newSize.height() <= 0) {
        return;
    }
    if (m_effect != SeasonalEffect::None) {
        const bool wasTiny = m_lastSize.width() < 120 || m_lastSize.height() < 120;
        const bool nowValid = newSize.width() >= 120 && newSize.height() >= 120;
        if ((m_needsReseed || wasTiny) && nowValid) {
            m_needsReseed = false;
            m_lastSize = newSize;
            seedParticles(particleCountFor(m_effect));
            m_sparks.clear();
            if (m_effect == SeasonalEffect::Leaves) {
                seedCornerLeaves();
            } else if (m_effect == SeasonalEffect::Petals) {
                seedRestingPetals();
            }
        } else if (!wasTiny && nowValid && m_lastSize != newSize) {
            const qreal sx = static_cast<qreal>(newSize.width()) / m_lastSize.width();
            const qreal sy = static_cast<qreal>(newSize.height()) / m_lastSize.height();
            for (Particle &p : m_particles) {
                p.x = std::clamp<qreal>(p.x * sx, 0.0, newSize.width());
                p.y = std::clamp<qreal>(p.y * sy, 0.0, newSize.height());
            }
            for (RestingLeaf &leaf : m_cornerLeaves) {
                if (leaf.scattered) {
                    leaf.sx *= sx;
                    leaf.sy *= sy;
                }
            }
            for (Spark &sp : m_sparks) {
                sp.x *= sx;
                sp.y *= sy;
            }
            m_lastSize = newSize;
        } else if (m_lastSize.isEmpty()) {
            m_lastSize = newSize;
        }
    } else {
        m_lastSize = newSize;
    }
    resetTransientMotion();
    updateFooterTop();
    if (m_effect == SeasonalEffect::Snow) {
        rebuildSurfaces();
    }
}

void SeasonalOverlay::syncToWindow()
{
    if (m_preview) {
        return;
    }
    if (QWidget *owner = parentWidget()) {
        const QSize nextSize = owner->size();
        const bool resized = (size() != nextSize);
        setGeometry(0, 0, nextSize.width(), nextSize.height());
        if (resized) {
            handleOwnerResize();
        } else {
            updateFooterTop();
        }
        if (!m_hasWinPos) {
            m_lastWinPos = owner->pos();
            m_hasWinPos = true;
        }
    }
}

void SeasonalOverlay::updateFooterTop()
{
    m_footerTop = -1.0;
    QWidget *owner = parentWidget();
    if (!owner) {
        return;
    }
    if (!m_footerWidget) {
        const auto widgets = owner->findChildren<QWidget *>();
        for (QWidget *w : widgets) {
            if (w && containsAny(w->metaObject()->className(), {"PlayerFooter"})) {
                m_footerWidget = w;
                break;
            }
        }
    }
    if (!m_progressSlider) {
        m_progressSlider = owner->findChild<QSlider *>(QStringLiteral("ProgressSlider"));
    }
    if (m_footerWidget && m_footerWidget->isVisible()) {
        m_footerTop = m_footerWidget->mapTo(owner, QPoint(0, 0)).y();
    }
    hookScrollBars();
}

void SeasonalOverlay::hookScrollBars()
{
    QWidget *owner = parentWidget();
    if (!owner) {
        return;
    }
    const auto areas = owner->findChildren<QAbstractScrollArea *>();
    for (QAbstractScrollArea *area : areas) {
        if (!area) {
            continue;
        }
        for (QScrollBar *bar : {area->verticalScrollBar(), area->horizontalScrollBar()}) {
            if (!bar) {
                continue;
            }
            const bool already = std::any_of(m_scrollBars.begin(), m_scrollBars.end(),
                                             [bar](const QPointer<QScrollBar> &p) {
                                                 return p.data() == bar;
                                             });
            if (already) {
                continue;
            }
            m_scrollBars.emplace_back(bar);
            connect(bar, &QScrollBar::valueChanged, this, [this] {
                if (m_effect == SeasonalEffect::Snow && m_effectsEnabled && isVisible()) {
                    rebuildSurfaces();
                    update();
                }
            });
        }
    }
    m_scrollBars.erase(std::remove_if(m_scrollBars.begin(), m_scrollBars.end(),
                                      [](const QPointer<QScrollBar> &p) { return p.isNull(); }),
                       m_scrollBars.end());
}

bool SeasonalOverlay::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == parentWidget() && m_effect != SeasonalEffect::None) {
        const QWidget *owner = parentWidget();
        switch (event->type()) {
        case QEvent::Move: {
            if (!owner || !owner->isVisible() || owner->isMinimized() ||
                !owner->isActiveWindow()) {
                m_hasWinPos = false;
                break;
            }
            const QPoint pos = owner->pos();
            if (m_hasWinPos) {
                const qreal dx = pos.x() - m_lastWinPos.x();
                const qreal dy = pos.y() - m_lastWinPos.y();
                if (std::hypot(dx, dy) <= 120.0) {
                    m_pendingShakeX = std::clamp<qreal>(m_pendingShakeX + dx, -48.0, 48.0);
                    m_pendingShakeY = std::clamp<qreal>(m_pendingShakeY + dy, -48.0, 48.0);
                } else {
                    m_winVx = 0.0;
                    m_winVy = 0.0;
                }
            }
            m_lastWinPos = pos;
            m_hasWinPos = true;
            break;
        }
        case QEvent::Resize:
            if (owner) {
                setGeometry(0, 0, owner->width(), owner->height());
            }
            handleOwnerResize();
            break;
        case QEvent::WindowActivate:
            resetTransientMotion();
            syncTimerState();
            update();
            break;
        case QEvent::WindowDeactivate:
        case QEvent::Hide:
            resetTransientMotion();
            syncTimerState();
            break;
        case QEvent::Show:
            resetTransientMotion();
            syncTimerState();
            break;
        case QEvent::WindowStateChange:
            resetTransientMotion();
            syncTimerState();
            break;
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void SeasonalOverlay::refreshEffect()
{
    if (m_preview || !m_timer) {
        return;
    }
    if (!m_effectsEnabled) {
        m_effect = currentTheme().seasonalEffect;
        m_timer->stop();
        hide();
        return;
    }
    const SeasonalEffect next = currentTheme().seasonalEffect;
    if (next == m_effect && isVisible()) {
        return;
    }
    m_effect = next;
    m_surfaces.clear();
    m_sparks.clear();
    m_cornerLeaves.clear();
    m_spritesReady = {false, false};
    m_vignetteCache = {QPixmap(), QPixmap()};
    m_turbulence = 0.0;
    m_spiderDrop = 0.0;
    m_spiderVel = 0.0;
    m_sway = 0.0;
    m_swayVel = 0.0;
    m_leftBounce = 0.0;
    m_leftBounceVel = 0.0;
    m_rightBounce = 0.0;
    m_rightBounceVel = 0.0;
    m_propCooldown = 0.0;
    m_frostPulse = 0.0;
    m_fireworkCooldown = 2.2;
    m_seedInitialSnow = (m_effect == SeasonalEffect::Snow);
    const int count = particleCountFor(m_effect);
    if (count <= 0) {
        m_timer->stop();
        m_particles.clear();
        m_needsReseed = false;
        hide();
        return;
    }
    syncToWindow();
    m_lastSize = size();
    m_needsReseed = (width() < 120 || height() < 120);
    seedParticles(count);
    if (m_effect == SeasonalEffect::Snow) {
        rebuildSurfaces();
    } else if (m_effect == SeasonalEffect::Leaves) {
        seedCornerLeaves();
    } else if (m_effect == SeasonalEffect::Petals) {
        seedRestingPetals();
    }
    resetTransientMotion();
    show();
    syncTimerState();
    update();
}

void SeasonalOverlay::seedInitialSnow(Surface &surface)
{
    surface.depth.fill(0.0);
    const int mounds = surface.isButton ? (1 + (randUnit() > 0.45 ? 1 : 0))
                                        : (surface.isFloor ? 5 : 3);
    for (int m = 0; m < mounds; ++m) {
        const qreal center = 0.12 + (m + 0.15 + randUnit() * 0.70) * (0.76 / mounds);
        const qreal sigma = surface.isButton ? (0.18 + randUnit() * 0.14)
                                             : (surface.isFloor ? (0.11 + randUnit() * 0.09)
                                                                : (0.09 + randUnit() * 0.11));
        const qreal amp = surface.isFloor ? (3.5 + randUnit() * 3.5)
                                          : surface.maxDepth * (0.34 + randUnit() * 0.46);
        for (int b = 0; b < kPileBins; ++b) {
            const qreal t = static_cast<qreal>(b) / (kPileBins - 1);
            const qreal d = (t - center) / sigma;
            const qreal h = amp * std::exp(-0.5 * d * d);
            surface.depth[b] = std::min(surface.maxDepth, std::max(surface.depth[b], h));
        }
    }
    for (int b = 0; b < kPileBins; ++b) {
        const qreal t = static_cast<qreal>(b) / (kPileBins - 1);
        const qreal ripple = 0.90 + 0.12 * std::sin(t * kTwoPi * 4.0 + surface.seedPhase);
        surface.depth[b] *= ripple;
        if (surface.depth[b] < 0.75) {
            surface.depth[b] = 0.0;
        }
    }
}

void SeasonalOverlay::seedCornerLeaves()
{
    m_cornerLeaves.clear();
    m_cornerLeaves.reserve(20);
    for (int side = 0; side < 2; ++side) {
        for (int i = 0; i < 10; ++i) {
            RestingLeaf leaf;
            leaf.rightSide = (side == 1);
            leaf.relX = randUnit() * randUnit();
            leaf.offsetY = 3.0 + randUnit() * 14.0;
            leaf.angle = (randUnit() - 0.5) * 2.1;
            leaf.size = 11.0 + randUnit() * 7.5;
            leaf.alpha = 0.58 + randUnit() * 0.28;
            leaf.variant = static_cast<int>(randUnit() * 4.0) % 4;
            m_cornerLeaves.push_back(leaf);
        }
    }
}

void SeasonalOverlay::seedRestingPetals()
{
    m_cornerLeaves.clear();
    m_cornerLeaves.reserve(16);
    for (int side = 0; side < 2; ++side) {
        for (int i = 0; i < 8; ++i) {
            RestingLeaf petal;
            petal.rightSide = (side == 1);
            petal.relX = randUnit() * randUnit();
            petal.offsetY = 2.5 + randUnit() * 9.0;
            petal.angle = (randUnit() - 0.5) * 2.6;
            petal.size = 6.5 + randUnit() * 4.0;
            petal.alpha = 0.52 + randUnit() * 0.30;
            petal.variant = i % 2;
            m_cornerLeaves.push_back(petal);
        }
    }
}

void SeasonalOverlay::scatterCornerLeaves(qreal strength, qreal dirX, qreal dirY)
{
    const qreal w = std::max(1, width());
    const qreal h = std::max(1, height());
    for (RestingLeaf &leaf : m_cornerLeaves) {
        if (leaf.scattered) {
            continue;
        }
        if (randUnit() < std::min<qreal>(0.92, strength * 0.85)) {
            leaf.scattered = true;
            const qreal band = std::min<qreal>(140.0, w * 0.22);
            leaf.sx = leaf.rightSide ? (w - leaf.relX * band - 10.0) : (leaf.relX * band + 10.0);
            leaf.sy = h - leaf.offsetY;
            leaf.vx = dirX * 0.8 + (leaf.rightSide ? -1.0 : 1.0) * (35.0 + randUnit() * 95.0);
            leaf.vy = dirY * 0.5 - (90.0 + randUnit() * 115.0) * strength;
            leaf.spin = (randUnit() - 0.5) * 6.0;
        }
    }
}

void SeasonalOverlay::spawnFirework(qreal cx, qreal cy, bool doubleRing)
{
    const int rays = 14 + static_cast<int>(randUnit() * 8.0);
    const int palette = static_cast<int>(randUnit() * 3.0) % 3;
    for (int i = 0; i < rays; ++i) {
        if (static_cast<int>(m_sparks.size()) >= kMaxSparks) {
            break;
        }
        const qreal a = (static_cast<qreal>(i) / rays) * kTwoPi + (randUnit() - 0.5) * 0.16;
        const qreal spd = 52.0 + randUnit() * 44.0;
        Spark sp;
        sp.x = cx;
        sp.y = cy;
        sp.vx = std::cos(a) * spd;
        sp.vy = std::sin(a) * spd;
        sp.maxLife = 1.0 + randUnit() * 0.55;
        sp.life = sp.maxLife;
        sp.size = 1.7 + randUnit() * 1.4;
        sp.variant = palette;
        m_sparks.push_back(sp);
    }
    if (doubleRing) {
        const int inner = 10;
        for (int i = 0; i < inner; ++i) {
            if (static_cast<int>(m_sparks.size()) >= kMaxSparks) {
                break;
            }
            const qreal a = (static_cast<qreal>(i) / inner) * kTwoPi + 0.18;
            const qreal spd = 28.0 + randUnit() * 16.0;
            Spark sp;
            sp.x = cx;
            sp.y = cy;
            sp.vx = std::cos(a) * spd;
            sp.vy = std::sin(a) * spd;
            sp.maxLife = 0.78 + randUnit() * 0.35;
            sp.life = sp.maxLife;
            sp.size = 1.3 + randUnit() * 0.9;
            sp.variant = (palette + 1) % 3;
            m_sparks.push_back(sp);
        }
    }
}

void SeasonalOverlay::seedParticles(int count)
{
    m_particles.clear();
    m_particles.reserve(kMaxParticles);
    const qreal w = std::max(1, width());
    const qreal h = std::max(1, height());
    for (int i = 0; i < count; ++i) {
        Particle p;
        p.x = randUnit() * w;
        p.y = randUnit() * h;
        p.phase = randUnit() * kTwoPi;
        p.angle = randUnit() * kTwoPi;
        p.variant = static_cast<int>(randUnit() * 4.0) % 4;

        switch (m_effect) {
        case SeasonalEffect::Snow: {
            const qreal roll = randUnit();
            if (roll < 0.50) {
                p.layer = 0;
                p.size = 5.5 + randUnit() * 3.5;
                p.speedY = 18.0 + randUnit() * 16.0;
                p.driftAmp = 6.0 + randUnit() * 10.0;
                p.driftSpeed = 0.45 + randUnit() * 0.55;
                p.alpha = 0.26 + randUnit() * 0.18;
            } else if (roll < 0.85) {
                p.layer = 1;
                p.size = 9.0 + randUnit() * 4.5;
                p.speedY = 28.0 + randUnit() * 24.0;
                p.driftAmp = 10.0 + randUnit() * 16.0;
                p.driftSpeed = 0.65 + randUnit() * 0.75;
                p.alpha = 0.46 + randUnit() * 0.24;
            } else {
                p.layer = 2;
                p.size = 13.0 + randUnit() * 5.0;
                p.speedY = 34.0 + randUnit() * 26.0;
                p.driftAmp = 14.0 + randUnit() * 20.0;
                p.driftSpeed = 0.55 + randUnit() * 0.65;
                p.spin = (randUnit() - 0.5) * 1.1;
                p.alpha = 0.58 + randUnit() * 0.26;
            }
            break;
        }
        case SeasonalEffect::Confetti:
            p.size = 4.5 + randUnit() * 3.5;
            p.speedY = 24.0 + randUnit() * 34.0;
            p.driftAmp = 14.0 + randUnit() * 20.0;
            p.driftSpeed = 0.9 + randUnit() * 1.2;
            p.spin = (randUnit() - 0.5) * 3.8;
            p.alpha = 0.48 + randUnit() * 0.30;
            break;
        case SeasonalEffect::Petals:
            p.size = 7.0 + randUnit() * 5.0;
            p.speedY = 20.0 + randUnit() * 26.0;
            p.driftAmp = 20.0 + randUnit() * 26.0;
            p.driftSpeed = 0.65 + randUnit() * 0.85;
            p.spin = (randUnit() - 0.5) * 2.2;
            p.alpha = 0.50 + randUnit() * 0.32;
            break;
        case SeasonalEffect::Leaves:
            p.size = 12.0 + randUnit() * 7.0;
            p.speedY = 24.0 + randUnit() * 28.0;
            p.driftAmp = 24.0 + randUnit() * 32.0;
            p.driftSpeed = 0.75 + randUnit() * 0.95;
            p.spin = (randUnit() - 0.5) * 2.8;
            p.alpha = 0.52 + randUnit() * 0.28;
            break;
        case SeasonalEffect::Hearts: {
            const bool bg = i < count / 3;
            p.layer = bg ? 0 : 1;
            p.size = bg ? (16.0 + randUnit() * 10.0) : (7.5 + randUnit() * 5.5);
            p.speedY = bg ? -(11.0 + randUnit() * 10.0) : -(18.0 + randUnit() * 22.0);
            p.driftAmp = 10.0 + randUnit() * 16.0;
            p.driftSpeed = 0.55 + randUnit() * 0.75;
            p.alpha = bg ? (0.08 + randUnit() * 0.08) : (0.28 + randUnit() * 0.26);
            break;
        }
        case SeasonalEffect::Bats:
            p.size = 14.0 + randUnit() * 11.0;
            p.speedY = (randUnit() - 0.5) * 14.0;
            p.driftAmp = 34.0 + randUnit() * 44.0;
            p.driftSpeed = 4.6 + randUnit() * 2.4;
            p.alpha = 0.44 + randUnit() * 0.28;
            p.y = h * (0.08 + randUnit() * 0.58);
            break;
        case SeasonalEffect::Lanterns:
            p.size = 2.0 + randUnit() * 2.8;
            p.speedY = -(18.0 + randUnit() * 26.0);
            p.driftAmp = 8.0 + randUnit() * 14.0;
            p.driftSpeed = 0.65 + randUnit() * 0.8;
            p.alpha = 0.42 + randUnit() * 0.36;
            break;
        case SeasonalEffect::Rain:
            p.layer = randUnit() < 0.45 ? 0 : 1;
            p.size = p.layer == 0 ? (9.0 + randUnit() * 5.0) : (14.0 + randUnit() * 8.0);
            p.speedY = p.layer == 0 ? (280.0 + randUnit() * 90.0) : (400.0 + randUnit() * 120.0);
            p.driftAmp = 0.0;
            p.driftSpeed = 0.0;
            p.alpha = p.layer == 0 ? (0.14 + randUnit() * 0.10) : (0.26 + randUnit() * 0.14);
            break;
        case SeasonalEffect::Fireflies:
            p.size = 2.2 + randUnit() * 2.6;
            p.speedY = (randUnit() - 0.5) * 12.0;
            p.driftAmp = 14.0 + randUnit() * 22.0;
            p.driftSpeed = 0.45 + randUnit() * 0.55;
            p.alpha = 0.45 + randUnit() * 0.45;
            break;
        case SeasonalEffect::None:
            break;
        }
        m_particles.push_back(p);
    }
}

void SeasonalOverlay::spawnFlakeAt(qreal x, qreal y, qreal vx, qreal vy, qreal size, int layer)
{
    if (static_cast<int>(m_particles.size()) >= kMaxParticles) {
        return;
    }
    Particle p;
    p.x = x;
    p.y = y;
    p.vx = vx;
    p.vy = vy;
    p.layer = std::clamp(layer, 0, 2);
    p.size = size;
    p.speedY = 24.0 + randUnit() * 32.0;
    p.driftAmp = 8.0 + randUnit() * 14.0;
    p.driftSpeed = 0.6 + randUnit() * 0.9;
    p.phase = randUnit() * kTwoPi;
    p.angle = randUnit() * kTwoPi;
    p.spin = (p.layer == 2) ? (randUnit() - 0.5) * 1.6 : 0.0;
    p.alpha = p.layer == 0 ? 0.36 : (p.layer == 1 ? 0.60 : 0.74);
    p.burst = true;
    m_particles.push_back(p);
}

void SeasonalOverlay::spawnDroppedSnow(qreal x, qreal y, qreal vx, qreal vy, qreal mass,
                                       qreal dropMinY, bool toFloorOnly)
{
    if (mass <= 0.05) {
        return;
    }
    if (static_cast<int>(m_particles.size()) >= kMaxParticles) {
        // Merge mass into an existing nearby dropped clump rather than losing snow volume.
        for (Particle &existing : m_particles) {
            if (existing.dropped && std::abs(existing.x - x) < 42.0) {
                existing.snowMass = std::min<qreal>(8.0, existing.snowMass + mass);
                existing.size = std::clamp<qreal>(5.5 + existing.snowMass * 1.9, 6.0, 15.0);
                return;
            }
        }
        return;
    }
    Particle p;
    p.x = x;
    p.y = y;
    p.vx = std::clamp<qreal>(vx, -200.0, 200.0);
    p.vy = std::clamp<qreal>(vy, -90.0, 120.0);
    p.snowMass = mass;
    p.dropMinY = dropMinY;
    p.toFloorOnly = toFloorOnly;
    p.dropped = true;
    p.burst = true;
    p.layer = 1;
    p.size = std::clamp<qreal>(5.5 + mass * 1.9, 6.0, 15.0);
    p.speedY = 0.0;
    p.driftAmp = 0.0;
    p.driftSpeed = 0.0;
    p.phase = randUnit() * kTwoPi;
    p.alpha = 0.88 + randUnit() * 0.10;
    m_particles.push_back(p);
}

void SeasonalOverlay::spawnBurstFlakes(int count, qreal impulseX, qreal impulseY)
{
    const qreal w = std::max(1, width());
    const qreal h = std::max(1, height());
    for (int i = 0; i < count; ++i) {
        if (static_cast<int>(m_particles.size()) >= kMaxParticles) {
            break;
        }
        const int layer = randUnit() < 0.25 ? 2 : (randUnit() < 0.6 ? 1 : 0);
        const qreal sz = layer == 2 ? (13.0 + randUnit() * 4.0)
                                    : (layer == 1 ? (8.5 + randUnit() * 4.0) : (5.5 + randUnit() * 3.0));
        spawnFlakeAt(randUnit() * w, randUnit() * h * 0.75,
                     impulseX + (randUnit() - 0.5) * 140.0,
                     impulseY + (randUnit() - 0.5) * 100.0, sz, layer);
    }
}

qreal SeasonalOverlay::particleRenderX(const Particle &p) const
{
    if (m_effect == SeasonalEffect::Bats || m_effect == SeasonalEffect::Rain) {
        return p.x;
    }
    return p.x + std::sin(m_time * p.driftSpeed + p.phase) * p.driftAmp;
}

void SeasonalOverlay::rebuildSurfaces()
{
    QWidget *owner = parentWidget();
    if (!owner || m_effect != SeasonalEffect::Snow) {
        return;
    }
    ++m_surfaceStamp;
    hookScrollBars();

    qreal footerTop = height();
    const auto widgets = owner->findChildren<QWidget *>();
    m_footerTop = -1.0;
    for (QWidget *w : widgets) {
        if (w && w->isVisible() && containsAny(w->metaObject()->className(), {"PlayerFooter"})) {
            const qreal y = w->mapTo(owner, QPoint(0, 0)).y();
            footerTop = std::min(footerTop, y);
            m_footerTop = y;
        }
    }
    if (!m_progressSlider) {
        m_progressSlider = owner->findChild<QSlider *>(QStringLiteral("ProgressSlider"));
    }

    bool addedAny = false;
    const auto upsert = [&](const QWidget *w, int subIndex, const QRectF &edge,
                            const QRectF &clipRect, qreal maxDepth, qreal cornerInset,
                            qreal drape, bool isFloor = false, bool isButton = false) {
        if (edge.width() < 28.0) {
            return;
        }
        SurfaceKey key{w, subIndex};
        const auto [it, inserted] = m_surfaces.try_emplace(key);
        Surface &s = it->second;
        s.edge = edge;
        s.clipRect = clipRect;
        s.maxDepth = maxDepth;
        s.cornerInset = std::min(cornerInset, edge.width() * 0.22);
        s.drape = drape;
        s.isFloor = isFloor;
        s.isButton = isButton;
        s.seenFrame = m_surfaceStamp;
        if (inserted) {
            s.seedPhase = randUnit() * kTwoPi;
            if (m_seedInitialSnow) {
                seedInitialSnow(s);
            }
            addedAny = true;
        }
    };

    const QRectF fullClip(0, 0, width(), height());
    const qreal floorLimit = (m_footerTop >= 0.0) ? kFooterFloorMaxDepth : kWindowFloorMaxDepth;
    upsert(owner, 999999, QRectF(0, height() - 1.0, width(), 1.0), fullClip, floorLimit, 0.0,
           0.0, true, false);

    for (QWidget *w : widgets) {
        if (!w || w == this || !w->isVisible()) {
            continue;
        }
        const char *cls = w->metaObject()->className();
        const QString name = w->objectName();

        if (const auto *view = qobject_cast<const QAbstractItemView *>(w)) {
            QWidget *vp = view->viewport();
            if (!vp || !vp->isVisible() || !view->model()) {
                continue;
            }
            const QPoint vpTopLeft = vp->mapTo(owner, QPoint(0, 0));
            const QRect vpClip(0, 0, vp->width(), vp->height());
            QRectF viewClip(vpTopLeft.x(), vpTopLeft.y() - 14.0, vp->width(), vp->height() + 14.0);
            viewClip = viewClip.intersected(QRectF(0, 0, width(), footerTop));

            qreal topInset = 6.0;
            qreal sideCorner = 14.0;
            if (const QAbstractItemDelegate *del = view->itemDelegate()) {
                const char *dcls = del->metaObject()->className();
                if (std::strstr(dcls, "StoreCardDelegate") != nullptr) {
                    topInset = 5.0;
                    sideCorner = 14.0;
                } else if (std::strstr(dcls, "PlaylistCardDelegate") != nullptr) {
                    topInset = 8.0;
                    sideCorner = 16.0;
                }
            }

            const int rows = view->model()->rowCount(view->rootIndex());
            const int maxRows = std::min(rows, 200);
            int startRow = 0;
            if (const QModelIndex first = view->indexAt(QPoint(20, 8)); first.isValid()) {
                startRow = std::max(0, first.row() - 1);
            }
            int added = 0;
            for (int r = startRow; r < maxRows && added < 24; ++r) {
                const QModelIndex idx = view->model()->index(r, 0, view->rootIndex());
                if (!idx.isValid()) {
                    continue;
                }
                const QRect vr = view->visualRect(idx);
                if (vr.top() > vp->height()) {
                    break;
                }
                if (vr.bottom() < 0 || !vr.intersects(vpClip)) {
                    continue;
                }
                const qreal topY = vpTopLeft.y() + vr.top() + topInset;
                if (topY < vpTopLeft.y() + 2.0 || topY < 10.0 || topY >= footerTop - 6.0) {
                    continue;
                }
                const qreal leftX = vpTopLeft.x() + vr.left() + 20.0;
                const qreal cardW = vr.width() - 40.0;
                upsert(view, r, QRectF(leftX, topY, cardW, 1.0), viewClip, 11.5, sideCorner, 1.6);
                ++added;
            }
            continue;
        }

        if (qobject_cast<const QAbstractButton *>(w)) {
            if (containsAny(cls, {"ToggleSwitch", "InlineSwitch", "SidebarItem", "NavTab",
                                  "ThemeCard", "ThemeToggle", "IconButton"})) {
                continue;
            }
            if (w->width() < 34 || w->height() < 24) {
                continue;
            }
            QRectF rect;
            bool topClipped = false;
            if (isClippedAway(w, owner, rect, &topClipped) || topClipped) {
                continue;
            }
            if (rect.top() < 8.0 || rect.top() > height() - 12.0) {
                continue;
            }
            const bool isLarge = w->width() >= 90;
            upsert(w, -1, QRectF(rect.left(), rect.top(), rect.width(), 1.0),
                   QRectF(rect.left() - 6.0, rect.top() - 18.0, rect.width() + 12.0, 26.0)
                       .intersected(fullClip),
                   isLarge ? 8.5 : 7.0, std::min<qreal>(12.0, rect.height() * 0.40), 1.4, false,
                   true);
            continue;
        }

        if (containsAny(cls, {"PlayerFooter"})) {
            QRectF rect;
            if (!isClippedAway(w, owner, rect)) {
                upsert(w, -1, QRectF(rect.left(), rect.top(), rect.width(), 1.0), fullClip, 12.0,
                       4.0, 1.8);
            }
            continue;
        }

        if (containsAny(cls, {"ThemeCard", "SettingCard", "SettingsPanel", "AppInfoCard",
                              "UpdateOverviewCard", "BulkToolbar", "StateCard"}) ||
            name == QLatin1String("SettingsGroupCard")) {
            QRectF rect;
            bool topClipped = false;
            if (isClippedAway(w, owner, rect, &topClipped) || topClipped) {
                continue;
            }
            if (rect.top() < 8.0 || rect.top() > height() - 20.0) {
                continue;
            }
            upsert(w, -1, QRectF(rect.left(), rect.top(), rect.width(), 1.0),
                   QRectF(rect.left() - 4.0, rect.top() - 18.0, rect.width() + 8.0, 26.0)
                       .intersected(fullClip),
                   10.5, 12.0, 1.5);
        }
    }

    for (auto it = m_surfaces.begin(); it != m_surfaces.end();) {
        if (it->second.seenFrame != m_surfaceStamp) {
            it = m_surfaces.erase(it);
        } else {
            ++it;
        }
    }
    if (addedAny && m_seedInitialSnow && owner->isVisible() && width() > 100 && height() > 100) {
        m_seedInitialSnow = false;
    }
}

void SeasonalOverlay::shedSnow(qreal strength, qreal dirX, qreal dirY)
{
    const qreal fraction = std::clamp(strength * 0.56, 0.16, 0.90);
    const bool dropToFloor = (strength >= 0.28);
    for (auto &[key, s] : m_surfaces) {
        (void)key;
        if (s.isFloor) {
            // Snow on the ground shifts slightly instead of vanishing into thin air.
            const int dir = dirX >= 0.0 ? 1 : -1;
            const qreal shift = std::clamp<qreal>(strength * 0.22, 0.0, 0.28);
            for (int i = 0; i < kPileBins; ++i) {
                const int b = dir > 0 ? (kPileBins - 1 - i) : i;
                const int nb = b + dir;
                if (nb < 0 || nb >= kPileBins || s.depth[b] < 1.2) {
                    continue;
                }
                const qreal move = s.depth[b] * shift;
                s.depth[b] -= move;
                s.depth[nb] = std::min(s.maxDepth, s.depth[nb] + move);
            }
            continue;
        }
        const qreal left = s.edge.left() + s.cornerInset;
        const qreal span = std::max<qreal>(1.0, s.edge.width() - s.cornerInset * 2.0);
        const qreal binW = span / kPileBins;
        for (int b = 0; b < kPileBins; b += 2) {
            qreal batchMass = 0.0;
            int count = 0;
            for (int k = b; k < std::min(kPileBins, b + 2); ++k) {
                if (s.depth[k] < 0.65) {
                    continue;
                }
                const qreal shed = s.depth[k] * fraction;
                s.depth[k] -= shed;
                if (s.depth[k] < 0.45) {
                    batchMass += s.depth[k];
                    s.depth[k] = 0.0;
                }
                batchMass += shed;
                ++count;
            }
            if (batchMass >= 0.7 && count > 0) {
                const qreal fx = left + (b + 1.0 + (randUnit() - 0.5) * 0.8) * binW;
                spawnDroppedSnow(fx, s.edge.top() + 1.0,
                                 dirX * 0.55 + (randUnit() - 0.5) * 95.0,
                                 std::min<qreal>(45.0, dirY * 0.25 - 10.0 + randUnit() * 25.0),
                                 batchMass * 0.92, s.edge.top() + 12.0, dropToFloor);
            }
        }
    }
}

void SeasonalOverlay::applyShake(qreal dx, qreal dy, qreal dt)
{
    const qreal dist = std::hypot(dx, dy);
    if (dist < 0.5) {
        return;
    }
    const qreal safeDt = std::max<qreal>(0.01, dt);
    const qreal instantVx = dx / safeDt;
    const qreal instantVy = dy / safeDt;
    const qreal accelX = instantVx - m_winVx;
    const qreal accelY = instantVy - m_winVy;
    m_winVx = instantVx * 0.65 + m_winVx * 0.35;
    m_winVy = instantVy * 0.65 + m_winVy * 0.35;

    const qreal impulseX = std::clamp(-dx * 8.5, -220.0, 220.0);
    const qreal impulseY = std::clamp(-dy * 7.5, -180.0, 180.0);
    m_swayVel = std::clamp(m_swayVel - dx * 0.22, -16.0, 16.0);

    for (Particle &p : m_particles) {
        const qreal factor = 0.65 + randUnit() * 0.7;
        if (m_effect == SeasonalEffect::Bats) {
            p.vx = std::clamp(p.vx + impulseX * factor * 0.35, -p.driftAmp * 0.35, 160.0);
            p.vy = std::clamp(p.vy + impulseY * factor * 0.45, -120.0, 120.0);
        } else if (m_effect != SeasonalEffect::Rain) {
            p.vx = std::clamp(p.vx + impulseX * factor, -280.0, 280.0);
            p.vy = std::clamp(p.vy + impulseY * factor, -240.0, 240.0);
        }
    }

    const qreal accelMag = std::hypot(accelX, accelY);
    if (dist > 6.0 || accelMag > 450.0) {
        const qreal strength = std::clamp(std::max(dist / 36.0, accelMag / 2200.0), 0.15, 1.0);
        m_turbulence = std::min<qreal>(1.0, m_turbulence + strength * 0.6);
        if (m_propCooldown <= 0.0 && strength > 0.34) {
            pokeProp(false, strength);
            pokeProp(true, strength);
        }
        switch (m_effect) {
        case SeasonalEffect::Snow:
            m_frostPulse = std::min<qreal>(1.0, m_frostPulse + strength * 0.55);
            shedSnow(strength, -dx * 5.0, -dy * 4.0);
            if (strength > 0.32) {
                spawnBurstFlakes(static_cast<int>(strength * 10.0), impulseX * 0.5,
                                 impulseY * 0.4);
            }
            break;
        case SeasonalEffect::Bats:
            m_spiderVel = std::max(m_spiderVel, 85.0 + strength * 165.0);
            if (strength > 0.45 && static_cast<int>(m_particles.size()) < 14) {
                Particle b;
                b.x = -24.0;
                b.y = height() * (0.12 + randUnit() * 0.42);
                b.vx = 120.0 + randUnit() * 80.0;
                b.size = 15.0 + randUnit() * 9.0;
                b.driftAmp = 65.0 + randUnit() * 35.0;
                b.driftSpeed = 6.5 + randUnit() * 2.0;
                b.phase = randUnit() * kTwoPi;
                b.alpha = 0.55;
                b.burst = true;
                m_particles.push_back(b);
            }
            break;
        case SeasonalEffect::Confetti:
            if (strength > 0.38) {
                const qreal fx = width() * (0.18 + randUnit() * 0.64);
                const qreal fy = height() * (0.16 + randUnit() * 0.28);
                spawnFirework(fx, fy, true);
                m_fireworkCooldown = 4.5;
            }
            break;
        case SeasonalEffect::Leaves:
            scatterCornerLeaves(strength, -dx * 3.5, -dy * 2.0);
            break;
        case SeasonalEffect::Petals:
            scatterCornerLeaves(strength * 0.85, -dx * 2.5, -dy * 1.5);
            if (strength > 0.32 && static_cast<int>(m_particles.size()) < kMaxParticles) {
                for (int i = 0; i < 3; ++i) {
                    Particle p;
                    p.x = width() - 18.0 - randUnit() * 110.0;
                    p.y = 14.0 + randUnit() * 54.0;
                    p.vx = -60.0 - randUnit() * 75.0;
                    p.vy = -10.0 + randUnit() * 35.0;
                    p.size = 7.0 + randUnit() * 4.5;
                    p.speedY = 22.0 + randUnit() * 24.0;
                    p.driftAmp = 20.0 + randUnit() * 24.0;
                    p.driftSpeed = 0.8 + randUnit() * 0.9;
                    p.phase = randUnit() * kTwoPi;
                    p.spin = (randUnit() - 0.5) * 3.0;
                    p.alpha = 0.65;
                    p.burst = true;
                    m_particles.push_back(p);
                }
            }
            break;
        case SeasonalEffect::Hearts:
            if (strength > 0.36 && static_cast<int>(m_particles.size()) < 34) {
                for (int i = 0; i < 4; ++i) {
                    Particle p;
                    p.x = width() * (0.28 + randUnit() * 0.44);
                    p.y = height() - 12.0;
                    p.vx = (randUnit() - 0.5) * 90.0;
                    p.vy = -(45.0 + randUnit() * 45.0);
                    p.layer = 1;
                    p.size = 7.5 + randUnit() * 4.5;
                    p.speedY = -(24.0 + randUnit() * 22.0);
                    p.driftAmp = 14.0 + randUnit() * 16.0;
                    p.driftSpeed = 0.8 + randUnit() * 0.8;
                    p.phase = randUnit() * kTwoPi;
                    p.alpha = 0.45;
                    p.burst = true;
                    m_particles.push_back(p);
                }
            }
            break;
        case SeasonalEffect::Lanterns:
            if (strength > 0.32 && static_cast<int>(m_sparks.size()) < kMaxSparks - 12) {
                for (int i = 0; i < 8; ++i) {
                    Spark sp;
                    sp.x = randUnit() * width();
                    sp.y = height() - 8.0;
                    sp.vx = (randUnit() - 0.5) * 45.0;
                    sp.vy = -(45.0 + randUnit() * 55.0);
                    sp.maxLife = 1.6 + randUnit() * 1.2;
                    sp.life = sp.maxLife;
                    sp.size = 2.0 + randUnit() * 1.8;
                    m_sparks.push_back(sp);
                }
            }
            break;
        case SeasonalEffect::Rain:
        case SeasonalEffect::Fireflies:
        case SeasonalEffect::None:
            break;
        }
    }
}

void SeasonalOverlay::pokeProp(bool rightSide, qreal strength)
{
    const qreal clamped = std::clamp<qreal>(strength, 0.4, 1.2);
    if (rightSide) {
        m_rightBounceVel = std::max<qreal>(m_rightBounceVel, 7.5 * clamped);
    } else {
        m_leftBounceVel = std::max<qreal>(m_leftBounceVel, 7.5 * clamped);
    }
    m_propCooldown = 0.38;

    const qreal sy = (m_footerTop >= 0.0) ? m_footerTop : height();
    const qreal px = rightSide ? (width() - 48.0) : 46.0;
    const qreal py = sy - 18.0;

    switch (m_effect) {
    case SeasonalEffect::Snow:
        for (int i = 0; i < 6; ++i) {
            spawnFlakeAt(px + (randUnit() - 0.5) * 26.0, py,
                         (randUnit() - 0.5) * 110.0, -(55.0 + randUnit() * 75.0),
                         6.5 + randUnit() * 5.0, randUnit() < 0.35 ? 2 : 1);
        }
        break;
    case SeasonalEffect::Bats:
    case SeasonalEffect::Lanterns:
        for (int i = 0; i < 7; ++i) {
            if (static_cast<int>(m_sparks.size()) >= kMaxSparks - 4) {
                break;
            }
            Spark sp;
            sp.x = px + (randUnit() - 0.5) * 22.0;
            sp.y = py;
            sp.vx = (randUnit() - 0.5) * 65.0;
            sp.vy = -(48.0 + randUnit() * 62.0);
            sp.maxLife = 0.9 + randUnit() * 0.7;
            sp.life = sp.maxLife;
            sp.size = 2.0 + randUnit() * 1.8;
            m_sparks.push_back(sp);
        }
        break;
    case SeasonalEffect::Confetti:
        spawnFirework(px, py - 22.0, false);
        break;
    case SeasonalEffect::Hearts:
        for (int i = 0; i < 4; ++i) {
            if (static_cast<int>(m_particles.size()) >= kMaxParticles) {
                break;
            }
            Particle p;
            p.x = px + (randUnit() - 0.5) * 20.0;
            p.y = py;
            p.vx = (randUnit() - 0.5) * 70.0;
            p.vy = -(55.0 + randUnit() * 45.0);
            p.layer = 1;
            p.size = 7.5 + randUnit() * 4.0;
            p.speedY = -(24.0 + randUnit() * 20.0);
            p.driftAmp = 10.0 + randUnit() * 12.0;
            p.driftSpeed = 0.9;
            p.phase = randUnit() * kTwoPi;
            p.alpha = 0.65;
            p.burst = true;
            m_particles.push_back(p);
        }
        break;
    case SeasonalEffect::Petals:
    case SeasonalEffect::Leaves:
        for (int i = 0; i < 5; ++i) {
            if (static_cast<int>(m_particles.size()) >= kMaxParticles) {
                break;
            }
            Particle p;
            p.x = px + (randUnit() - 0.5) * 22.0;
            p.y = py;
            p.vx = (randUnit() - 0.5) * 95.0;
            p.vy = -(65.0 + randUnit() * 55.0);
            p.size = m_effect == SeasonalEffect::Petals ? (7.5 + randUnit() * 4.0)
                                                        : (11.5 + randUnit() * 5.0);
            p.speedY = 22.0 + randUnit() * 24.0;
            p.driftAmp = 18.0 + randUnit() * 20.0;
            p.driftSpeed = 0.9;
            p.phase = randUnit() * kTwoPi;
            p.spin = (randUnit() - 0.5) * 4.0;
            p.variant = i % 4;
            p.alpha = 0.72;
            p.burst = true;
            m_particles.push_back(p);
        }
        break;
    case SeasonalEffect::Rain:
        for (int i = 0; i < 3; ++i) {
            if (static_cast<int>(m_sparks.size()) >= kMaxSparks - 2) {
                break;
            }
            Spark r;
            r.x = px + (randUnit() - 0.5) * 24.0;
            r.y = sy;
            r.maxLife = 0.55 + randUnit() * 0.2;
            r.life = r.maxLife;
            r.size = 10.0 + randUnit() * 8.0;
            m_sparks.push_back(r);
        }
        break;
    case SeasonalEffect::Fireflies:
        for (int i = 0; i < 5; ++i) {
            if (static_cast<int>(m_particles.size()) >= 42) {
                break;
            }
            Particle p;
            p.x = px + (randUnit() - 0.5) * 16.0;
            p.y = py;
            p.vx = (randUnit() - 0.5) * 75.0;
            p.vy = -(35.0 + randUnit() * 45.0);
            p.size = 2.4 + randUnit() * 2.0;
            p.speedY = -8.0;
            p.driftAmp = 14.0;
            p.driftSpeed = 0.6;
            p.phase = randUnit() * kTwoPi;
            p.alpha = 0.85;
            p.burst = true;
            m_particles.push_back(p);
        }
        break;
    case SeasonalEffect::None:
        break;
    }
}

void SeasonalOverlay::brushCursor()
{
    QWidget *owner = parentWidget();
    if (!owner || !owner->isVisible() || owner->isMinimized() || !owner->isActiveWindow()) {
        m_hasCursor = false;
        return;
    }
    const QPoint pos = owner->mapFromGlobal(QCursor::pos());
    if (!m_hasCursor) {
        m_lastCursor = pos;
        m_hasCursor = true;
        return;
    }
    const qreal dx = pos.x() - m_lastCursor.x();
    const qreal dy = pos.y() - m_lastCursor.y();
    m_lastCursor = pos;
    const qreal speed = std::hypot(dx, dy);
    if (speed < 3.0 || speed > 140.0 || !QRect(0, 0, width(), height()).contains(pos)) {
        return;
    }
    const qreal cdx = std::clamp<qreal>(dx, -48.0, 48.0);
    const qreal cdy = std::clamp<qreal>(dy, -48.0, 48.0);

    const qreal radius = 52.0;
    const qreal r2 = radius * radius;
    if (m_effect != SeasonalEffect::Rain) {
        for (Particle &p : m_particles) {
            const qreal ox = particleRenderX(p) - pos.x();
            const qreal oy = p.y - pos.y();
            const qreal d2 = ox * ox + oy * oy;
            if (d2 < r2 && d2 > 1.0) {
                const qreal push = (1.0 - std::sqrt(d2) / radius) * 1.4;
                if (m_effect == SeasonalEffect::Bats) {
                    p.vx = std::clamp(p.vx + cdx * push * 0.4, -p.driftAmp * 0.35, 160.0);
                    p.vy = std::clamp(p.vy + cdy * push * 0.6, -120.0, 120.0);
                } else {
                    p.vx = std::clamp(p.vx + cdx * push, -220.0, 220.0);
                    p.vy = std::clamp(p.vy + cdy * push, -180.0, 180.0);
                }
            }
        }
    }

    if (m_effect == SeasonalEffect::Snow) {
        const bool dragging = (QApplication::mouseButtons() & Qt::LeftButton) != 0;
        const qreal knockFrac = dragging ? 0.80 : 0.55;
        const qreal hitPad = dragging ? 26.0 : 20.0;
        for (auto &[key, s] : m_surfaces) {
            (void)key;
            const qreal left = s.edge.left() + s.cornerInset;
            const qreal right = s.edge.right() - s.cornerInset;
            if (pos.x() < left - 14 || pos.x() > right + 14 ||
                std::abs(pos.y() - s.edge.top()) > hitPad) {
                continue;
            }
            const qreal span = std::max<qreal>(1.0, right - left);
            const qreal rel = (pos.x() - left) / span;
            const int center = std::clamp(static_cast<int>(rel * kPileBins), 0, kPileBins - 1);
            const int radiusBins = dragging ? 3 : 2;
            if (s.isFloor) {
                // Shovel floor snow sideways along the drag direction.
                const int pushDir = (cdx >= 0.0) ? 1 : -1;
                for (int b = std::max(0, center - radiusBins);
                     b <= std::min(kPileBins - 1, center + radiusBins); ++b) {
                    const int target = std::clamp(b + pushDir * 2, 0, kPileBins - 1);
                    if (target == b || s.depth[b] < 0.8) {
                        continue;
                    }
                    const qreal moved = s.depth[b] * (dragging ? 0.48 : 0.30);
                    s.depth[b] -= moved;
                    s.depth[target] = std::min(s.maxDepth, s.depth[target] + moved);
                }
                continue;
            }
            qreal batchMass = 0.0;
            qreal weightedX = 0.0;
            for (int b = std::max(0, center - radiusBins);
                 b <= std::min(kPileBins - 1, center + radiusBins); ++b) {
                if (s.depth[b] > 0.55) {
                    const qreal knock = s.depth[b] * knockFrac;
                    s.depth[b] -= knock;
                    qreal removed = knock;
                    if (s.depth[b] < 0.45) {
                        removed += s.depth[b];
                        s.depth[b] = 0.0;
                    }
                    batchMass += removed;
                    const qreal fx = left + (b + 0.5) * (span / kPileBins);
                    weightedX += fx * removed;
                }
            }
            if (batchMass > 0.45) {
                const qreal avgX = weightedX / batchMass;
                const int clumps = batchMass > 5.0 ? 3 : (batchMass > 2.2 ? 2 : 1);
                const qreal perMass = batchMass / clumps;
                for (int c = 0; c < clumps; ++c) {
                    spawnDroppedSnow(avgX + (randUnit() - 0.5) * 18.0, s.edge.top() + 2.0,
                                     cdx * 2.8 + (randUnit() - 0.5) * 60.0,
                                     std::clamp<qreal>(cdy * 1.4, -20.0, 50.0) + 12.0,
                                     perMass, s.edge.top() + 14.0, dragging);
                }
            }
        }
    } else if ((m_effect == SeasonalEffect::Leaves || m_effect == SeasonalEffect::Petals) &&
               pos.y() > height() - 48) {
        const qreal band = std::min<qreal>(150.0, width() * 0.24);
        if (pos.x() < band || pos.x() > width() - band) {
            scatterCornerLeaves(0.55, cdx * 2.5, cdy * 1.5);
        }
    }

    // Hover/swipe interactivity on left and right PlayerFooter shelf props.
    if (m_propCooldown <= 0.0) {
        const qreal sy = (m_footerTop >= 0.0) ? m_footerTop : height();
        if (pos.y() >= sy - 46.0 && pos.y() <= sy + 6.0) {
            if (pos.x() >= 8.0 && pos.x() <= 88.0) {
                pokeProp(false, 0.95);
            } else if (pos.x() >= width() - 90.0 && pos.x() <= width() - 8.0) {
                pokeProp(true, 0.95);
            }
        }
    }
}

void SeasonalOverlay::smoothPiles()
{
    for (auto &[key, s] : m_surfaces) {
        (void)key;
        const qreal slopeLimit = s.isFloor ? kFloorMaxSlope : kMaxSlope;
        for (int b = 0; b + 1 < kPileBins; ++b) {
            const qreal diff = s.depth[b] - s.depth[b + 1];
            if (std::abs(diff) > slopeLimit) {
                const qreal slide = (diff > 0 ? (diff - slopeLimit) : (diff + slopeLimit)) * 0.36;
                s.depth[b] -= slide;
                s.depth[b + 1] += slide;
            }
        }
        std::array<qreal, kPileBins> next = s.depth;
        for (int b = 0; b < kPileBins; ++b) {
            const qreal l = s.depth[std::max(0, b - 1)];
            const qreal c = s.depth[b];
            const qreal r = s.depth[std::min(kPileBins - 1, b + 1)];
            next[b] = c * 0.86 + (l + r) * 0.07;
        }
        s.depth = next;
    }
}

void SeasonalOverlay::settleSnow()
{
    const qreal w = std::max(1, width());
    const qreal h = std::max(1, height());
    Surface *floorSurface = nullptr;
    for (auto &[key, s] : m_surfaces) {
        (void)key;
        if (s.isFloor) {
            floorSurface = &s;
            break;
        }
    }
    const auto depositOn = [](Surface &s, qreal px, qreal amount) {
        const qreal left = s.edge.left() + s.cornerInset;
        const qreal right = s.edge.right() - s.cornerInset;
        const qreal rel = std::clamp<qreal>((px - left) / std::max<qreal>(1.0, right - left),
                                            0.0, 1.0);
        const int bin = std::clamp(static_cast<int>(rel * kPileBins), 0, kPileBins - 1);
        s.depth[bin] = std::min(s.maxDepth, s.depth[bin] + amount);
        if (bin > 0) {
            s.depth[bin - 1] = std::min(s.maxDepth, s.depth[bin - 1] + amount * 0.58);
        }
        if (bin + 1 < kPileBins) {
            s.depth[bin + 1] = std::min(s.maxDepth, s.depth[bin + 1] + amount * 0.58);
        }
        if (s.isFloor && bin > 1) {
            s.depth[bin - 2] = std::min(s.maxDepth, s.depth[bin - 2] + amount * 0.28);
        }
        if (s.isFloor && bin + 2 < kPileBins) {
            s.depth[bin + 2] = std::min(s.maxDepth, s.depth[bin + 2] + amount * 0.28);
        }
    };

    for (auto it = m_particles.begin(); it != m_particles.end();) {
        Particle &p = *it;
        if (!p.dropped && p.vy < -10.0) {
            ++it;
            continue;
        }
        bool landed = false;
        const qreal px = p.dropped ? p.x : particleRenderX(p);
        if (p.dropped) {
            // Real falling snow clumps land only below the ledge they dropped from.
            for (auto &[key, s] : m_surfaces) {
                (void)key;
                if (p.toFloorOnly && !s.isFloor) {
                    continue;
                }
                const qreal hitY = s.isFloor ? (h - 2.0 - s.depth[std::clamp(
                                                              static_cast<int>(
                                                                  std::clamp<qreal>(px / w, 0.0,
                                                                                    1.0) *
                                                                  kPileBins),
                                                              0, kPileBins - 1)] *
                                                              0.35)
                                             : s.edge.top();
                if (!s.isFloor && hitY <= p.dropMinY) {
                    continue;
                }
                const qreal left = s.edge.left() + s.cornerInset;
                const qreal right = s.edge.right() - s.cornerInset;
                if (px < left || px > right) {
                    continue;
                }
                const qreal band = s.isFloor ? 18.0 : 9.0;
                if (p.vy >= 0.0 && p.y >= hitY - 4.0 && p.y <= hitY + band) {
                    const qreal add =
                        std::max<qreal>(0.65, p.snowMass * (s.isFloor ? 0.85 : 0.65));
                    depositOn(s, px, add);
                    landed = true;
                    break;
                }
            }
            if (!landed && p.y >= h - 2.0 && floorSurface) {
                depositOn(*floorSurface, px, std::max<qreal>(0.65, p.snowMass * 0.85));
                landed = true;
            }
        } else if (std::abs(p.vx) < 85.0 && m_turbulence < 0.55) {
            for (auto &[key, s] : m_surfaces) {
                (void)key;
                const qreal left = s.edge.left() + s.cornerInset;
                const qreal right = s.edge.right() - s.cornerInset;
                if (px < left || px > right) {
                    continue;
                }
                const qreal hitY = s.edge.top();
                if (p.y >= hitY - 6.0 && p.y <= hitY + 6.0) {
                    const qreal rel = (px - left) / std::max<qreal>(1.0, right - left);
                    const int bin = std::clamp(static_cast<int>(rel * kPileBins), 0, kPileBins - 1);
                    if (s.depth[bin] < s.maxDepth) {
                        const qreal add = (s.isFloor ? 0.95 : 0.85) + p.layer * 0.28;
                        depositOn(s, px, add);
                        landed = true;
                        break;
                    }
                }
            }
        }
        if (landed || p.y > h + p.size * 2.0) {
            if (p.burst) {
                it = m_particles.erase(it);
                continue;
            }
            p.y = -p.size * 2.0;
            p.x = randUnit() * w;
            p.vx = 0.0;
            p.vy = 0.0;
        }
        ++it;
    }
}

void SeasonalOverlay::stepPreview(qreal dt)
{
    if (!m_preview || m_effect == SeasonalEffect::None) {
        return;
    }
    advance(std::clamp<qreal>(dt, 0.008, 0.064), true);
}

void SeasonalOverlay::step()
{
    if (m_preview || m_effect == SeasonalEffect::None || width() <= 0 || height() <= 0) {
        return;
    }
    const QWidget *owner = parentWidget();
    if (!owner || !owner->isVisible() || owner->isMinimized() || !owner->isActiveWindow()) {
        m_timer->stop();
        return;
    }
    const qreal dt = m_elapsed.isValid()
                         ? std::clamp<qreal>(m_elapsed.restart() / 1000.0, 0.008, 0.064)
                         : (kFrameMs / 1000.0);
    if (!m_elapsed.isValid()) {
        m_elapsed.start();
    }
    advance(dt, false);
    update();
}

void SeasonalOverlay::advance(qreal dt, bool isPreview)
{
    if (m_effect == SeasonalEffect::None || width() <= 0 || height() <= 0) {
        return;
    }
    ++m_frame;
    m_time += dt;

    if (!isPreview) {
        if (m_effect == SeasonalEffect::Snow && (m_frame % kSurfaceRefreshFrames == 1)) {
            rebuildSurfaces();
        }

        if (m_pendingShakeX != 0.0 || m_pendingShakeY != 0.0) {
            applyShake(m_pendingShakeX, m_pendingShakeY, dt);
            m_pendingShakeX = 0.0;
            m_pendingShakeY = 0.0;
        } else {
            m_winVx *= 0.85;
            m_winVy *= 0.85;
        }
        brushCursor();
    }
    m_turbulence *= 0.96;
    m_frostPulse *= 0.965;

    const qreal swayAccel = -14.0 * m_sway - 2.6 * m_swayVel;
    m_swayVel += swayAccel * dt;
    m_sway = std::clamp<qreal>(m_sway + m_swayVel * dt, -6.5, 6.5);

    m_propCooldown = std::max<qreal>(0.0, m_propCooldown - dt);
    m_leftBounceVel += (-56.0 * m_leftBounce - 6.8 * m_leftBounceVel) * dt;
    m_leftBounce = std::clamp<qreal>(m_leftBounce + m_leftBounceVel * dt, -0.4, 1.0);
    m_rightBounceVel += (-56.0 * m_rightBounce - 6.8 * m_rightBounceVel) * dt;
    m_rightBounce = std::clamp<qreal>(m_rightBounce + m_rightBounceVel * dt, -0.4, 1.0);

    const qreal w = width();
    const qreal h = height();
    const qreal damp = std::pow(0.22, dt);
    const qreal dropAir = std::pow(0.45, dt);
    for (Particle &p : m_particles) {
        if (p.dropped) {
            p.vx *= dropAir;
            p.vy = std::min<qreal>(360.0, p.vy + kSnowGravity * dt);
            p.x = std::clamp<qreal>(p.x + p.vx * dt, 4.0, std::max<qreal>(4.0, w - 4.0));
            p.y += p.vy * dt;
            continue;
        }
        p.vx *= damp;
        p.vy *= damp;
        if (m_effect == SeasonalEffect::Bats) {
            p.x += (p.driftAmp + p.vx) * dt;
            p.y += (std::sin(m_time * 1.3 + p.phase) * 16.0 + p.vy) * dt;
            if (p.x > w + p.size * 2.5) {
                if (p.burst) {
                    p.x = w + 999.0;
                } else {
                    p.x = -p.size * 2.5;
                    p.y = h * (0.08 + randUnit() * 0.56);
                }
            }
            continue;
        }
        if (m_effect == SeasonalEffect::Rain) {
            const qreal slant = -p.speedY * 0.14;
            p.x += slant * dt;
            p.y += p.speedY * dt;
            if (p.y > h + 16.0) {
                if (static_cast<int>(m_sparks.size()) < 26 && randUnit() < 0.45) {
                    Spark r;
                    r.x = std::clamp<qreal>(p.x, 8.0, w - 8.0);
                    r.y = (m_footerTop >= 0.0 && randUnit() < 0.55) ? m_footerTop : (h - 2.0);
                    r.maxLife = 0.55 + randUnit() * 0.25;
                    r.life = r.maxLife;
                    r.size = 6.0 + randUnit() * 6.0;
                    m_sparks.push_back(r);
                }
                p.y = -20.0 - randUnit() * 40.0;
                p.x = randUnit() * (w + 100.0);
            }
            if (p.x < -30.0) {
                p.x += w + 60.0;
            }
            continue;
        }
        if (m_effect == SeasonalEffect::Fireflies) {
            p.x += (std::cos(m_time * 0.42 + p.phase) * 14.0 + p.vx) * dt;
            p.y += (std::sin(m_time * 0.56 + p.phase * 1.4) * 11.0 + p.speedY * 0.2 + p.vy) * dt;
            p.x = wrapMod(p.x + w, w);
            p.y = wrapMod(p.y + h, h);
            continue;
        }

        const qreal swirl = m_turbulence * std::sin(m_time * 3.8 + p.phase) * 65.0;
        p.x += (p.vx + swirl) * dt;
        p.y += (p.speedY + p.vy) * dt;
        p.angle += p.spin * dt;
        if (p.x < -24.0) {
            p.x += w + 48.0;
        } else if (p.x > w + 24.0) {
            p.x -= w + 48.0;
        }
        if (m_effect != SeasonalEffect::Snow) {
            if (p.speedY > 0.0 && p.y > h + p.size * 2.0) {
                if (p.burst) {
                    p.y = h + 999.0;
                } else {
                    p.y = -p.size * 2.0;
                    p.x = wrapMod(p.x + w * 0.29, w);
                }
            } else if (p.speedY < 0.0 && p.y < -p.size * 2.0) {
                if (p.burst) {
                    p.y = -999.0;
                } else {
                    p.y = h + p.size * 2.0;
                    p.x = wrapMod(p.x + w * 0.31, w);
                }
            }
        }
    }
    if (m_effect != SeasonalEffect::Snow) {
        m_particles.erase(std::remove_if(m_particles.begin(), m_particles.end(),
                                         [w, h](const Particle &p) {
                                             return p.burst &&
                                                    (p.y > h + 200.0 || p.y < -200.0 ||
                                                     p.x > w + 200.0);
                                         }),
                          m_particles.end());
    }

    if (m_effect == SeasonalEffect::Snow) {
        settleSnow();
        if (m_frame % 12 == 0) {
            smoothPiles();
        }
    } else if (m_effect == SeasonalEffect::Bats) {
        const qreal accel = -2.6 * m_spiderDrop - 2.1 * m_spiderVel;
        m_spiderVel += accel * dt;
        m_spiderDrop = std::clamp<qreal>(m_spiderDrop + m_spiderVel * dt, 0.0, 140.0);
        if (randUnit() < 0.14 && static_cast<int>(m_sparks.size()) < 26) {
            Spark sp;
            sp.x = randUnit() * w;
            sp.y = h - 4.0;
            sp.vx = (randUnit() - 0.5) * 18.0;
            sp.vy = -(22.0 + randUnit() * 28.0);
            sp.maxLife = 2.6 + randUnit() * 1.8;
            sp.life = sp.maxLife;
            sp.size = 1.6 + randUnit() * 1.6;
            m_sparks.push_back(sp);
        }
    } else if (m_effect == SeasonalEffect::Confetti) {
        m_fireworkCooldown -= dt;
        if (m_fireworkCooldown <= 0.0) {
            const bool rightCorner = randUnit() > 0.5;
            const qreal fx = rightCorner ? (w * (0.72 + randUnit() * 0.18))
                                         : (w * (0.10 + randUnit() * 0.18));
            const qreal fy = h * (0.14 + randUnit() * 0.24);
            spawnFirework(fx, fy, randUnit() < 0.45);
            m_fireworkCooldown = isPreview ? (2.4 + randUnit() * 1.4) : (5.5 + randUnit() * 4.5);
        }
        if (randUnit() < 0.16 && static_cast<int>(m_sparks.size()) < kMaxSparks - 24) {
            Spark sp;
            sp.x = randUnit() * w;
            sp.y = h - 2.0;
            sp.vx = (randUnit() - 0.5) * 10.0;
            sp.vy = -(28.0 + randUnit() * 28.0);
            sp.maxLife = 3.2 + randUnit() * 1.8;
            sp.life = sp.maxLife;
            sp.size = 2.2 + randUnit() * 2.2;
            sp.variant = 99;
            m_sparks.push_back(sp);
        }
    } else if (m_effect == SeasonalEffect::Lanterns) {
        if (randUnit() < 0.16 && static_cast<int>(m_sparks.size()) < 28) {
            Spark sp;
            sp.x = randUnit() * w;
            sp.y = h - 4.0;
            sp.vx = (randUnit() - 0.5) * 16.0;
            sp.vy = -(24.0 + randUnit() * 26.0);
            sp.maxLife = 2.8 + randUnit() * 1.8;
            sp.life = sp.maxLife;
            sp.size = 1.6 + randUnit() * 1.6;
            m_sparks.push_back(sp);
        }
    } else if (m_effect == SeasonalEffect::Petals) {
        if (randUnit() < 0.12 && static_cast<int>(m_sparks.size()) < 22) {
            Spark sp;
            sp.x = randUnit() * w;
            sp.y = randUnit() * h;
            sp.vx = 10.0 + randUnit() * 14.0;
            sp.vy = -4.0 + randUnit() * 10.0;
            sp.maxLife = 2.8 + randUnit() * 1.8;
            sp.life = sp.maxLife;
            sp.size = 1.4 + randUnit() * 1.3;
            m_sparks.push_back(sp);
        }
    } else if (m_effect == SeasonalEffect::Leaves) {
        if (randUnit() < 0.12 && static_cast<int>(m_sparks.size()) < 20) {
            Spark sp;
            sp.x = -8.0;
            sp.y = randUnit() * h;
            sp.vx = 18.0 + randUnit() * 20.0;
            sp.vy = 2.0 + randUnit() * 8.0;
            sp.maxLife = 3.4 + randUnit() * 1.6;
            sp.life = sp.maxLife;
            sp.size = 1.4 + randUnit() * 1.3;
            m_sparks.push_back(sp);
        }
    }

    if (m_effect == SeasonalEffect::Leaves || m_effect == SeasonalEffect::Petals) {
        for (RestingLeaf &leaf : m_cornerLeaves) {
            if (!leaf.scattered) {
                continue;
            }
            leaf.vx *= std::pow(0.28, dt);
            leaf.vy += 115.0 * dt;
            leaf.sx += leaf.vx * dt;
            leaf.sy += leaf.vy * dt;
            leaf.angle += leaf.spin * dt;
            if (leaf.sy > h - leaf.offsetY) {
                leaf.scattered = false;
                leaf.vx = 0.0;
                leaf.vy = 0.0;
            }
        }
    }

    for (auto it = m_sparks.begin(); it != m_sparks.end();) {
        it->life -= dt;
        if (it->life <= 0.0) {
            it = m_sparks.erase(it);
            continue;
        }
        if (m_effect == SeasonalEffect::Rain) {
            ++it;
            continue;
        }
        if (m_effect == SeasonalEffect::Confetti && it->variant != 99) {
            it->vx *= std::pow(0.35, dt);
            it->vy = it->vy * std::pow(0.35, dt) + 32.0 * dt;
        } else {
            it->x += std::sin(m_time * 2.1 + it->maxLife * 5.0) * 7.5 * dt;
        }
        it->x += it->vx * dt;
        it->y += it->vy * dt;
        ++it;
    }
}

void SeasonalOverlay::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_preview) {
        return;
    }
    syncToWindow();
    resetTransientMotion();
    syncTimerState();
}

void SeasonalOverlay::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    if (m_preview || !m_timer) {
        return;
    }
    resetTransientMotion();
    m_timer->stop();
}

void SeasonalOverlay::drawProgressBarDecor(QPainter &painter, bool dark)
{
    QRectF groove;
    QPointF handleCenter;
    if (m_preview) {
        if (!m_previewProgressGroove.isValid() || m_previewProgressGroove.isEmpty()) {
            return;
        }
        groove = m_previewProgressGroove;
        handleCenter = QPointF(groove.left() + groove.width() * m_previewProgressRatio,
                               groove.center().y());
    } else {
        QSlider *slider = m_progressSlider.data();
        QWidget *owner = parentWidget();
        if (!slider || !owner || !slider->isVisible()) {
            return;
        }
        QStyleOptionSlider opt;
        opt.initFrom(slider);
        opt.orientation = slider->orientation();
        opt.minimum = slider->minimum();
        opt.maximum = slider->maximum();
        opt.sliderPosition = slider->sliderPosition();
        opt.sliderValue = slider->value();
        opt.subControls = QStyle::SC_SliderGroove | QStyle::SC_SliderHandle;

        const QRect grooveLocal = slider->style()->subControlRect(
            QStyle::CC_Slider, &opt, QStyle::SC_SliderGroove, slider);
        const QRect handleLocal = slider->style()->subControlRect(
            QStyle::CC_Slider, &opt, QStyle::SC_SliderHandle, slider);
        const QPoint origin = slider->mapTo(owner, QPoint(0, 0));
        groove = QRectF(origin + grooveLocal.topLeft(), grooveLocal.size());
        handleCenter = origin + handleLocal.center();
    }
    const qreal playedW = std::max<qreal>(0.0, handleCenter.x() - groove.left());
    const QRectF played(groove.left(), groove.center().y() - 1.5, playedW, 3.0);

    // Subtle seasonal trail sheen over played segment + themed marker on handle.
    painter.save();
    painter.setPen(Qt::NoPen);

    QColor trailStart, trailEnd, glowColor;
    switch (m_effect) {
    case SeasonalEffect::Snow:
        trailStart = QColor(200, 232, 255, dark ? 120 : 140);
        trailEnd = QColor(255, 255, 255, dark ? 210 : 230);
        glowColor = QColor(220, 240, 255);
        break;
    case SeasonalEffect::Bats:
        trailStart = QColor(123, 44, 191, 100);
        trailEnd = QColor(255, 138, 40, 210);
        glowColor = QColor(255, 152, 56);
        break;
    case SeasonalEffect::Confetti:
        trailStart = QColor(184, 134, 18, 90);
        trailEnd = QColor(255, 224, 130, 220);
        glowColor = QColor(245, 208, 115);
        break;
    case SeasonalEffect::Hearts:
        trailStart = QColor(219, 39, 102, 85);
        trailEnd = QColor(251, 130, 172, 210);
        glowColor = QColor(244, 114, 152);
        break;
    case SeasonalEffect::Petals:
        trailStart = QColor(232, 108, 152, 80);
        trailEnd = QColor(252, 200, 220, 210);
        glowColor = QColor(250, 180, 208);
        break;
    case SeasonalEffect::Leaves:
        trailStart = QColor(180, 82, 22, 80);
        trailEnd = QColor(242, 172, 74, 210);
        glowColor = QColor(232, 148, 60);
        break;
    case SeasonalEffect::Lanterns:
        trailStart = QColor(180, 32, 24, 110);
        trailEnd = QColor(245, 197, 66, 220);
        glowColor = QColor(245, 185, 62);
        break;
    case SeasonalEffect::Rain:
        trailStart = QColor(59, 110, 140, 80);
        trailEnd = QColor(168, 216, 240, 200);
        glowColor = QColor(145, 204, 232);
        break;
    case SeasonalEffect::Fireflies:
        trailStart = QColor(46, 107, 78, 95);
        trailEnd = QColor(245, 218, 105, 220);
        glowColor = QColor(240, 212, 92);
        break;
    case SeasonalEffect::None:
        painter.restore();
        return;
    }

    if (playedW > 6.0) {
        QLinearGradient tg(played.topLeft(), played.topRight());
        tg.setColorAt(0.0, trailStart);
        tg.setColorAt(1.0, trailEnd);
        painter.setBrush(tg);
        painter.drawRoundedRect(played, 1.5, 1.5);
    }

    const qreal pulse = 0.65 + 0.35 * std::sin(m_time * 3.1);
    const int glowIdx = (m_effect == SeasonalEffect::Bats || m_effect == SeasonalEffect::Leaves)
                            ? kGlowAmber
                            : (m_effect == SeasonalEffect::Confetti ||
                                       m_effect == SeasonalEffect::Lanterns ||
                                       m_effect == SeasonalEffect::Fireflies
                                   ? kGlowGold
                                   : (m_effect == SeasonalEffect::Hearts ||
                                              m_effect == SeasonalEffect::Petals
                                          ? kGlowPink
                                          : kGlowWhite));
    drawGlow(painter, m_glowSprites[glowIdx], handleCenter, 13.5,
             (dark ? 0.44 : 0.28) * pulse);

    switch (m_effect) {
    case SeasonalEffect::Snow:
    case SeasonalEffect::Confetti:
        drawSparkle(painter, handleCenter + QPointF(0, -1.0), 4.2 + pulse * 1.4,
                    withAlpha(QColor(255, 255, 255), 0.72 * pulse));
        break;
    case SeasonalEffect::Hearts:
        painter.translate(handleCenter + QPointF(0, -1.0));
        drawHeart(painter, 7.5 + pulse * 1.0, withAlpha(QColor(255, 255, 255), 0.78));
        break;
    case SeasonalEffect::Petals:
        drawSakuraBlossom(painter, handleCenter, 4.8, m_time * 24.0,
                          dark ? QColor(255, 212, 228, 220) : QColor(255, 255, 255, 215),
                          QColor(255, 232, 196, 235));
        break;
    case SeasonalEffect::Leaves:
        painter.translate(handleCenter);
        painter.rotate(std::sin(m_time * 1.8) * 18.0);
        drawMapleLeaf(painter, 8.5, QColor(255, 238, 200, 205));
        break;
    case SeasonalEffect::Bats:
        drawSparkle(painter, handleCenter, 3.8 + pulse * 1.2,
                    withAlpha(QColor(255, 220, 140), 0.85 * pulse));
        break;
    case SeasonalEffect::Lanterns:
        painter.setBrush(withAlpha(QColor(255, 235, 165), 0.88 * pulse));
        painter.drawEllipse(handleCenter, 3.4, 3.4);
        break;
    case SeasonalEffect::Rain: {
        const qreal ringR = 7.0 + std::fmod(m_time * 9.0, 6.0);
        const qreal ringA = 1.0 - (ringR - 7.0) / 6.0;
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(withAlpha(glowColor, ringA * 0.55), 1.0));
        painter.drawEllipse(handleCenter, ringR, ringR);
        break;
    }
    case SeasonalEffect::Fireflies:
        painter.setBrush(withAlpha(QColor(255, 248, 196), 0.85 * pulse));
        painter.drawEllipse(handleCenter + QPointF(std::sin(m_time * 2.3) * 2.0,
                                                   std::cos(m_time * 1.9) * 2.0),
                            2.8, 2.8);
        break;
    case SeasonalEffect::None:
        break;
    }
    painter.restore();
}

void SeasonalOverlay::drawChristmasDecor(QPainter &painter, bool dark)
{
    ensureSnowSprites(dark);

    const qreal w = width();

    if (m_frostPulse > 0.02 || dark) {
        ensureVignetteCache(dark);
        const QPixmap &vignette = m_vignetteCache[dark ? 1 : 0];
        const qreal frostAlpha = (dark ? 0.08 : 0.04) + m_frostPulse * 0.16;
        if (!vignette.isNull()) {
            painter.save();
            painter.setOpacity(std::clamp<qreal>(frostAlpha, 0.0, 0.4));
            painter.drawPixmap(0, 0, vignette);
            painter.restore();
        }
    }

    for (int i = 0; i < 4; ++i) {
        const qreal sx = w * (0.18 + i * 0.21);
        const qreal sy = 14.0 + (i % 2) * 16.0;
        const qreal pulse = 0.35 + 0.65 * (0.5 + 0.5 * std::sin(m_time * 1.4 + i * 2.1));
        drawSparkle(painter, QPointF(sx, sy), 2.8 + (i % 2) * 1.0,
                    withAlpha(dark ? QColor(240, 248, 255) : QColor(125, 165, 205),
                              pulse * (dark ? 0.48 : 0.35)));
    }

    const QColor needle = dark ? QColor("#2f6f52") : QColor("#245940");
    const QColor tip = dark ? QColor("#4d9170") : QColor("#3a7a5c");
    const QColor berry = dark ? QColor("#c84b4b") : QColor("#b33939");
    drawPineSprig(painter, QPointF(w + 2.0, 14.0), 156.0 + m_sway * 0.45, 58.0, needle, tip, berry);
    drawPineSprig(painter, QPointF(w + 2.0, 4.0), 170.0 + m_sway * 0.3, 46.0, needle, tip, berry);

    const Surface *footerSurface = nullptr;
    for (const auto &[key, s] : m_surfaces) {
        (void)key;
        if (!s.isFloor && !s.isButton && m_footerTop >= 0.0 &&
            std::abs(s.edge.top() - m_footerTop) < 3.0) {
            footerSurface = &s;
        }
        qreal maxD = 0.0;
        for (qreal d : s.depth) {
            maxD = std::max(maxD, d);
        }
        if (maxD < 0.65) {
            continue;
        }
        const qreal left = s.edge.left() + s.cornerInset;
        const qreal right = s.edge.right() - s.cornerInset;
        const qreal span = right - left;
        if (span <= 12.0) {
            continue;
        }
        const qreal baseY = s.edge.top() + 0.5;
        const qreal stepX = span / (kPileBins - 1);

        std::array<QPointF, kPileBins> topPts;
        std::array<QPointF, kPileBins> botPts;
        qreal highestY = baseY;
        qreal lowestY = baseY;
        for (int b = 0; b < kPileBins; ++b) {
            const qreal x = left + b * stepX;
            const qreal edgeDist = std::min(b, kPileBins - 1 - b);
            const qreal endTaper = s.isFloor ? 1.0 : smoothStep(edgeDist / 2.2);
            const qreal puff = s.depth[b] * endTaper;
            const qreal yTop = baseY - puff;
            qreal yBot = baseY;
            if (!s.isFloor && puff > 0.25) {
                const qreal thicknessFrac = std::clamp<qreal>(puff / 4.5, 0.0, 1.0);
                const qreal wave = 0.68 + 0.32 * std::sin(b * 1.15 + s.seedPhase);
                yBot = baseY + s.drape * thicknessFrac * wave * endTaper;
            }
            topPts[b] = QPointF(x, yTop);
            botPts[b] = QPointF(x, yBot);
            highestY = std::min(highestY, yTop);
            lowestY = std::max(lowestY, yBot);
        }

        painter.save();
        painter.setClipRect(s.clipRect, Qt::IntersectClip);

        if (!s.isFloor && !s.isButton && maxD >= 4.2) {
            const QColor iceFill = dark ? QColor(200, 228, 250, 128) : QColor(145, 186, 222, 130);
            const QColor iceRim = dark ? QColor(255, 255, 255, 150) : QColor(255, 255, 255, 185);
            for (int b = 3; b < kPileBins - 3; b += 4) {
                if (s.depth[b] < 4.5) {
                    continue;
                }
                const qreal ix = topPts[b].x();
                const qreal iy = botPts[b].y() - 0.5;
                const qreal len = std::min<qreal>(9.5, (s.depth[b] - 2.0) * 1.35) *
                                  (0.7 + 0.3 * std::sin(b * 2.1 + s.seedPhase));
                QPainterPath icicle;
                icicle.moveTo(ix - 2.1, iy);
                icicle.lineTo(ix + 2.1, iy);
                icicle.lineTo(ix, iy + len);
                icicle.closeSubpath();
                painter.fillPath(icicle, iceFill);
                painter.setPen(QPen(iceRim, 0.7));
                painter.drawLine(QPointF(ix - 0.6, iy + 0.5), QPointF(ix, iy + len * 0.85));
                painter.setPen(Qt::NoPen);
            }
        }

        QPainterPath drift;
        drift.moveTo(topPts[0].x(), baseY);
        for (int b = 1; b < kPileBins; ++b) {
            const QPointF &prev = topPts[b - 1];
            const QPointF &curr = topPts[b];
            drift.quadTo(prev, (prev + curr) * 0.5);
        }
        drift.lineTo(topPts.back());

        if (s.isFloor) {
            drift.lineTo(right, baseY + 1.0);
            drift.lineTo(left, baseY + 1.0);
        } else {
            drift.lineTo(botPts.back());
            for (int b = kPileBins - 2; b >= 0; --b) {
                const QPointF &prev = botPts[b + 1];
                const QPointF &curr = botPts[b];
                drift.quadTo(prev, (prev + curr) * 0.5);
            }
        }
        drift.closeSubpath();

        const QColor shadowColor = dark ? QColor(6, 16, 26, 95) : QColor(110, 145, 182, 85);
        painter.fillPath(drift.translated(0.0, 1.4), shadowColor);

        QLinearGradient grad(QPointF(0, highestY), QPointF(0, lowestY));
        if (dark) {
            grad.setColorAt(0.0, QColor(255, 255, 255, 248));
            grad.setColorAt(0.55, QColor(232, 242, 252, 240));
            grad.setColorAt(1.0, QColor(186, 210, 234, 224));
        } else {
            grad.setColorAt(0.0, QColor(252, 254, 255, 250));
            grad.setColorAt(0.52, QColor(220, 234, 248, 242));
            grad.setColorAt(1.0, QColor(174, 200, 226, 226));
        }
        painter.fillPath(drift, grad);

        // Only highlight crests where actual snow has accumulated (no thin line over bare gaps).
        painter.setBrush(Qt::NoBrush);
        painter.setPen(
            QPen(QColor(255, 255, 255, dark ? 225 : 250), 1.3, Qt::SolidLine, Qt::RoundCap));
        bool inCrest = false;
        QPainterPath crest;
        for (int b = 0; b < kPileBins; ++b) {
            const qreal edgeDist = std::min(b, kPileBins - 1 - b);
            const qreal endTaper = s.isFloor ? 1.0 : smoothStep(edgeDist / 2.2);
            const qreal puff = s.depth[b] * endTaper;
            if (puff >= 0.85) {
                const QPointF pt = topPts[b] + QPointF(0.0, 0.7);
                if (!inCrest) {
                    crest.moveTo(pt);
                    inCrest = true;
                } else {
                    const QPointF prev = topPts[b - 1] + QPointF(0.0, 0.7);
                    crest.quadTo(prev, (prev + pt) * 0.5);
                }
            } else if (inCrest) {
                painter.drawPath(crest);
                crest = QPainterPath();
                inCrest = false;
            }
        }
        if (inCrest) {
            painter.drawPath(crest);
        }
        painter.setPen(Qt::NoPen);

        if (maxD >= 3.2) {
            int peakBin = 3;
            for (int b = 3; b < kPileBins - 3; ++b) {
                if (s.depth[b] > s.depth[peakBin]) {
                    peakBin = b;
                }
            }
            const qreal twinkle = 0.5 + 0.5 * std::sin(m_time * 2.1 + s.seedPhase);
            if (twinkle > 0.35 && s.depth[peakBin] >= 2.8) {
                const qreal a = (twinkle - 0.35) / 0.65 * (dark ? 0.72 : 0.88);
                drawSparkle(painter, topPts[peakBin] + QPointF(0.0, 1.0), 3.4,
                            withAlpha(QColor(255, 255, 255), a));
            }
        }
        painter.restore();
    }

    if (footerSurface != nullptr && w > 220) {
        const qreal y0 = m_footerTop + 0.5;
        const qreal span = w - 96.0;
        const qreal startX = 48.0;
        const int swags = std::clamp(static_cast<int>(span / 160.0), 3, 6);
        const qreal swagW = span / swags;
        const qreal sagCtrl = 13.0 + std::sin(m_time * 0.8) * 0.6;
        const QColor wireColor = dark ? QColor(32, 46, 38, 175) : QColor(88, 102, 92, 165);
        static const QColor kBulbDark[] = {QColor("#f6c96e"), QColor("#c84b4b"), QColor("#65a37e")};
        static const QColor kBulbLight[] = {QColor("#d99a1e"), QColor("#b83a3a"),
                                            QColor("#2f7a53")};
        const QColor *bulbs = dark ? kBulbDark : kBulbLight;

        QPainterPath wire;
        wire.moveTo(startX, y0);
        for (int s = 0; s < swags; ++s) {
            const qreal x0 = startX + s * swagW;
            const qreal xm = x0 + swagW * 0.5 + m_sway * 1.4;
            const qreal x1 = x0 + swagW;
            wire.quadTo(xm, y0 + sagCtrl, x1, y0);
        }
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(wireColor, 1.15));
        painter.drawPath(wire);
        painter.setPen(Qt::NoPen);

        int idx = 0;
        for (int s = 0; s < swags; ++s) {
            const qreal x0 = startX + s * swagW;
            for (int k = 1; k <= 3; ++k) {
                const qreal t = k * 0.25;
                const qreal swayShift = 2.0 * t * (1.0 - t) * m_sway * 1.4;
                const qreal bx = x0 + swagW * t + swayShift;
                const qreal sag = 2.0 * t * (1.0 - t) * sagCtrl;
                const qreal by = y0 + sag + 2.0;
                const qreal pulse = 0.62 + 0.38 * std::sin(m_time * 1.9 + idx * 1.35);
                const QColor c = bulbs[idx % 3];
                if (dark) {
                    const int g = (idx % 3 == 0) ? kGlowGold
                                                 : (idx % 3 == 1 ? kGlowRed : kGlowTeal);
                    drawGlow(painter, m_glowSprites[g], QPointF(bx, by), 7.5, 0.34 * pulse);
                }
                painter.setBrush(withAlpha(c, 0.65 + 0.30 * pulse));
                painter.drawEllipse(QPointF(bx, by), 2.1, 2.7);
                painter.setBrush(withAlpha(QColor(255, 255, 255), 0.55 * pulse));
                painter.drawEllipse(QPointF(bx - 0.5, by - 0.7), 0.75, 0.75);
                ++idx;
            }
            // Small glass bauble ornament hanging at each wire peak between swags.
            if (s > 0) {
                const qreal ox = x0 + m_sway * 0.45;
                const QColor ob = bulbs[s % 3];
                painter.setPen(QPen(dark ? QColor("#d4af37") : QColor("#a17a18"), 0.9));
                painter.drawLine(QPointF(x0, y0), QPointF(ox, y0 + 8.0));
                painter.setPen(Qt::NoPen);
                painter.setBrush(withAlpha(ob, dark ? 0.94 : 0.90));
                painter.drawEllipse(QPointF(ox, y0 + 12.0), 5.2, 5.2);
                painter.setBrush(withAlpha(QColor(255, 255, 255), 0.65));
                painter.drawEllipse(QPointF(ox - 1.6, y0 + 10.4), 1.5, 1.5);
            }
        }
    }

    // Grounded snow-dusted pine tree & gift box (left) + mini snowman (right).
    if (m_footerTop >= 0.0 || height() > 120) {
        const qreal sy = (m_footerTop >= 0.0) ? m_footerTop : height();
        drawShelfShadow(painter, 34.0, sy, 15.0, 2.8, dark);
        drawShelfShadow(painter, 60.0, sy, 12.0, 2.4, dark);
        painter.save();
        drawPropBounceTransform(painter, 46.0, sy, m_leftBounce, m_sway);
        drawMiniPineTree(painter, 34.0, sy, 34.0, m_time, dark);
        drawGiftBox(painter, 60.0, sy, 19.0, 15.0, dark ? QColor("#c62828") : QColor("#b71c1c"),
                    dark ? QColor("#f5c542") : QColor("#e6b022"), dark);
        painter.restore();

        const qreal rx = width() - 44.0;
        drawShelfShadow(painter, rx, sy, 13.0, 2.6, dark);
        painter.save();
        drawPropBounceTransform(painter, rx, sy, m_rightBounce, m_sway);
        drawMiniSnowman(painter, rx, sy, m_sway, dark);
        painter.restore();
    }
}

void SeasonalOverlay::drawHalloweenDecor(QPainter &painter, bool dark)
{
    const qreal w = width();
    const qreal h = height();

    painter.save();
    const qreal mistH = 34.0;
    QLinearGradient mist(QPointF(0, h - mistH), QPointF(0, h));
    const QColor mistCol = dark ? QColor(126, 102, 160) : QColor(88, 66, 112);
    mist.setColorAt(0.0, withAlpha(mistCol, 0.0));
    mist.setColorAt(1.0, withAlpha(mistCol, dark ? 0.16 : 0.08));
    QPainterPath fog;
    fog.moveTo(0, h);
    const int segs = 10;
    for (int i = 0; i <= segs; ++i) {
        const qreal x = (w * i) / segs;
        const qreal y = h - 18.0 - std::sin(m_time * 0.65 + i * 1.15) * 9.0;
        fog.lineTo(x, y);
    }
    fog.lineTo(w, h);
    fog.closeSubpath();
    painter.fillPath(fog, mist);

    ensureVignetteCache(dark);
    if (!m_vignetteCache[dark ? 1 : 0].isNull()) {
        painter.drawPixmap(0, 0, m_vignetteCache[dark ? 1 : 0]);
    }
    painter.restore();

    const QColor webColor = dark ? QColor(224, 218, 236, 76) : QColor(68, 52, 82, 74);
    drawWebCorner(painter, QPointF(w, 0.0), 92.0, 178.0, std::min<qreal>(146.0, w * 0.18), 6,
                  webColor);
    drawWebCorner(painter, QPointF(0.0, h), 272.0, 358.0, std::min<qreal>(88.0, w * 0.12), 5,
                  withAlpha(webColor, webColor.alphaF() * 0.82));

    // Two glowing jack-o'-lanterns (left) + dripping wax candle trio (right).
    const qreal shelfY = (m_footerTop >= 0.0) ? m_footerTop : h;
    const qreal flickerA = std::clamp<qreal>(
        0.70 + 0.30 * std::sin(m_time * 6.8) * std::cos(m_time * 2.9), 0.35, 1.0);
    const qreal flickerB = std::clamp<qreal>(
        0.72 + 0.28 * std::sin(m_time * 5.4 + 1.7) * std::cos(m_time * 3.3), 0.35, 1.0);
    drawShelfShadow(painter, 34.0, shelfY, 18.0, 3.0, dark);
    drawShelfShadow(painter, 60.0, shelfY, 13.5, 2.5, dark);
    painter.save();
    drawPropBounceTransform(painter, 46.0, shelfY, m_leftBounce, m_sway);
    drawJackOLantern(painter, QPointF(34.0, shelfY - 12.5), 16.5, flickerA, dark);
    drawJackOLantern(painter, QPointF(60.0, shelfY - 9.0), 12.0, flickerB, dark);
    painter.restore();

    const qreal rx = w - 48.0;
    drawShelfShadow(painter, rx, shelfY, 18.0, 2.8, dark);
    painter.save();
    drawPropBounceTransform(painter, rx, shelfY, m_rightBounce, m_sway);
    drawCandleTrio(painter, rx, shelfY, m_time, m_glowSprites[kGlowAmber], dark);
    painter.restore();

    painter.save();
    const qreal threadX = w - 42.0;
    const qreal spiderX = threadX + m_sway * 1.8;
    const qreal restY = 44.0 + std::sin(m_time * 1.4) * 2.5;
    const qreal spiderY = restY + m_spiderDrop;
    painter.setPen(QPen(webColor, 1.1));
    painter.drawLine(QPointF(threadX, 0.0), QPointF(spiderX, spiderY));
    drawTinySpider(painter, QPointF(spiderX, spiderY), 6.2,
                   dark ? QColor(220, 206, 240, 205) : QColor(42, 26, 56, 210));
    painter.restore();

    painter.setPen(Qt::NoPen);
    for (const Spark &sp : m_sparks) {
        const qreal t = std::clamp<qreal>(sp.life / sp.maxLife, 0.0, 1.0);
        const qreal a = std::sin(t * 3.14159265) * (dark ? 0.55 : 0.42);
        drawGlow(painter, m_glowSprites[kGlowAmber], QPointF(sp.x, sp.y), sp.size * 2.6, a);
    }
}

void SeasonalOverlay::drawNewYearDecor(QPainter &painter, bool dark)
{
    const qreal w = width();
    static const QColor kSparkDark[] = {QColor("#f5d073"), QColor("#fff3c4"), QColor("#93c5fd")};
    static const QColor kSparkLight[] = {QColor("#c78f14"), QColor("#8f6a11"), QColor("#2563eb")};
    const QColor *palette = dark ? kSparkDark : kSparkLight;

    painter.save();
    const qreal bx0 = w - 154.0;
    const qreal by0 = 0.0;
    const qreal bx1 = w;
    const qreal by1 = 88.0;
    QPainterPath cord;
    cord.moveTo(bx0, by0);
    cord.quadTo((bx0 + bx1) * 0.5 - 12.0 + m_sway * 1.2, (by0 + by1) * 0.5 + 18.0, bx1, by1);
    painter.setPen(QPen(dark ? QColor(245, 208, 115, 190) : QColor(154, 114, 24, 175), 1.4));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(cord);
    static const QColor kFlagDark[] = {QColor("#f2c14e"), QColor("#475569"), QColor("#ffe082")};
    static const QColor kFlagLight[] = {QColor("#d49a16"), QColor("#475569"), QColor("#b37f10")};
    const QColor *flags = dark ? kFlagDark : kFlagLight;
    painter.setPen(Qt::NoPen);
    for (int i = 0; i < 4; ++i) {
        const qreal t0 = 0.12 + i * 0.20;
        const qreal t1 = t0 + 0.15;
        const QPointF p0 = cord.pointAtPercent(t0);
        const QPointF p1 = cord.pointAtPercent(t1);
        const QPointF mid = (p0 + p1) * 0.5;
        const QPointF tip = mid + QPointF(-5.5 + m_sway * 0.5, 18.0);
        QPainterPath flag;
        flag.moveTo(p0);
        flag.lineTo(p1);
        flag.lineTo(tip);
        flag.closeSubpath();
        painter.fillPath(flag, withAlpha(flags[i % 3], dark ? 0.85 : 0.72));
    }
    // Crisp curling gold ribbon streamers on the top-left corner.
    QPainterPath streamer;
    streamer.moveTo(14.0, 0.0);
    streamer.cubicTo(28.0 + m_sway, 18.0, 2.0 + m_sway * 1.4, 34.0, 20.0 + m_sway * 1.8, 56.0);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(withAlpha(palette[0], dark ? 0.82 : 0.72), 2.6, Qt::SolidLine, Qt::RoundCap));
    painter.drawPath(streamer);
    QPainterPath streamer2;
    streamer2.moveTo(32.0, 0.0);
    streamer2.cubicTo(42.0 + m_sway * 0.8, 12.0, 22.0 + m_sway * 1.1, 24.0, 34.0 + m_sway * 1.4, 38.0);
    painter.setPen(QPen(withAlpha(palette[1], dark ? 0.65 : 0.55), 1.8, Qt::SolidLine, Qt::RoundCap));
    painter.drawPath(streamer2);
    painter.restore();

    drawDividerGlint(painter, m_footerTop, w, m_time,
                     dark ? QColor(245, 212, 120, 145) : QColor(199, 143, 20, 120));

    // Clinking champagne flutes (left) + midnight clock (right).
    const qreal sy = (m_footerTop >= 0.0) ? m_footerTop : height();
    drawShelfShadow(painter, 46.0, sy, 20.0, 2.8, dark);
    painter.save();
    drawPropBounceTransform(painter, 46.0, sy, m_leftBounce, m_sway);
    drawChampagneFlutes(painter, 46.0, sy, m_time, dark);
    painter.restore();

    const qreal rx = w - 46.0;
    drawShelfShadow(painter, rx, sy, 14.0, 2.5, dark);
    painter.save();
    drawPropBounceTransform(painter, rx, sy, m_rightBounce, m_sway);
    drawMidnightClock(painter, rx, sy, m_time, dark);
    painter.restore();

    painter.save();
    for (const Spark &sp : m_sparks) {
        const qreal t = std::clamp<qreal>(sp.life / sp.maxLife, 0.0, 1.0);
        if (sp.variant == 99) {
            const qreal a = std::sin(t * 3.14159265) * (dark ? 0.34 : 0.25);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(withAlpha(palette[0], a), 0.9));
            painter.drawEllipse(QPointF(sp.x, sp.y), sp.size, sp.size);
            continue;
        }
        const QColor c = palette[sp.variant % 3];
        const qreal tailScale = 0.09;
        painter.setPen(QPen(withAlpha(c, t * (dark ? 0.78 : 0.65)), sp.size * 0.7, Qt::SolidLine,
                            Qt::RoundCap));
        painter.drawLine(QPointF(sp.x, sp.y),
                         QPointF(sp.x - sp.vx * tailScale, sp.y - sp.vy * tailScale));
        painter.setPen(Qt::NoPen);
        painter.setBrush(withAlpha(QColor(255, 252, 235), t * 0.85));
        painter.drawEllipse(QPointF(sp.x, sp.y), sp.size * 0.55, sp.size * 0.55);
    }
    painter.restore();
}

void SeasonalOverlay::drawSpringDecor(QPainter &painter, bool dark)
{
    const qreal w = width();
    const qreal h = height();
    const QColor bark = dark ? QColor(92, 66, 74, 155) : QColor(82, 58, 62, 165);
    const QColor petal = dark ? QColor(248, 188, 212, 195) : QColor(238, 128, 168, 200);
    const QColor core = dark ? QColor(255, 230, 196, 215) : QColor(196, 72, 118, 210);

    painter.save();
    painter.translate(w + 4.0, 18.0);
    painter.rotate(m_sway * 0.35);
    QPainterPath mainTwig;
    mainTwig.moveTo(0.0, 0.0);
    mainTwig.cubicTo(-46.0, 8.0, -80.0, 30.0, -126.0, 38.0);
    QPainterPath subTwig;
    subTwig.moveTo(-62.0, 18.0);
    subTwig.quadTo(-82.0, 0.0, -106.0, -4.0);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(bark, 2.4, Qt::SolidLine, Qt::RoundCap));
    painter.drawPath(mainTwig);
    painter.setPen(QPen(bark, 1.4, Qt::SolidLine, Qt::RoundCap));
    painter.drawPath(subTwig);
    // Hanging petal charm swinging beneath the branch.
    painter.setPen(QPen(withAlpha(petal, 0.78), 1.1));
    painter.drawLine(QPointF(-84.0, 29.0), QPointF(-84.0 + m_sway * 1.4, 53.0));
    painter.save();
    painter.translate(-84.0 + m_sway * 1.4, 57.0);
    painter.rotate(m_sway * 3.0);
    drawSakuraPetal(painter, 10.0, withAlpha(petal, 0.94));
    painter.restore();

    drawSakuraBlossom(painter, QPointF(-34.0, 8.0), 10.0, 14.0, petal, core);
    drawSakuraBlossom(painter, QPointF(-68.0, 24.0), 11.4, -18.0, petal, core);
    drawSakuraBlossom(painter, QPointF(-98.0, -2.0), 8.2, 28.0, petal, core);
    drawSakuraBlossom(painter, QPointF(-118.0, 36.0), 9.4, 8.0, petal, core);
    painter.restore();

    painter.save();
    painter.translate(-4.0, h - 18.0);
    painter.rotate(m_sway * 0.25);
    QPainterPath lowTwig;
    lowTwig.moveTo(0.0, 0.0);
    lowTwig.quadTo(32.0, -16.0, 62.0, -12.0);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(withAlpha(bark, bark.alphaF() * 0.8), 1.7, Qt::SolidLine, Qt::RoundCap));
    painter.drawPath(lowTwig);
    drawSakuraBlossom(painter, QPointF(26.0, -12.0), 6.6, 22.0, petal, core);
    drawSakuraBlossom(painter, QPointF(54.0, -12.0), 5.6, -15.0, petal, core);
    painter.restore();

    const qreal band = std::min<qreal>(140.0, w * 0.22);
    painter.setPen(Qt::NoPen);
    for (const RestingLeaf &p : m_cornerLeaves) {
        const qreal x = p.scattered
                            ? p.sx
                            : (p.rightSide ? (w - p.relX * band - 10.0) : (p.relX * band + 10.0));
        const qreal y = p.scattered ? p.sy : (h - p.offsetY);
        painter.save();
        painter.translate(x, y);
        painter.rotate(p.angle * 57.2958);
        drawSakuraPetal(painter, p.size, withAlpha(petal, p.alpha));
        painter.restore();
    }

    for (const Spark &sp : m_sparks) {
        const qreal t = std::clamp<qreal>(sp.life / sp.maxLife, 0.0, 1.0);
        const qreal a = std::sin(t * 3.14159265) * (dark ? 0.36 : 0.24);
        painter.setBrush(withAlpha(dark ? QColor(255, 240, 225) : QColor(235, 165, 185), a));
        painter.drawEllipse(QPointF(sp.x, sp.y), sp.size, sp.size);
    }

    // Blooming sakura planter pot (left) + hanami dango dish (right).
    const qreal sy = (m_footerTop >= 0.0) ? m_footerTop : h;
    drawShelfShadow(painter, 46.0, sy, 14.0, 2.6, dark);
    painter.save();
    drawPropBounceTransform(painter, 46.0, sy, m_leftBounce, m_sway);
    drawSpringPlanter(painter, 46.0, sy, m_sway, dark);
    painter.restore();

    const qreal rx = w - 48.0;
    drawShelfShadow(painter, rx, sy, 17.5, 2.6, dark);
    painter.save();
    drawPropBounceTransform(painter, rx, sy, m_rightBounce, m_sway);
    drawDangoDish(painter, rx, sy, dark);
    painter.restore();
}

void SeasonalOverlay::drawAutumnDecor(QPainter &painter, bool dark)
{
    static const QColor kLeafDark[] = {QColor("#d97b3a"), QColor("#c44d44"), QColor("#e2a648"),
                                       QColor("#a85828")};
    static const QColor kLeafLight[] = {QColor("#bf5e20"), QColor("#9e342c"), QColor("#c7851c"),
                                        QColor("#803f14")};
    const QColor *palette = dark ? kLeafDark : kLeafLight;
    const qreal w = width();
    const qreal h = height();

    painter.save();
    QLinearGradient dusk(QPointF(0, h - 36.0), QPointF(0, h));
    dusk.setColorAt(0.0, QColor(0, 0, 0, 0));
    dusk.setColorAt(1.0, dark ? QColor(186, 108, 42, 34) : QColor(184, 114, 48, 22));
    painter.fillRect(QRectF(0, h - 36.0, w, 36.0), dusk);

    const QColor twigCol = dark ? QColor(112, 74, 52, 165) : QColor(88, 56, 38, 175);
    painter.translate(w + 2.0, 20.0);
    painter.rotate(m_sway * 0.40);
    QPainterPath twig;
    twig.moveTo(0.0, 0.0);
    twig.quadTo(-44.0, 14.0, -88.0, 8.0);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(twigCol, 1.9, Qt::SolidLine, Qt::RoundCap));
    painter.drawPath(twig);
    painter.setPen(Qt::NoPen);
    painter.save();
    painter.translate(-28.0, 10.0);
    painter.rotate(140.0);
    drawMapleLeaf(painter, 17.0, withAlpha(palette[0], 0.94));
    painter.restore();
    painter.save();
    painter.translate(-56.0, 14.0);
    painter.rotate(-135.0);
    drawGinkgoLeaf(painter, 15.5, withAlpha(palette[2], 0.94));
    painter.restore();
    painter.save();
    painter.translate(-82.0, 8.0);
    painter.rotate(165.0);
    drawMapleLeaf(painter, 15.0, withAlpha(palette[1], 0.92));
    painter.restore();
    drawAcorn(painter, QPointF(-42.0, 22.0), 9.6, palette[3], twigCol);
    painter.restore();

    const qreal band = std::min<qreal>(140.0, w * 0.22);
    painter.setPen(Qt::NoPen);
    for (const RestingLeaf &leaf : m_cornerLeaves) {
        const qreal x = leaf.scattered
                            ? leaf.sx
                            : (leaf.rightSide ? (w - leaf.relX * band - 10.0)
                                              : (leaf.relX * band + 10.0));
        const qreal y = leaf.scattered ? leaf.sy : (h - leaf.offsetY);
        painter.save();
        painter.translate(x, y);
        painter.rotate(leaf.angle * 57.2958);
        const QColor c = withAlpha(palette[leaf.variant % 4], leaf.alpha);
        if (leaf.variant % 3 == 0) {
            drawGinkgoLeaf(painter, leaf.size, c);
        } else {
            drawMapleLeaf(painter, leaf.size, c);
        }
        painter.restore();
    }

    for (const Spark &sp : m_sparks) {
        const qreal t = std::clamp<qreal>(sp.life / sp.maxLife, 0.0, 1.0);
        const qreal a = std::sin(t * 3.14159265) * (dark ? 0.34 : 0.24);
        painter.setBrush(withAlpha(QColor(238, 186, 108), a));
        painter.drawEllipse(QPointF(sp.x, sp.y), sp.size, sp.size);
    }

    // Steaming mug & harvest pumpkin (left) + stacked books & acorn (right).
    const qreal sy = (m_footerTop >= 0.0) ? m_footerTop : h;
    drawShelfShadow(painter, 40.0, sy, 14.0, 2.6, dark);
    drawShelfShadow(painter, 67.0, sy, 11.0, 2.4, dark);
    painter.save();
    drawPropBounceTransform(painter, 48.0, sy, m_leftBounce, m_sway);
    drawAutumnMugAndPumpkin(painter, 48.0, sy, m_time, dark);
    painter.restore();

    const qreal rx = w - 48.0;
    drawShelfShadow(painter, rx, sy, 17.0, 2.6, dark);
    painter.save();
    drawPropBounceTransform(painter, rx, sy, m_rightBounce, m_sway);
    drawBookStack(painter, rx, sy, dark);
    painter.restore();
}

void SeasonalOverlay::drawValentineDecor(QPainter &painter, bool dark)
{
    const qreal w = width();
    ensureVignetteCache(dark);
    if (!m_vignetteCache[dark ? 1 : 0].isNull()) {
        painter.drawPixmap(0, 0, m_vignetteCache[dark ? 1 : 0]);
    }

    painter.save();
    painter.translate(w + 2.0, 16.0);
    painter.rotate(m_sway * 0.28);
    const QColor stem = dark ? QColor(126, 86, 98, 150) : QColor(112, 68, 82, 155);
    const QColor rose = dark ? QColor(244, 118, 156, 185) : QColor(214, 48, 102, 185);
    QPainterPath stalk;
    stalk.moveTo(0.0, 0.0);
    stalk.quadTo(-32.0, 12.0, -58.0, 26.0);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(stem, 1.5, Qt::SolidLine, Qt::RoundCap));
    painter.drawPath(stalk);
    painter.setPen(Qt::NoPen);
    painter.save();
    painter.translate(-60.0, 27.0);
    painter.rotate(-125.0);
    drawHeart(painter, 10.5, rose);
    painter.restore();
    painter.save();
    painter.translate(-32.0, 12.0);
    painter.rotate(140.0);
    drawSakuraPetal(painter, 8.0, withAlpha(stem, 0.72));
    painter.restore();
    // Hanging twin-heart charm swinging gently from top-right.
    painter.setPen(QPen(withAlpha(rose, 0.72), 1.1));
    painter.drawLine(QPointF(-36.0, 14.0), QPointF(-36.0 + m_sway * 1.4, 42.0));
    painter.translate(-36.0 + m_sway * 1.4, 45.0);
    painter.setPen(Qt::NoPen);
    drawHeart(painter, 10.5, withAlpha(rose, 0.92));
    painter.translate(7.0, 5.0);
    drawHeart(painter, 7.2, withAlpha(rose, 0.78));
    painter.restore();

    drawDividerGlint(painter, m_footerTop, w, m_time,
                     dark ? QColor(248, 148, 180, 110) : QColor(219, 39, 102, 85));

    // Sealed love letter (left) + floating heart balloons (right).
    const qreal sy = (m_footerTop >= 0.0) ? m_footerTop : height();
    drawShelfShadow(painter, 46.0, sy, 18.0, 2.8, dark);
    painter.save();
    drawPropBounceTransform(painter, 46.0, sy, m_leftBounce, m_sway);
    drawLoveLetter(painter, 46.0, sy, m_sway, dark);
    painter.restore();

    const qreal rx = w - 48.0;
    drawShelfShadow(painter, rx, sy, 12.0, 2.2, dark);
    painter.save();
    drawPropBounceTransform(painter, rx, sy, m_rightBounce, m_sway);
    drawHeartBalloons(painter, rx, sy, m_time, m_sway, dark);
    painter.restore();
}

void SeasonalOverlay::drawLunarDecor(QPainter &painter, bool dark)
{
    const qreal w = width();
    const qreal h = height();
    const qreal pulse = 0.72 + 0.28 * std::sin(m_time * 1.6);

    // Subtle warm crimson bottom glow.
    QLinearGradient floor(QPointF(0, h - 38.0), QPointF(0, h));
    floor.setColorAt(0.0, QColor(0, 0, 0, 0));
    floor.setColorAt(1.0, dark ? QColor(200, 46, 36, 34) : QColor(200, 46, 36, 16));
    painter.fillRect(QRectF(0, h - 38.0, w, 38.0), floor);

    // Paired swaying red paper lanterns hanging near the upper corners (clearing header icons).
    drawPaperLantern(painter, QPointF(w - 118.0, 0.0), 18.0,
                     std::sin(m_time * 1.1) * 3.0 + m_sway * 1.4, 15.0, pulse, dark);
    drawPaperLantern(painter, QPointF(w - 160.0, 0.0), 32.0,
                     std::sin(m_time * 0.95 + 1.1) * 2.5 + m_sway * 1.1, 12.0, pulse, dark);

    drawDividerGlint(painter, m_footerTop, w, m_time,
                     dark ? QColor(245, 197, 66, 150) : QColor(201, 150, 24, 115));

    // Red lucky envelope & mandarins (left) + golden ingot & coins (right).
    const qreal sy = (m_footerTop >= 0.0) ? m_footerTop : h;
    drawShelfShadow(painter, 36.0, sy, 13.0, 2.5, dark);
    drawShelfShadow(painter, 62.0, sy, 14.0, 2.6, dark);
    painter.save();
    drawPropBounceTransform(painter, 44.0, sy, m_leftBounce, m_sway);
    drawLuckyEnvelopeAndMandarins(painter, 44.0, sy, m_sway, dark);
    painter.restore();

    const qreal rx = w - 50.0;
    drawShelfShadow(painter, rx, sy, 18.0, 2.6, dark);
    painter.save();
    drawPropBounceTransform(painter, rx, sy, m_rightBounce, m_sway);
    drawGoldIngot(painter, rx, sy, m_time, dark);
    painter.restore();

    // Warm rising lantern sparks.
    painter.setPen(Qt::NoPen);
    for (const Spark &sp : m_sparks) {
        const qreal t = std::clamp<qreal>(sp.life / sp.maxLife, 0.0, 1.0);
        const qreal a = std::sin(t * 3.14159265) * (dark ? 0.62 : 0.45);
        drawGlow(painter, m_glowSprites[kGlowGold], QPointF(sp.x, sp.y), sp.size * 2.4, a);
    }
}

void SeasonalOverlay::drawRainDecor(QPainter &painter, bool dark)
{
    const qreal w = width();
    // Subtle soft storm-cloud mist at the top edge.
    QLinearGradient mist(QPointF(0, 0), QPointF(0, 48.0));
    const QColor cloud = dark ? QColor(72, 108, 138) : QColor(92, 128, 158);
    mist.setColorAt(0.0, withAlpha(cloud, dark ? 0.16 : 0.10));
    mist.setColorAt(1.0, withAlpha(cloud, 0.0));
    painter.fillRect(QRectF(0, 0, w, 48.0), mist);

    // Expanding puddle ripples along the PlayerFooter divider and window bottom.
    const QColor rippleCol = dark ? QColor(175, 218, 242) : QColor(68, 120, 154);
    painter.setBrush(Qt::NoBrush);
    for (const Spark &sp : m_sparks) {
        const qreal progress = 1.0 - std::clamp<qreal>(sp.life / sp.maxLife, 0.0, 1.0);
        const qreal rx = 2.0 + progress * sp.size;
        const qreal ry = 0.8 + progress * sp.size * 0.25;
        const qreal a = (1.0 - progress) * (dark ? 0.48 : 0.36);
        painter.setPen(QPen(withAlpha(rippleCol, a), 1.3));
        painter.drawEllipse(QPointF(sp.x, sp.y), rx, ry);
    }

    // Tilted umbrella (left) + yellow rain boots (right).
    const qreal sy = (m_footerTop >= 0.0) ? m_footerTop : height();
    drawShelfShadow(painter, 46.0, sy, 18.0, 2.6, dark);
    painter.save();
    drawPropBounceTransform(painter, 46.0, sy, m_leftBounce, m_sway);
    drawTiltedUmbrella(painter, 46.0, sy, m_time, dark);
    painter.restore();

    const qreal rx = w - 48.0;
    drawShelfShadow(painter, rx, sy, 15.0, 2.5, dark);
    painter.save();
    drawPropBounceTransform(painter, rx, sy, m_rightBounce, m_sway);
    drawRainBoots(painter, rx, sy, dark);
    painter.restore();
}

void SeasonalOverlay::drawFirefliesDecor(QPainter &painter, bool dark)
{
    const qreal w = width();
    const qreal h = height();
    const QColor grassCol = dark ? QColor(42, 92, 70, 175) : QColor(46, 92, 68, 130);
    painter.save();
    painter.setBrush(Qt::NoBrush);
    for (int side = 0; side < 2; ++side) {
        const qreal base = side == 0 ? 10.0 : (w - 10.0);
        const qreal dir = side == 0 ? 1.0 : -1.0;
        for (int i = 0; i < 6; ++i) {
            const qreal x0 = base + dir * (i * 11.0);
            const qreal bh = 22.0 + (i % 3) * 11.0;
            const qreal sway = std::sin(m_time * 1.15 + i * 0.8 + side) * 4.5 + m_sway * 0.8;
            QPainterPath blade;
            blade.moveTo(x0, h);
            blade.quadTo(x0 + dir * 4.0 + sway * 0.5, h - bh * 0.55, x0 + sway, h - bh);
            painter.setPen(QPen(grassCol, 1.8, Qt::SolidLine, Qt::RoundCap));
            painter.drawPath(blade);
        }
    }
    painter.restore();
    drawDividerGlint(painter, m_footerTop, w, m_time,
                     dark ? QColor(236, 201, 94, 95) : QColor(184, 137, 24, 70));

    // Glowing firefly mason jar (left) + warm camp lantern (right).
    const qreal sy = (m_footerTop >= 0.0) ? m_footerTop : h;
    drawShelfShadow(painter, 46.0, sy, 14.0, 2.6, dark);
    painter.save();
    drawPropBounceTransform(painter, 46.0, sy, m_leftBounce, m_sway);
    drawFireflyJar(painter, 46.0, sy, m_time, m_glowSprites[kGlowGold], dark);
    painter.restore();

    const qreal rx = w - 46.0;
    drawShelfShadow(painter, rx, sy, 13.0, 2.5, dark);
    painter.save();
    drawPropBounceTransform(painter, rx, sy, m_rightBounce, m_sway);
    drawCampLantern(painter, rx, sy, m_time, m_glowSprites[kGlowGold], dark);
    painter.restore();
}

void SeasonalOverlay::paintPreview(QPainter &painter, const QRectF &target, qreal radius,
                                   bool splitLightDark)
{
    if (!m_preview || m_effect == SeasonalEffect::None || width() <= 0 || height() <= 0 ||
        target.isEmpty()) {
        return;
    }
    const qreal sx = target.width() / static_cast<qreal>(width());
    const qreal sy = target.height() / static_cast<qreal>(height());
    const QPainterPath cardClip = roundedPath(target, radius);

    if (!splitLightDark) {
        painter.save();
        painter.setClipPath(cardClip, Qt::IntersectClip);
        painter.translate(target.topLeft());
        painter.scale(sx, sy);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        paintScene(painter, currentTheme().kind == AppTheme::Dark);
        painter.restore();
        return;
    }

    const QPointF splitTop(target.left() + target.width() * 0.62, target.top());
    const QPointF splitBottom(target.left() + target.width() * 0.38, target.bottom());

    QPainterPath lightSide;
    lightSide.moveTo(target.topLeft());
    lightSide.lineTo(splitTop);
    lightSide.lineTo(splitBottom);
    lightSide.lineTo(target.bottomLeft());
    lightSide.closeSubpath();

    QPainterPath darkSide;
    darkSide.moveTo(splitTop);
    darkSide.lineTo(target.topRight() + QPointF(1, 0));
    darkSide.lineTo(target.bottomRight() + QPointF(1, 1));
    darkSide.lineTo(splitBottom + QPointF(0, 1));
    darkSide.closeSubpath();

    painter.save();
    painter.setClipPath(cardClip.intersected(lightSide), Qt::IntersectClip);
    painter.translate(target.topLeft());
    painter.scale(sx, sy);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    paintScene(painter, false);
    painter.restore();

    painter.save();
    painter.setClipPath(cardClip.intersected(darkSide), Qt::IntersectClip);
    painter.translate(target.topLeft());
    painter.scale(sx, sy);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    paintScene(painter, true);
    painter.restore();

    // Subtle diagonal hairline so the light/dark split stays crisp over decorations.
    painter.save();
    painter.setClipPath(cardClip, Qt::IntersectClip);
    painter.setPen(QPen(QColor(255, 255, 255, 115), 1.0));
    painter.drawLine(splitTop, splitBottom);
    painter.restore();
}

void SeasonalOverlay::paintEvent(QPaintEvent *)
{
    if (m_preview || m_effect == SeasonalEffect::None) {
        return;
    }
    const Theme &theme = currentTheme();
    const bool dark = theme.kind == AppTheme::Dark;
    QPainter painter(this);
    preparePainter(painter);
    paintScene(painter, dark);
}

void SeasonalOverlay::paintScene(QPainter &painter, bool dark)
{
    ensureGlowSprites();
    painter.setOpacity(1.0);
    painter.setPen(Qt::NoPen);

    switch (m_effect) {
    case SeasonalEffect::Snow:
        drawChristmasDecor(painter, dark);
        break;
    case SeasonalEffect::Bats:
        drawHalloweenDecor(painter, dark);
        break;
    case SeasonalEffect::Confetti:
        drawNewYearDecor(painter, dark);
        break;
    case SeasonalEffect::Petals:
        drawSpringDecor(painter, dark);
        break;
    case SeasonalEffect::Leaves:
        drawAutumnDecor(painter, dark);
        break;
    case SeasonalEffect::Hearts:
        drawValentineDecor(painter, dark);
        break;
    case SeasonalEffect::Lanterns:
        drawLunarDecor(painter, dark);
        break;
    case SeasonalEffect::Rain:
        drawRainDecor(painter, dark);
        break;
    case SeasonalEffect::Fireflies:
        drawFirefliesDecor(painter, dark);
        break;
    case SeasonalEffect::None:
        break;
    }

    drawProgressBarDecor(painter, dark);

    static const QColor kConfettiDark[] = {QColor("#f2c14e"), QColor("#ffe082"), QColor("#e2e8f0"),
                                           QColor("#93c5fd")};
    static const QColor kConfettiLight[] = {QColor("#b88612"), QColor("#d99a1e"), QColor("#64748b"),
                                            QColor("#1e3a8a")};
    static const QColor kLeafDark[] = {QColor("#d97b3a"), QColor("#c44d44"), QColor("#e2a648"),
                                       QColor("#a85828")};
    static const QColor kLeafLight[] = {QColor("#bf5e20"), QColor("#9e342c"), QColor("#c7851c"),
                                        QColor("#803f14")};

    for (const Particle &p : m_particles) {
        const qreal drawX = p.dropped ? p.x : particleRenderX(p);
        painter.save();
        painter.translate(drawX, p.y);
        switch (m_effect) {
        case SeasonalEffect::Snow: {
            const QPixmap &sprite = m_snowSprites[dark ? 1 : 0][std::clamp(p.layer, 0, 2)];
            painter.setOpacity(p.alpha);
            if (p.dropped) {
                // Slight vertical stretch gives falling snow clumps tangible weight.
                const qreal stretch = 1.0 + std::clamp<qreal>(p.vy / 520.0, 0.0, 0.35);
                const qreal half = p.size * 0.5;
                painter.drawPixmap(QRectF(-half, -half * stretch, p.size, p.size * stretch),
                                   sprite, sprite.rect());
                break;
            }
            if (p.layer == 2) {
                painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
                painter.rotate(p.angle * 57.2958);
            }
            const qreal half = p.size * 0.5;
            painter.drawPixmap(QRectF(-half, -half, p.size, p.size), sprite, sprite.rect());
            if (p.layer == 2) {
                painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
            }
            break;
        }
        case SeasonalEffect::Confetti: {
            painter.rotate(p.angle * 57.2958);
            const qreal flutter = 0.35 + 0.65 * std::abs(std::cos(p.angle * 2.1));
            const QColor base = (dark ? kConfettiDark : kConfettiLight)[p.variant % 4];
            painter.fillRect(QRectF(-p.size * 0.5, -p.size * 0.22 * flutter, p.size,
                                    p.size * 0.44 * flutter),
                             withAlpha(base, p.alpha));
            break;
        }
        case SeasonalEffect::Petals: {
            painter.rotate(p.angle * 57.2958);
            const qreal pitch = 0.55 + 0.45 * std::abs(std::cos(m_time * 1.8 + p.phase));
            painter.scale(1.0, pitch);
            const QColor base = dark ? QColor(250, 188, 212) : QColor(232, 108, 152);
            drawSakuraPetal(painter, p.size, withAlpha(base, p.alpha));
            break;
        }
        case SeasonalEffect::Leaves: {
            painter.rotate(p.angle * 57.2958);
            const qreal pitch = 0.62 + 0.38 * std::abs(std::cos(m_time * 1.5 + p.phase));
            painter.scale(1.0, pitch);
            const QColor base = (dark ? kLeafDark : kLeafLight)[p.variant % 4];
            if (p.variant % 3 == 0) {
                drawGinkgoLeaf(painter, p.size, withAlpha(base, p.alpha));
            } else {
                drawMapleLeaf(painter, p.size, withAlpha(base, p.alpha));
            }
            break;
        }
        case SeasonalEffect::Hearts: {
            const QColor base = dark ? QColor(244, 114, 152) : QColor(219, 39, 102);
            drawHeart(painter, p.size, withAlpha(base, p.alpha));
            break;
        }
        case SeasonalEffect::Bats: {
            const QColor base = dark ? QColor(212, 194, 236) : QColor(42, 26, 56);
            drawGothicBat(painter, p.size, m_time * p.driftSpeed + p.phase,
                          withAlpha(base, p.alpha));
            break;
        }
        case SeasonalEffect::Lanterns: {
            const QColor gold = dark ? QColor(255, 212, 108) : QColor(208, 132, 22);
            painter.setBrush(withAlpha(gold, p.alpha));
            painter.drawEllipse(QPointF(0, 0), p.size * 0.5, p.size * 0.5);
            break;
        }
        case SeasonalEffect::Rain: {
            const QColor drop = dark ? QColor(175, 218, 242) : QColor(68, 120, 154);
            painter.setPen(QPen(withAlpha(drop, p.alpha), p.layer == 0 ? 0.85 : 1.15,
                                Qt::SolidLine, Qt::RoundCap));
            painter.drawLine(QPointF(0, 0), QPointF(-p.size * 0.14, p.size));
            break;
        }
        case SeasonalEffect::Fireflies: {
            const qreal glow = 0.25 + 0.75 * (0.5 + 0.5 * std::sin(m_time * 2.4 + p.phase));
            drawGlow(painter, m_glowSprites[kGlowGold], QPointF(0, 0), p.size * 3.6,
                     p.alpha * glow);
            break;
        }
        case SeasonalEffect::None:
            break;
        }
        painter.restore();
    }
}

}  // namespace sky
