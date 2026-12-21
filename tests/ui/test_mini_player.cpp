#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ui/main_window/mini_player.hpp"

using namespace sky;

TEST_CASE("the mini player starts in the bottom-left corner above the taskbar") {
    // Available geometry for a 1920 x 1080 primary screen with a 40 px
    // bottom taskbar. Using raw screen height here would put the pill 40 px
    // lower, behind that taskbar.
    const QRect available(0, 0, 1920, 1040);
    const QPoint position = miniPlayerDefaultPosition(available, QSize(300, 46));
    CHECK(position == QPoint(16, 978));
    CHECK(position.x() - available.left() == 16);
    CHECK(available.bottom() + 1 - (position.y() + 46) == 16);
    // The anchor uses the expanded width, so hover growth to the right
    // cannot push the pill off the available screen.
    CHECK(position.x() + 300 <= available.right() + 1);

    // Offset available geometry stays authoritative on both axes, as it is
    // with taskbars or a primary display away from the desktop origin.
    CHECK(miniPlayerDefaultPosition(QRect(-1856, 30, 1856, 970), QSize(300, 46)) ==
          QPoint(-1840, 938));
}

TEST_CASE("a remembered mini player position is clamped to a visible screen") {
    const QList<QRect> screens{QRect(-1280, 0, 1280, 984), QRect(0, 0, 1920, 1040)};
    CHECK(miniPlayerClampedPosition(QPoint(-400, 500), QSize(300, 46), screens) ==
          QPoint(-400, 500));
    CHECK(miniPlayerClampedPosition(QPoint(1800, 2000), QSize(300, 46), screens) ==
          QPoint(1620, 994));
    CHECK(miniPlayerClampedPosition(QPoint(-5000, -500), QSize(300, 46), screens) ==
          QPoint(-1280, 0));
    // A display narrower than the expanded pill still gets a stable origin.
    CHECK(miniPlayerClampedPosition(QPoint(90, 90), QSize(300, 46), {QRect(10, 20, 280, 200)}) ==
          QPoint(10, 90));
}

TEST_CASE("the mini player border follows the reported song position") {
    CHECK(miniPlayerProgress(0, 180) == 0.0);
    CHECK(miniPlayerProgress(45, 180) == Catch::Approx(0.25));
    CHECK(miniPlayerProgress(999, 180) == 1.0);
    CHECK(miniPlayerProgress(12, 0) == 0.0);
}

TEST_CASE("the mini player progress is a straight line on the bottom edge") {
    const QRectF pill(0, 0, 298, 44);
    const auto full = miniPlayerProgressBorderPoints(pill, 1.0);
    const auto quarter = miniPlayerProgressBorderPoints(pill, 0.25);
    REQUIRE(full.size() == 2);
    REQUIRE(quarter.size() == 2);
    // Only the straight portion of the bottom edge: the span starts and
    // ends past the corner tangent points (radius 22, plus a 2 px inset
    // for the round caps), so no corner curve is ever included.
    CHECK(full.first().x() == Catch::Approx(24.0));
    CHECK(full.last().x() == Catch::Approx(274.0));
    // A quarter of the song covers the left quarter of that span, never a
    // segment anchored at the right side.
    CHECK(quarter.first().x() == Catch::Approx(full.first().x()));
    CHECK(quarter.last().x() ==
          Catch::Approx(full.first().x() + (full.last().x() - full.first().x()) * 0.25));
    CHECK(quarter.last().x() < pill.center().x());
    // Zero curve: every point sits exactly on the bottom line. Any return
    // to corner following would lift an end above it and fail here.
    for (const auto &points : {full, quarter}) {
        for (const QPointF &point : points) {
            CHECK(point.y() == Catch::Approx(pill.bottom()));
        }
    }
}

TEST_CASE("the mini player cover slot and text share one derived margin") {
    // The real collapsed body: a 178 x 46 window with a 1 px inset.
    const QRectF pill(1, 1, 176, 44);
    const QRectF slot = miniPlayerCoverRect(pill);
    CHECK(slot.left() - pill.left() == Catch::Approx(6.0));
    CHECK(slot.top() - pill.top() == Catch::Approx(6.0));
    CHECK(pill.bottom() - slot.bottom() == Catch::Approx(6.0));
    // The title and author sit exactly that same margin past the icon.
    CHECK(miniPlayerTextLeft(pill) - slot.right() == Catch::Approx(6.0));
    CHECK(miniPlayerTextLeft(pill) == Catch::Approx(45.0));

    // The equality comes from the body geometry, not a copied constant, so
    // a different height keeps the left, top, bottom and text gaps equal.
    const QRectF taller(10, 20, 300, 50);
    const QRectF moved = miniPlayerCoverRect(taller);
    CHECK(moved.left() - taller.left() == Catch::Approx(moved.top() - taller.top()));
    CHECK(moved.left() - taller.left() == Catch::Approx(taller.bottom() - moved.bottom()));
    CHECK(miniPlayerTextLeft(taller) - moved.right() ==
          Catch::Approx(moved.left() - taller.left()));
}

