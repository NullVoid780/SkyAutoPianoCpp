#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCoreApplication>
#include <QVBoxLayout>
#include <QWidget>

#include "qt_test_support.hpp"
#include "ui/animation/expand_reveal.hpp"
#include "ui/animation/horizontal_expand.hpp"
#include "ui/main_window/nav_drawer.hpp"
#include "ui/widgets/inline_switch.hpp"

using namespace sky;

namespace {

QApplication &ensureWidgetApp() {
    if (auto *existing = qobject_cast<QApplication *>(QCoreApplication::instance())) {
        return *existing;
    }
    static int argc = 1;
    static char name[] = "skyautopiano_tests";
    static char *argv[] = {name, nullptr};
    static auto *app = new QApplication(argc, argv);
    return *app;
}

}  // namespace

TEST_CASE("ExpandReveal starts collapsed and toggles height immediately and smoothly") {
    ensureWidgetApp();

    QWidget host;
    auto *layout = new QVBoxLayout(&host);
    auto *content = new QWidget(&host);
    content->setFixedHeight(44);
    auto *reveal = new ExpandReveal(content, 40, &host);
    layout->addWidget(reveal);
    host.resize(300, 200);
    host.show();

    CHECK_FALSE(reveal->isExpanded());
    CHECK(reveal->isHidden());
    CHECK(reveal->maximumHeight() == 0);
    CHECK(reveal->progress() == 0.0);

    reveal->setExpanded(true, false);
    CHECK(reveal->isExpanded());
    CHECK_FALSE(reveal->isHidden());
    CHECK(reveal->progress() == 1.0);
    CHECK(reveal->maximumHeight() == QWIDGETSIZE_MAX);

    reveal->setExpanded(false, true);
    CHECK_FALSE(reveal->isExpanded());
    REQUIRE(waitUntil([reveal] { return reveal->isHidden() && reveal->progress() == 0.0; }, 1000));
    CHECK(reveal->maximumHeight() == 0);

    reveal->setExpanded(true, true);
    CHECK(reveal->isExpanded());
    CHECK_FALSE(reveal->isHidden());
    reveal->setExpanded(false, true);
    CHECK_FALSE(reveal->isExpanded());
    REQUIRE(waitUntil([reveal] { return reveal->isHidden() && reveal->progress() == 0.0; }, 1000));
}

TEST_CASE("HorizontalExpand interpolates width and reverses smoothly mid-flight") {
    ensureWidgetApp();

    QWidget host;
    QWidget target(&host);
    HorizontalExpand expand(&target, 38, 220, 40);

    CHECK_FALSE(expand.isExpanded());
    CHECK(expand.currentWidth() == 38);
    CHECK(target.width() == 38);

    expand.setExpanded(true, false);
    CHECK(expand.isExpanded());
    CHECK(expand.currentWidth() == 220);
    CHECK(target.width() == 220);

    expand.setRange(38, 260);
    CHECK(expand.currentWidth() == 260);
    CHECK(target.width() == 260);

    expand.setExpanded(false, true);
    CHECK_FALSE(expand.isExpanded());
    REQUIRE(waitUntil([&expand] { return !expand.isRunning() && expand.progress() == 0.0; }, 1000));
    CHECK(expand.currentWidth() == 38);

    expand.setExpanded(true, true);
    CHECK(expand.isExpanded());
    REQUIRE(waitUntil([&expand] { return expand.progress() > 0.0; }, 500));
    expand.setExpanded(false, true);
    CHECK_FALSE(expand.isExpanded());
    REQUIRE(waitUntil([&expand] { return !expand.isRunning() && expand.progress() == 0.0; }, 1000));
    CHECK(expand.currentWidth() == 38);
}

TEST_CASE("InlineSwitch keeps its slide animation running across matching sync updates") {
    ensureWidgetApp();

    InlineSwitch sw(QStringLiteral("Long-press mode: "));
    QObject::connect(&sw, &QAbstractButton::toggled, &sw,
                     [&sw](bool checked) { sw.setCheckedSilently(checked); });

    sw.click();
    CHECK(sw.isChecked());
    CHECK(sw.position() < 0.5);
    REQUIRE(waitUntil([&sw] { return sw.position() == 1.0; }, 1000));

    sw.click();
    CHECK_FALSE(sw.isChecked());
    CHECK(sw.position() > 0.5);
    REQUIRE(waitUntil([&sw] { return sw.position() == 0.0; }, 1000));
}

TEST_CASE("NavDrawer slides in from offscreen and slides back out before hiding") {
    ensureWidgetApp();

    QWidget host;
    host.resize(750, 600);
    host.show();
    NavDrawer drawer(&host);
    drawer.syncToWindow();

    CHECK_FALSE(drawer.isOpen());
    CHECK(drawer.isHidden());
    CHECK(drawer.x() < 0);

    drawer.setOpen(true);
    CHECK(drawer.isOpen());
    CHECK_FALSE(drawer.isHidden());
    CHECK(drawer.x() < 0);
    REQUIRE(waitUntil([&drawer] { return drawer.x() == 0; }, 1000));

    drawer.setOpen(false);
    CHECK_FALSE(drawer.isOpen());
    CHECK(drawer.x() > -200);
    REQUIRE(waitUntil([&drawer] { return drawer.isHidden() && drawer.x() < -200; }, 1000));
}
