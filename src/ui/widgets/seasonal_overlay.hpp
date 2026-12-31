#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include <QElapsedTimer>
#include <QPixmap>
#include <QPoint>
#include <QPointer>
#include <QRectF>
#include <QWidget>

#include "ui/theme.hpp"

class QScrollBar;
class QSlider;
class QTimer;

namespace sky {

class SeasonalOverlay final : public QWidget {
    Q_OBJECT

public:
    struct PreviewLayout {
        QSize virtualSize;
        qreal footerTop = -1.0;
        std::vector<QRectF> cardRects;
        std::vector<QRectF> buttonRects;
        QRectF progressGroove;
        qreal progressRatio = 0.42;
    };

    explicit SeasonalOverlay(QWidget *owner);
    SeasonalOverlay(SeasonalEffect effect, const PreviewLayout &layout);

    void syncToWindow();
    bool effectsEnabled() const { return m_effectsEnabled; }
    void setEffectsEnabled(bool enabled);
    void celebrate();
    void stepPreview(qreal dt);
    void paintPreview(QPainter &painter, const QRectF &target, qreal radius, bool splitLightDark);

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    static constexpr int kPileBins = 32;

    struct Particle {
        qreal x = 0.0;
        qreal y = 0.0;
        qreal vx = 0.0;
        qreal vy = 0.0;
        qreal size = 0.0;
        qreal speedY = 0.0;
        qreal driftAmp = 0.0;
        qreal driftSpeed = 0.0;
        qreal phase = 0.0;
        qreal angle = 0.0;
        qreal spin = 0.0;
        qreal alpha = 0.0;
        int variant = 0;
        int layer = 1;
        bool burst = false;
        bool dropped = false;
        bool toFloorOnly = false;
        qreal snowMass = 0.0;
        qreal dropMinY = 0.0;
    };

    struct SurfaceKey {
        const QWidget *widget = nullptr;
        int subIndex = -1;
        bool operator==(const SurfaceKey &other) const = default;
    };

    struct SurfaceKeyHash {
        std::size_t operator()(const SurfaceKey &k) const noexcept {
            const auto a = reinterpret_cast<std::uintptr_t>(k.widget);
            const auto b = static_cast<std::size_t>(k.subIndex + 2);
            return a ^ (b * 0x9E3779B1U);
        }
    };

    struct Surface {
        QRectF edge;
        QRectF clipRect;
        qreal maxDepth = 9.0;
        qreal cornerInset = 10.0;
        qreal drape = 1.8;
        qreal seedPhase = 0.0;
        bool isFloor = false;
        bool isButton = false;
        std::array<qreal, kPileBins> depth{};
        int seenFrame = 0;
    };

    struct Spark {
        qreal x = 0.0;
        qreal y = 0.0;
        qreal vx = 0.0;
        qreal vy = 0.0;
        qreal life = 0.0;
        qreal maxLife = 1.0;
        qreal size = 2.0;
        int variant = 0;
    };

    struct RestingLeaf {
        qreal relX = 0.0;   // 0..1 across left or right corner band
        qreal offsetY = 0.0;
        qreal angle = 0.0;
        qreal size = 10.0;
        qreal alpha = 0.8;
        int variant = 0;
        bool rightSide = false;
        bool scattered = false;
        qreal sx = 0.0;
        qreal sy = 0.0;
        qreal vx = 0.0;
        qreal vy = 0.0;
        qreal spin = 0.0;
    };

