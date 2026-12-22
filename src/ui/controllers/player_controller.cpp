#include "ui/controllers/player_controller.hpp"

#include <QRandomGenerator>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <set>

#include "core/string_utils.hpp"
#include "core/translator.hpp"
#include "services/library/library_service.hpp"
#include "services/library/recent_service.hpp"
#include "services/notifications/toast_service.hpp"
#include "services/playback/playback_port.hpp"
#include "services/settings/config_service.hpp"

namespace sky {

PlayerController::PlayerController(LibraryService &library, IPlaybackPort &playback,
                                   RecentService &recent, ConfigService &config,
                                   ToastService &toasts, QObject *parent)
    : QObject(parent), m_library(library), m_playback(playback), m_recent(recent), m_config(config),
      m_toasts(toasts), m_loopTimer(new QTimer(this)) {
    qRegisterMetaType<sky::LoopMode>();
    m_loopTimer->setSingleShot(true);
    connect(m_loopTimer, &QTimer::timeout, this, [this] {
        if (!m_manualStop) {
            togglePlay();
        }
    });
    connect(&m_playback, &IPlaybackPort::stopped, this, &PlayerController::onStopped);
    connect(&m_playback, &IPlaybackPort::progress, this, &PlayerController::onProgress);
    connect(&m_library, &LibraryService::changed, this, &PlayerController::onLibraryChanged);
    connect(&m_library, &LibraryService::payloadChanged, this, [this](int index) {
        if (m_target.kind == PlaybackTarget::Kind::Local && m_target.index == index &&
            !isPlaying()) {
            selectLocalInQueue(index, false, {});
        }
    });
}

void PlayerController::setVisibleIndicesProvider(VisibleIndices provider) {
    m_visible = std::move(provider);
}

void PlayerController::setVisibleListTitleProvider(VisibleListTitle provider) {
    m_visibleTitle = std::move(provider);
}

PlayerController::CapturedQueue PlayerController::captureQueue(int selectedIndex) const {
    CapturedQueue captured;
    std::set<std::string> seen;
    if (m_visible) {
        for (const int index : m_visible()) {
            if (const SheetEntry *entry = m_library.entry(index);
                entry && seen.insert(entry->payloadFile()).second) {
                captured.keys.push_back(entry->payloadFile());
            }
        }
    }

    if (!captured.keys.empty() && m_visibleTitle) {
        captured.title = m_visibleTitle();
    }

    // The picked song anchors its own queue even if no local list was on
    // screen (startup) or a filter somehow hid the card that was clicked.
    if (const SheetEntry *entry = m_library.entry(selectedIndex);
        entry && !seen.contains(entry->payloadFile())) {
        captured.keys.insert(captured.keys.begin(), entry->payloadFile());
    }
    return captured;
}

std::vector<int> PlayerController::queueIndices() const {
    std::vector<int> indices;
    for (const std::string &key : m_queue.keys) {
        if (const int index = m_library.indexOfPayload(key); index >= 0) {
            indices.push_back(index);
        }
    }

    // Deleting the playing song makes the library fallback the target,
    // and that song may sit outside the captured queue. It anchors the
    // list at the front rather than leaving the player pointing nowhere.
    if (m_target.kind == PlaybackTarget::Kind::Local && m_library.entry(m_target.index) &&
        std::find(indices.begin(), indices.end(), m_target.index) == indices.end()) {
        indices.insert(indices.begin(), m_target.index);
    }
    return indices;
}

PlaybackQueue PlayerController::nowPlayingQueue() const {
    PlaybackQueue queue;
    if (m_target.kind == PlaybackTarget::Kind::None) {
        return queue;
    }
    const auto display = [](const std::string &value, const char *fallback) {
        return value.empty() || value == fallback ? tr(fallback) : toQString(value);
    };
    if (m_target.kind == PlaybackTarget::Kind::Remote) {
        queue.title = tr("Now playing");
        queue.songs.push_back(
            {-1, display(m_target.name, "Untitled"), display(m_target.author, "Unknown"), true});
        return queue;
    }

    queue.title = m_queue.title.isEmpty() ? tr("Now playing") : m_queue.title;
    for (const int index : queueIndices()) {
        const SheetEntry *entry = m_library.entry(index);
        queue.songs.push_back({index, display(entry->name(), "Untitled"),
                               display(entry->author(), "Unknown"), index == m_target.index});
    }
    return queue;
}

void PlayerController::restartSelection() {
    if (!m_playing) {
        return;
    }
    togglePlay();
    setPosition(0);
    m_loopTimer->start(static_cast<int>(loopDelaySeconds() * 1000));
}

void PlayerController::playQueueSong(int index) {
    if (!m_library.entry(index)) {
        return;
    }
    const bool wasPlaying = m_playing;
    // A pick inside the queue the session already owns; recapturing here
    // would let whatever tab happens to be open steal the queue back.
    selectLocalInQueue(index, true, [this, wasPlaying] {
        if (wasPlaying) {
            restartSelection();
        } else if (!m_playing) {
            togglePlay();
        }
    });
}

double PlayerController::loopDelaySeconds() const {
    const double seconds = ConfigService::safeDelayNextMs(m_config.panel()) / 1000.0;
    return seconds == 0.0 ? 0.5 : seconds;
}

void PlayerController::setPlaying(bool playing) {
    if (m_playing == playing) {
        return;
    }
    m_playing = playing;
    emit playingChanged(playing);
}

void PlayerController::setPosition(int seconds) {
    m_position = std::max(0, seconds);
    emit positionChanged(m_position);
}

void PlayerController::applyTarget(PlaybackTarget target) {
    target.totalSeconds = static_cast<int>(std::trunc(target.keyMap.lastTime() / 1000.0));
    m_target = std::move(target);
    setPosition(0);
    emit targetChanged();
}

void PlayerController::selectLocal(int index, bool trackRecentPlay, std::function<void()> then) {
    // A manual pick starts a new playback session, so the queue is
    // captured from the screen right now, at click time. It only takes
    // over if the payload actually loads.
    selectLocalInQueue(index, trackRecentPlay, std::move(then), captureQueue(index));
}

void PlayerController::selectLocalInQueue(int index, bool trackRecentPlay,
                                          std::function<void()> then,
                                          std::optional<CapturedQueue> captured) {
    const SheetEntry *entry = m_library.entry(index);
    if (!entry) {
        return;
    }
    const quint64 token = ++m_selectionToken;
    const std::string key = entry->payloadFile();
    m_library.loadPayloadAsync(index, [this, token, key, trackRecentPlay, then,
                                       captured = std::move(captured)](auto loaded) mutable {
        if (token != m_selectionToken) {
            return;
        }
        const int current = m_library.indexOfPayload(key);
        const SheetEntry *row = m_library.entry(current);
        if (!row) {
            return;
        }
        if (!loaded) {
            m_toasts.show(ToastType::Error, trUtf8("Error loading song data."));
            return;
        }
        const StoredSheet &payload = *loaded.value();
        PlaybackTarget target;
        target.kind = PlaybackTarget::Kind::Local;
        target.index = current;
        target.payloadKey = key;
        target.name = row->name();
        target.author = row->author();
        target.hasHoldNotes = row->hasHoldNotes() || payload.hasHoldNotes;
        target.keyMap = payload.keyMap;
        if (payload.hasHoldNotes && payload.playbackNotes) {
            target.notes = *payload.playbackNotes;
        }
        // The session changes only now, once the song is known to load.
        if (captured) {
            m_queue = std::move(*captured);
        }
        applyTarget(std::move(target));
        if (trackRecentPlay) {
            m_recent.add(row->name());
        }
        if (then) {
            then();
        }
    });
}

void PlayerController::setRemoteTarget(const std::string &name, const std::string &author,
                                       KeyMap keyMap, std::vector<PlaybackNote> notes) {
    ++m_selectionToken;
    m_queue = {};  // Direct Store playback owns no local queue.
    PlaybackTarget target;
    target.kind = PlaybackTarget::Kind::Remote;
    target.name = name;
    target.author = author;
    target.hasHoldNotes = !notes.empty();
    target.keyMap = std::move(keyMap);
    target.notes = std::move(notes);
    applyTarget(std::move(target));
}

void PlayerController::clearTarget() {
    ++m_selectionToken;
    m_queue = {};
    m_target = PlaybackTarget{};
    setPosition(0);
    emit targetChanged();
}

void PlayerController::togglePlay() {
    if (m_target.kind == PlaybackTarget::Kind::None) {
        return;
    }
    if (m_playing) {
        m_manualStop = true;
        m_loopTimer->stop();
    }
    const bool play = !m_playing;
    if (play) {
        m_manualStop = false;
        setPlaying(true);
        PlayRequest request;
        request.keyMap = m_target.keyMap.filteredFrom(m_position * 1000.0);
        request.notes = m_target.notes;
        request.startSec = m_position;
        m_playback.play(request);
    } else {
        setPlaying(false);
        m_playback.stop();
    }
}

void PlayerController::onStopped(bool manual) {
    m_loopTimer->stop();
    setPlaying(false);
    if (manual || m_manualStop) {
        m_manualStop = false;
        return;
    }
    setPosition(0);
    const int delayMs = static_cast<int>(loopDelaySeconds() * 1000);
    if (m_loopMode == LoopMode::All) {
        next();
        m_loopTimer->start(delayMs);
    } else if (m_loopMode == LoopMode::One) {
        m_loopTimer->start(delayMs);
    } else if (m_loopMode == LoopMode::Shuffle) {
        advanceRandom();
        m_loopTimer->start(delayMs);
    }
}

void PlayerController::onProgress(int second) {
    setPosition(second);
}

int PlayerController::neighbour(int direction) const {
    const std::vector<int> queue = queueIndices();
    if (queue.empty()) {
        return -1;
    }
    const auto it = std::find(queue.begin(), queue.end(), m_target.index);
    const int at = it == queue.end() ? 0 : static_cast<int>(it - queue.begin());
    const int size = static_cast<int>(queue.size());
    return queue[static_cast<std::size_t>((at + direction + size) % size)];
}

void PlayerController::previous() {
    if (m_target.kind != PlaybackTarget::Kind::Local) {
        return;
    }
    const int index = neighbour(-1);
    if (index < 0) {
        return;
    }
    selectLocalInQueue(index, true, [this] {
        if (!m_playing) {
            return;
        }
        togglePlay();
        setPosition(0);
        QTimer::singleShot(static_cast<int>(loopDelaySeconds() * 1000), this,
                           &PlayerController::togglePlay);
    });
}

void PlayerController::next() {
    if (m_target.kind != PlaybackTarget::Kind::Local) {
        return;
    }
    const int index = neighbour(1);
    if (index < 0) {
        return;
    }
    selectLocalInQueue(index, true, [this] { restartSelection(); });
}

int PlayerController::randomNeighbour() const {
    std::vector<int> pool;
    for (const int index : queueIndices()) {
        if (index != m_target.index) {
            pool.push_back(index);
        }
    }
    if (pool.empty()) {
        return -1;
    }
    const quint32 pick = QRandomGenerator::global()->bounded(static_cast<quint32>(pool.size()));
    return pool.at(static_cast<std::size_t>(pick));
}

void PlayerController::advanceRandom() {
    if (m_target.kind != PlaybackTarget::Kind::Local) {
        return;
    }
    const int index = randomNeighbour();
    if (index < 0) {
        return;
    }
    selectLocalInQueue(index, true, [this] { restartSelection(); });
}

void PlayerController::seek(int seconds) {
    const int wanted = std::clamp(seconds, 0, m_target.totalSeconds);
    if (!m_playing) {
        // The main window's slider only ever seeks while paused, and the
        // next play simply starts from the new position.
        setPosition(wanted);
        return;
    }

    // Seeking mid-song restarts playback at the new position after the
    // usual loop delay, the same restart next and previous already use.
    // The stop is manual, so onStopped must not advance the queue, and
    // the held notes around the new start are handled by the same
    // filtered request togglePlay builds, long-press included.
    m_manualStop = true;
    m_loopTimer->stop();
    setPlaying(false);
    m_playback.stop();
    setPosition(wanted);
    m_manualStop = false;
    m_loopTimer->start(static_cast<int>(loopDelaySeconds() * 1000));
}

void PlayerController::cycleLoopMode() {
    m_loopMode = nextLoopMode(m_loopMode);
    emit loopModeChanged(m_loopMode);
}

void PlayerController::onLibraryChanged() {
    if (m_target.kind != PlaybackTarget::Kind::Local) {
        return;
    }
    const int index = m_library.indexOfPayload(m_target.payloadKey);
    if (index >= 0) {
        m_target.index = index;
        if (const SheetEntry *row = m_library.entry(index);
            row && (row->name() != m_target.name || row->author() != m_target.author)) {
            m_target.name = row->name();
            m_target.author = row->author();
            emit targetChanged();
        }
        return;
    }
    if (m_library.size() > 0) {
        // Same fallback as before, inside the session's queue: a deletion
        // is not a manual pick, so it must not recapture the screen.
        selectLocalInQueue(std::clamp(m_target.index, 0, m_library.size() - 1), false, {});
    } else {
        clearTarget();
    }
}

}  // namespace sky
