#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>
#include <QWidget>

#include <filesystem>

#include "qt_test_support.hpp"
#include "ui/main_window/drop_overlay.hpp"
#include "ui/main_window/sheet_drop.hpp"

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

QString touch(const QTemporaryDir &root, const QString &relative) {
    const QString path = root.filePath(relative);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write("[]");
    return path;
}

QUrl local(const QString &path) {
    return QUrl::fromLocalFile(path);
}

std::filesystem::path native(const QString &path) {
    return std::filesystem::path(
        QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath()).toStdWString());
}

}  // namespace

TEST_CASE("sheet files are recognised by their extension, in any case") {
    CHECK(isSheetFile(QStringLiteral("song.json")));
    CHECK(isSheetFile(QStringLiteral("C:/sheets/Song.TXT")));
    CHECK(isSheetFile(QStringLiteral("song.SkySheet")));
    CHECK(isSheetFile(QStringLiteral("song.mid")));
    CHECK(isSheetFile(QStringLiteral("song.MIDI")));
    CHECK_FALSE(isSheetFile(QStringLiteral("cover.png")));
    CHECK_FALSE(isSheetFile(QStringLiteral("notes.abc")));
    CHECK_FALSE(isSheetFile(QStringLiteral("README")));
    CHECK_FALSE(isSheetFile(QStringLiteral("json")));
}

TEST_CASE("a drop preview counts sheets, folders and other files") {
    QTemporaryDir root;
    REQUIRE(root.isValid());
    const QString sheet = touch(root, QStringLiteral("a.json"));
    const QString midi = touch(root, QStringLiteral("b.mid"));
    const QString image = touch(root, QStringLiteral("cover.png"));
    QDir().mkpath(root.filePath(QStringLiteral("pack")));

    const SheetDropPreview files =
        previewSheetDrop({local(sheet), local(midi), local(image),
                          QUrl(QStringLiteral("https://example.com/song.json"))});
    CHECK(files.sheetFiles == 2);
    CHECK(files.folders == 0);
    CHECK(files.otherFiles == 2);
    CHECK(files.acceptable());
    CHECK(files.knownSheetCount() == 2);

    const SheetDropPreview folder =
        previewSheetDrop({local(root.filePath(QStringLiteral("pack"))), local(sheet)});
    CHECK(folder.folders == 1);
    CHECK(folder.acceptable());
    CHECK(folder.knownSheetCount() == 0);

    const SheetDropPreview rejected = previewSheetDrop({local(image)});
    CHECK_FALSE(rejected.acceptable());

    CHECK(containsLocalFiles({local(image)}));
    CHECK_FALSE(containsLocalFiles({QUrl(QStringLiteral("https://example.com/a.json"))}));
}

TEST_CASE("dropped folders are searched for sheets and duplicates are imported once") {
    QTemporaryDir root;
    REQUIRE(root.isValid());
    const QString loose = touch(root, QStringLiteral("loose.txt"));
    const QString second = touch(root, QStringLiteral("pack/b.skysheet"));
    const QString first = touch(root, QStringLiteral("pack/A.json"));
    const QString nested = touch(root, QStringLiteral("pack/deep/c.midi"));
    touch(root, QStringLiteral("pack/cover.png"));

    const SheetDropCollection collected = collectSheetDrop(
        {local(loose), local(root.filePath(QStringLiteral("pack"))), local(first), local(loose)});

    CHECK_FALSE(collected.truncated);
    REQUIRE(collected.files.size() == 4);
    CHECK(collected.files[0] == native(loose));
    CHECK(collected.files[1] == native(first));
    CHECK(collected.files[2] == native(second));
    CHECK(collected.files[3] == native(nested));
}

TEST_CASE("a drop stops at the sheet limit and says it was cut short") {
    QTemporaryDir root;
    REQUIRE(root.isValid());
    for (int i = 0; i < 5; ++i) {
        touch(root, QStringLiteral("pack/%1.json").arg(i));
    }
    const QUrl pack = local(root.filePath(QStringLiteral("pack")));

    const SheetDropCollection cut = collectSheetDrop({pack}, 3);
    CHECK(cut.truncated);
    CHECK(cut.files.size() == 3);

    const SheetDropCollection exact = collectSheetDrop({pack}, 5);
    CHECK_FALSE(exact.truncated);
    CHECK(exact.files.size() == 5);
}

TEST_CASE("the drop overlay appears, confirms a drop and fades away by itself") {
    ensureWidgetApp();
    QWidget host;
    host.resize(700, 500);
    host.show();
    auto *overlay = new DropOverlay(&host);

    CHECK(overlay->isHidden());
    overlay->present(DropOverlay::Mode::Ready, 3, false);
    CHECK(overlay->isPresented());
    CHECK_FALSE(overlay->isHidden());
    CHECK(overlay->geometry() == host.rect());

    overlay->confirm(3);
    CHECK(overlay->isConfirmed());
    REQUIRE(waitUntil([overlay] { return overlay->isHidden(); }, 3000));
    CHECK_FALSE(overlay->isPresented());
    CHECK_FALSE(overlay->isConfirmed());
}

TEST_CASE("the drop overlay shows rejected files and closes when the drag leaves") {
    ensureWidgetApp();
    QWidget host;
    host.resize(700, 500);
    host.show();
    auto *overlay = new DropOverlay(&host);

    overlay->present(DropOverlay::Mode::Rejected, 0, false);
    CHECK(overlay->mode() == DropOverlay::Mode::Rejected);
    overlay->present(DropOverlay::Mode::Ready, 1, true);
    CHECK(overlay->mode() == DropOverlay::Mode::Ready);

    overlay->dismiss();
    CHECK_FALSE(overlay->isPresented());
    REQUIRE(waitUntil([overlay] { return overlay->isHidden(); }, 2000));
}
