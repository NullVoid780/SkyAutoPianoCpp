#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <vector>

#include "qt_test_support.hpp"
#include "services/library/library_service.hpp"
#include "services/library/playlist_service.hpp"
#include "services/library/recent_service.hpp"
#include "services/notifications/toast_service.hpp"
#include "services/playback/playback_port.hpp"
#include "services/settings/config_service.hpp"
#include "services/settings/ui_state_service.hpp"
#include "ui/controllers/player_controller.hpp"

using namespace sky;

namespace {

class FakePlaybackPort final : public IPlaybackPort {
public:
    std::vector<PlayRequest> requests;
    int stopCalls = 0;
    bool playing = false;

    void play(const PlayRequest &request) override {
        requests.push_back(request);
        playing = true;
        emit started();
    }

    void stop() override {
        ++stopCalls;
        playing = false;
        emit stopped(true);
    }

    bool isPlaying() const override { return playing; }

    void finishNaturally() {
        playing = false;
        emit stopped(false);
    }

    void advanceTo(int second) { emit progress(second); }
};

void writeFile(const std::filesystem::path &file, const std::string &text) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

struct PlayerFixture {
    bool appReady = (ensureCoreApp(), true);
    TempDir dir;
    ConfigService config{dir.path() / "config"};
    UiStateService uiState{dir.path() / "data"};
    RecentService recent{uiState};
    PlaylistService playlists{dir.path() / "data"};
    LibraryService library{dir.path() / "data", playlists};
    ToastService toasts;
    FakePlaybackPort playback;
    PlayerController controller{library, playback, recent, config, toasts};

    PlayerFixture() {
        config.load();
        uiState.load();
        playlists.load();
        library.load();

        OrderedJson panel = OrderedJson::object();
        panel["delayNext"] = 0;
        config.updatePanel(panel);

        const auto a = dir.path() / "in" / "SongA.json";
        const auto b = dir.path() / "in" / "SongB.json";
        writeFile(
            a,
            R"([{"name":"Song A","bpm":60,"songNotes":[{"time":0,"key":"Key0"},{"time":3000,"key":"Key1"}]}])");
        writeFile(
            b,
            R"([{"name":"Song B","bpm":60,"songNotes":[{"time":0,"key":"Key2"},{"time":2000,"key":"Key3"}]}])");

        bool done = false;
        QObject::connect(&library, &LibraryService::importFinished,
                         [&](const ImportSummary &) { done = true; });
        library.importFiles({a, b});
        REQUIRE(waitUntil([&] { return done; }));
        REQUIRE(library.size() == 2);

        controller.setVisibleIndicesProvider([this] {
            std::vector<int> indices;
            for (int i = 0; i < library.size(); ++i) {
                indices.push_back(i);
            }
            return indices;
        });
    }
};

}  // namespace

TEST_CASE("PlayerController selects local sheets, tracks recents, seeks, and toggles playback") {
    PlayerFixture f;
    bool loaded = false;
    f.controller.selectLocal(0, true, [&] { loaded = true; });
    REQUIRE(waitUntil([&] { return loaded; }));
    CHECK(f.controller.target().kind == PlaybackTarget::Kind::Local);
    CHECK(f.controller.target().name == "Song A");
    CHECK(f.controller.target().totalSeconds == 4);
    CHECK(f.recent.contains("Song A"));

    f.controller.seek(2);
    CHECK(f.controller.position() == 2);
    f.controller.seek(99);
    CHECK(f.controller.position() == 4);

    f.controller.togglePlay();
    CHECK(f.controller.isPlaying());
    REQUIRE(f.playback.requests.size() == 1);
    CHECK(f.playback.requests[0].startSec == 4);

    f.playback.advanceTo(1);
    CHECK(f.controller.position() == 1);

    f.controller.togglePlay();
    CHECK_FALSE(f.controller.isPlaying());
    CHECK(f.playback.stopCalls == 1);
}

