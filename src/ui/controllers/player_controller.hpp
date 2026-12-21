#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <QObject>
#include <QString>

#include "model/key_map.hpp"
#include "model/loop_mode.hpp"
#include "model/note.hpp"

class QTimer;

namespace sky {

class ConfigService;
class IPlaybackPort;
class LibraryService;
class RecentService;
class ToastService;

struct PlaybackTarget {
    enum class Kind { None, Local, Remote };

    Kind kind = Kind::None;
    int index = -1;
    std::string payloadKey;
    std::string name;
    std::string author;
    std::string coverUrl;
    bool hasHoldNotes = false;
    KeyMap keyMap;
    std::vector<PlaybackNote> notes;
    int totalSeconds = 0;
};

struct PlaybackQueueSong {
    int index = -1;  // Library index, or -1 for a direct Store song.
    QString title;
    QString author;
    bool current = false;
};

// The list previous/next actually step through, titled by the view that
// supplied it. A direct Store song (or a local song while no local list is
// showing) has no queue to step through, so it appears on its own.
struct PlaybackQueue {
    QString title;
    std::vector<PlaybackQueueSong> songs;
};

class PlayerController final : public QObject {
    Q_OBJECT

public:
    using VisibleIndices = std::function<std::vector<int>()>;
    using VisibleListTitle = std::function<QString()>;

    PlayerController(LibraryService &library, IPlaybackPort &playback, RecentService &recent,
                     ConfigService &config, ToastService &toasts, QObject *parent = nullptr);

    void setVisibleIndicesProvider(VisibleIndices provider);
    void setVisibleListTitleProvider(VisibleListTitle provider);

    void selectLocal(int index, bool trackRecentPlay, std::function<void()> then = {});
    void setRemoteTarget(const std::string &name, const std::string &author,
                         const std::string &coverUrl, KeyMap keyMap,
                         std::vector<PlaybackNote> notes);
    void togglePlay();
    void previous();
    void next();
    // Plays a song picked from nowPlayingQueue(), through the same
    // select-then-restart path next/previous use. A paused player starts
    // playing the pick; a playing one honours the usual loop delay.
    void playQueueSong(int index);
    PlaybackQueue nowPlayingQueue() const;
    void seek(int seconds);
    void cycleLoopMode();
    void clearTarget();

    const PlaybackTarget &target() const { return m_target; }
    bool isPlaying() const { return m_playing; }
    int position() const { return m_position; }
    LoopMode loopMode() const { return m_loopMode; }

signals:
    void targetChanged();
    void playingChanged(bool playing);
    void positionChanged(int seconds);
    void loopModeChanged(sky::LoopMode mode);

private:
    void onStopped(bool manual);
    void onProgress(int second);
    void onLibraryChanged();
    void setPlaying(bool playing);
    void setPosition(int seconds);
    void applyTarget(PlaybackTarget target);
    int neighbour(int direction) const;
    int randomNeighbour() const;
    void advanceRandom();
    void restartSelection();
    double loopDelaySeconds() const;

    LibraryService &m_library;
    IPlaybackPort &m_playback;
    RecentService &m_recent;
    ConfigService &m_config;
    ToastService &m_toasts;
    VisibleIndices m_visible;
    VisibleListTitle m_visibleTitle;
    PlaybackTarget m_target;
    QTimer *m_loopTimer;
    bool m_playing = false;
    bool m_manualStop = false;
    int m_position = 0;
    LoopMode m_loopMode = LoopMode::Off;
    quint64 m_selectionToken = 0;
};

}  // namespace sky