    void ensureSnowSprites(bool dark);
    void ensureGlowSprites();
    void ensureVignetteCache(bool dark);
    void syncTimerState();
    void refreshEffect();
    void seedParticles(int count);
    void seedInitialSnow(Surface &surface);
    void seedCornerLeaves();
    void seedRestingPetals();
    void scatterCornerLeaves(qreal strength, qreal dirX, qreal dirY);
    void spawnBurstFlakes(int count, qreal impulseX, qreal impulseY);
    void spawnFlakeAt(qreal x, qreal y, qreal vx, qreal vy, qreal size, int layer = 1);
    void spawnDroppedSnow(qreal x, qreal y, qreal vx, qreal vy, qreal mass, qreal dropMinY,
                          bool toFloorOnly);
    void spawnFirework(qreal cx, qreal cy, bool doubleRing = false);
    void updateFooterTop();
    void hookScrollBars();
    void resetTransientMotion();
    void handleOwnerResize();
    qreal particleRenderX(const Particle &p) const;
    void rebuildSurfaces();
    void applyShake(qreal dx, qreal dy, qreal dt);
    void shedSnow(qreal strength, qreal dirX, qreal dirY);
    void pokeProp(bool rightSide, qreal strength = 1.0);
    void brushCursor();
    void settleSnow();
    void smoothPiles();
    void step();
    void advance(qreal dt, bool isPreview);
    void paintScene(QPainter &painter, bool dark);
    void drawChristmasDecor(QPainter &painter, bool dark);
    void drawHalloweenDecor(QPainter &painter, bool dark);
    void drawSpringDecor(QPainter &painter, bool dark);
    void drawAutumnDecor(QPainter &painter, bool dark);
    void drawNewYearDecor(QPainter &painter, bool dark);
    void drawValentineDecor(QPainter &painter, bool dark);
    void drawLunarDecor(QPainter &painter, bool dark);
    void drawRainDecor(QPainter &painter, bool dark);
    void drawFirefliesDecor(QPainter &painter, bool dark);
    void drawProgressBarDecor(QPainter &painter, bool dark);

    SeasonalEffect m_effect = SeasonalEffect::None;
    QTimer *m_timer = nullptr;
    QElapsedTimer m_elapsed;
    QPointer<QWidget> m_footerWidget;
    QPointer<QSlider> m_progressSlider;
    std::vector<QPointer<QScrollBar>> m_scrollBars;
    std::vector<Particle> m_particles;
    std::vector<Spark> m_sparks;
    std::vector<RestingLeaf> m_cornerLeaves;
    std::unordered_map<SurfaceKey, Surface, SurfaceKeyHash> m_surfaces;
    std::array<std::array<QPixmap, 3>, 2> m_snowSprites;
    std::array<QPixmap, 6> m_glowSprites;
    std::array<QPixmap, 2> m_vignetteCache;
    std::array<QSize, 2> m_vignetteSize;
    std::array<SeasonalEffect, 2> m_vignetteEffect{SeasonalEffect::None, SeasonalEffect::None};
    bool m_glowsReady = false;
    bool m_effectsEnabled = true;
    std::array<bool, 2> m_spritesReady{false, false};
    bool m_preview = false;
    QRectF m_previewProgressGroove;
    qreal m_previewProgressRatio = 0.42;
    bool m_seedInitialSnow = false;
    bool m_needsReseed = false;
    QSize m_lastSize;
    QPoint m_lastWinPos;
    bool m_hasWinPos = false;
    QPoint m_lastCursor;
    bool m_hasCursor = false;
    qreal m_footerTop = -1.0;
    qreal m_spiderDrop = 0.0;
    qreal m_spiderVel = 0.0;
    qreal m_sway = 0.0;
    qreal m_swayVel = 0.0;
    qreal m_leftBounce = 0.0;
    qreal m_leftBounceVel = 0.0;
    qreal m_rightBounce = 0.0;
    qreal m_rightBounceVel = 0.0;
    qreal m_propCooldown = 0.0;
    qreal m_frostPulse = 0.0;
    qreal m_fireworkCooldown = 3.5;
    qreal m_winVx = 0.0;
    qreal m_winVy = 0.0;
    qreal m_pendingShakeX = 0.0;
    qreal m_pendingShakeY = 0.0;
    qreal m_turbulence = 0.0;
    qreal m_time = 0.0;
    int m_frame = 0;
    int m_surfaceStamp = 0;
};

}  // namespace sky