TEST_CASE("PlayerController cycles loop modes and advances on natural completion") {
    PlayerFixture f;
    bool loaded = false;
    f.controller.selectLocal(0, false, [&] { loaded = true; });
    REQUIRE(waitUntil([&] { return loaded; }));

    CHECK(f.controller.loopMode() == LoopMode::Off);
    f.controller.cycleLoopMode();
    CHECK(f.controller.loopMode() == LoopMode::All);
    f.controller.cycleLoopMode();
    CHECK(f.controller.loopMode() == LoopMode::One);
    f.controller.cycleLoopMode();
    CHECK(f.controller.loopMode() == LoopMode::Shuffle);
    f.controller.cycleLoopMode();
    CHECK(f.controller.loopMode() == LoopMode::Off);

    // LoopMode::One replays current song after delay.
    f.controller.cycleLoopMode();
    f.controller.cycleLoopMode();
    REQUIRE(f.controller.loopMode() == LoopMode::One);
    f.controller.togglePlay();
    REQUIRE(f.playback.requests.size() == 1);
    f.playback.finishNaturally();
    CHECK_FALSE(f.controller.isPlaying());
    REQUIRE(waitUntil([&] { return f.playback.requests.size() == 2; }, 2000));
    CHECK(f.controller.target().name == "Song A");

    // Stop cleanly before LoopMode::All test.
    f.controller.togglePlay();
    CHECK_FALSE(f.controller.isPlaying());

    // LoopMode::All advances to Song B.
    f.controller.cycleLoopMode();
    f.controller.cycleLoopMode();
    f.controller.cycleLoopMode();
    REQUIRE(f.controller.loopMode() == LoopMode::All);
    f.controller.togglePlay();
    f.playback.finishNaturally();
    REQUIRE(waitUntil(
        [&] { return f.controller.target().name == "Song B" && f.playback.requests.size() == 3; },
        2000));
    f.controller.togglePlay();

    // LoopMode::Shuffle advances to a random other song; with two songs the
    // only candidate besides the current one is Song A.
    f.controller.cycleLoopMode();
    f.controller.cycleLoopMode();
    REQUIRE(f.controller.loopMode() == LoopMode::Shuffle);
    f.controller.togglePlay();
    const auto requestsBefore = f.playback.requests.size();
    f.playback.finishNaturally();
    REQUIRE(waitUntil(
        [&] {
            return f.controller.target().name == "Song A" &&
                   f.playback.requests.size() == requestsBefore + 1;
        },
        2000));
    f.controller.togglePlay();
}

TEST_CASE("PlayerController supersedes stale async selection and reacts to library deletion") {
    PlayerFixture f;
    bool firstRan = false;
    bool secondRan = false;
    f.controller.selectLocal(0, false, [&] { firstRan = true; });
    f.controller.selectLocal(1, false, [&] { secondRan = true; });
    REQUIRE(waitUntil([&] { return secondRan; }));
    CHECK_FALSE(firstRan);
    CHECK(f.controller.target().name == "Song B");

    // Deleting active sheet clears or selects remaining neighbor cleanly.
    REQUIRE(f.library.deleteSheet(1).ok());
    REQUIRE(waitUntil([&] { return f.controller.target().name == "Song A"; }));
    REQUIRE(f.library.deleteSheet(0).ok());
    CHECK(f.controller.target().kind == PlaybackTarget::Kind::None);
}

TEST_CASE("the now-playing queue matches what next and previous step through") {
    PlayerFixture f;
    // The view puts B before A, as a reordered playlist would. Picking B
    // captures that order, duplicates and stale indices dropped.
    f.controller.setVisibleIndicesProvider([] { return std::vector<int>{1, 0, 1, 99}; });
    f.controller.setVisibleListTitleProvider([] { return QStringLiteral("My Playlist"); });
    bool loaded = false;
    f.controller.selectLocal(1, false, [&] { loaded = true; });
    REQUIRE(waitUntil([&] { return loaded; }));

    PlaybackQueue queue = f.controller.nowPlayingQueue();
    CHECK(queue.title == QStringLiteral("My Playlist"));
    REQUIRE(queue.songs.size() == 2);
    CHECK(queue.songs[0].title == QStringLiteral("Song B"));
    CHECK(queue.songs[0].current);
    CHECK(queue.songs[1].title == QStringLiteral("Song A"));
    CHECK_FALSE(queue.songs[1].current);

    // The screen moves on - another tab, a search filter hiding the
    // current song, then no local list at all. The session's queue and
    // its title don't follow it.
    f.controller.setVisibleIndicesProvider([] { return std::vector<int>{0}; });
    f.controller.setVisibleListTitleProvider([] { return QStringLiteral("All Songs"); });
    queue = f.controller.nowPlayingQueue();
    CHECK(queue.title == QStringLiteral("My Playlist"));
    REQUIRE(queue.songs.size() == 2);
    CHECK(queue.songs[0].title == QStringLiteral("Song B"));
    CHECK(queue.songs[0].current);
    f.controller.setVisibleIndicesProvider([] { return std::vector<int>{}; });
    queue = f.controller.nowPlayingQueue();
    REQUIRE(queue.songs.size() == 2);
    CHECK(queue.songs[0].current);

    // Direct Store playback has no queue to invent, and it clears the old
    // session's queue with it.
    f.controller.setRemoteTarget("Store Song", "Someone", "", {}, {});
    queue = f.controller.nowPlayingQueue();
    REQUIRE(queue.songs.size() == 1);
    CHECK(queue.songs[0].index == -1);
    CHECK(queue.songs[0].title == QStringLiteral("Store Song"));
    CHECK(queue.songs[0].current);

    // A fresh manual pick captures the list on screen then, and picking a
    // queue song while paused selects and starts it inside that queue.
    f.controller.setVisibleIndicesProvider([] { return std::vector<int>{0, 1}; });
    loaded = false;
    f.controller.selectLocal(1, false, [&] { loaded = true; });
    REQUIRE(waitUntil([&] { return loaded; }));
    f.controller.playQueueSong(0);
    REQUIRE(waitUntil(
        [&] { return f.controller.target().name == "Song A" && f.controller.isPlaying(); }));
    CHECK(f.controller.nowPlayingQueue().songs.size() == 2);
    f.controller.togglePlay();
}