TEST_CASE("the mini player only stands in while the main window is away") {
    // An open main window always wins, including at startup and when a song
    // gets selected while the user is looking at the library.
    CHECK(!miniPlayerShouldShow(true, true, MainWindowPresence::Open));
    CHECK(miniPlayerShouldShow(true, true, MainWindowPresence::Minimized));
    CHECK(miniPlayerShouldShow(true, true, MainWindowPresence::Hidden));

    // The toggle (and the pill's x button, which flips it) and an empty
    // target both keep the pill away no matter what the main window does.
    for (const auto presence :
         {MainWindowPresence::Open, MainWindowPresence::Minimized, MainWindowPresence::Hidden}) {
        CHECK(!miniPlayerShouldShow(false, true, presence));
        CHECK(!miniPlayerShouldShow(true, false, presence));
        CHECK(!miniPlayerShouldShow(false, false, presence));
    }
}

TEST_CASE("the playlist panel opens above the pill and only flips when it must") {
    const QRect available(0, 0, 1920, 1040);
    const QSize panel(336, 382);
    // Default bottom-left pill: panel sits directly above it, left edges
    // aligned, one 8 px gap between them.
    const QRect pill(16, 978, 336, 46);
    const QRect above = miniPlayerQueuePanelRect(pill, panel, available);
    CHECK(above == QRect(16, 978 - 8 - 382, 336, 382));
    CHECK(pill.top() - (above.bottom() + 1) == 8);

    // A pill dragged to the top has genuinely no room above, so the panel
    // flips below it instead of leaving the screen.
    const QRect topPill(16, 0, 336, 46);
    CHECK(miniPlayerQueuePanelRect(topPill, panel, available).top() == 46 + 8);

    // Dragged to the right edge, the panel clamps fully on screen while
    // still opening upward.
    const QRect right = miniPlayerQueuePanelRect(QRect(1700, 978, 336, 46), panel, available);
    CHECK(right.right() == available.right());
    CHECK(right.bottom() < 978);

    // Height grows with the list and caps at eight rows.
    CHECK(miniPlayerQueuePanelHeight(1) == 40 + 42 + 6);
    CHECK(miniPlayerQueuePanelHeight(8) == 382);
    CHECK(miniPlayerQueuePanelHeight(200) == miniPlayerQueuePanelHeight(8));
}

TEST_CASE("every mini player control click maps to its real action") {
    // The playlist button shipped once with a click case that only set the
    // tooltip, so the panel never opened. Lock the whole mapping, not just
    // that one button.
    CHECK(miniPlayerControlAction(MiniPlayerControl::Queue, true) ==
          MiniPlayerAction::ToggleQueue);
    CHECK(miniPlayerControlAction(MiniPlayerControl::Queue, false) ==
          MiniPlayerAction::ToggleQueue);
    CHECK(miniPlayerControlAction(MiniPlayerControl::Play, true) ==
          MiniPlayerAction::TogglePlay);
    CHECK(miniPlayerControlAction(MiniPlayerControl::Play, false) ==
          MiniPlayerAction::TogglePlay);
    CHECK(miniPlayerControlAction(MiniPlayerControl::Hide, true) == MiniPlayerAction::Hide);
    CHECK(miniPlayerControlAction(MiniPlayerControl::None, true) == MiniPlayerAction::None);

    // Previous and next need a local list; direct Store playback has none.
    CHECK(miniPlayerControlAction(MiniPlayerControl::Previous, true) ==
          MiniPlayerAction::Previous);
    CHECK(miniPlayerControlAction(MiniPlayerControl::Next, true) == MiniPlayerAction::Next);
    CHECK(miniPlayerControlAction(MiniPlayerControl::Previous, false) ==
          MiniPlayerAction::None);
    CHECK(miniPlayerControlAction(MiniPlayerControl::Next, false) == MiniPlayerAction::None);
}

TEST_CASE("only the pill body double-clicks back to the main window") {
    // The body is the stand-in for the app, so a double-click there asks
    // for the main window. A double-click on a control is just two quick
    // uses of that control and must not restore anything out from under
    // the user. The playlist panel is its own window with no double-click
    // handler at all, so song rows can't restore either.
    CHECK(miniPlayerDoubleClickRestores(MiniPlayerControl::None));
    for (const auto control : {MiniPlayerControl::Previous, MiniPlayerControl::Play,
                               MiniPlayerControl::Next, MiniPlayerControl::Queue,
                               MiniPlayerControl::Hide}) {
        CHECK(!miniPlayerDoubleClickRestores(control));
    }
}