TEST_CASE("the queue belongs to the playback session, not the screen") {
    PlayerFixture f;
    const auto c = f.dir.path() / "in" / "SongC.json";
    const auto d = f.dir.path() / "in" / "SongD.json";
    writeFile(c, R"([{"name":"Song C","bpm":60,"songNotes":[{"time":0,"key":"Key4"}]}])");
    writeFile(d, R"([{"name":"Song D","bpm":60,"songNotes":[{"time":0,"key":"Key5"}]}])");
    bool imported = false;
    QObject::connect(&f.library, &LibraryService::importFinished,
                     [&](const ImportSummary &) { imported = true; });
    f.library.importFiles({c, d});
    REQUIRE(waitUntil([&] { return imported; }));
    REQUIRE(f.library.size() == 4);  // A, B, C, D in library order

    // A playlist holding C, A, D in that order; B isn't in it. Picking C
    // captures exactly that session.
    f.controller.setVisibleIndicesProvider([] { return std::vector<int>{2, 0, 3}; });
    f.controller.setVisibleListTitleProvider([] { return QStringLiteral("Set List"); });
    bool loaded = false;
    f.controller.selectLocal(2, false, [&] { loaded = true; });
    REQUIRE(waitUntil([&] { return loaded; }));

    // Switch to a tab showing only B. Next still plays A, the song after C
    // in the captured order, and the panel shows the same three songs.
    f.controller.setVisibleIndicesProvider([] { return std::vector<int>{1}; });
    f.controller.setVisibleListTitleProvider([] { return QStringLiteral("Favorite"); });
    f.controller.next();
    REQUIRE(waitUntil([&] { return f.controller.target().name == "Song A"; }));
    PlaybackQueue queue = f.controller.nowPlayingQueue();
    CHECK(queue.title == QStringLiteral("Set List"));
    REQUIRE(queue.songs.size() == 3);
    CHECK(queue.songs[0].title == QStringLiteral("Song C"));
    CHECK(queue.songs[1].title == QStringLiteral("Song A"));
    CHECK(queue.songs[1].current);
    CHECK(queue.songs[2].title == QStringLiteral("Song D"));

    // Renames read fresh, because the queue stores identities. A deleted
    // song quietly leaves both the panel and the walk.
    REQUIRE(f.library.updateEntryField(2, "name", "Song C2").ok());
    CHECK(f.controller.nowPlayingQueue().songs[0].title == QStringLiteral("Song C2"));
    REQUIRE(f.library.deleteSheet(3).ok());
    queue = f.controller.nowPlayingQueue();
    REQUIRE(queue.songs.size() == 2);
    CHECK(queue.songs[1].current);

    // Shuffle draws from the captured queue too: with D deleted and A
    // playing, the only candidate is C. B, still on screen, can't appear.
    f.controller.cycleLoopMode();
    f.controller.cycleLoopMode();
    f.controller.cycleLoopMode();
    REQUIRE(f.controller.loopMode() == LoopMode::Shuffle);
    f.controller.togglePlay();
    const auto requestsBefore = f.playback.requests.size();
    f.playback.finishNaturally();
    REQUIRE(waitUntil(
        [&] {
            return f.controller.target().name == "Song C2" &&
                   f.playback.requests.size() == requestsBefore + 1;
        },
        2000));
    f.controller.togglePlay();

    // Previous wraps inside the same queue, back to A.
    f.controller.previous();
    REQUIRE(waitUntil([&] { return f.controller.target().name == "Song A"; }));
}
