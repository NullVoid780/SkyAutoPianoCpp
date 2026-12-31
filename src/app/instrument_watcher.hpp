#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

#include <QObject>

#include "services/playback/instrument_detector.hpp"

namespace sky {

class InstrumentWatcher final : public QObject {
    Q_OBJECT

public:
    enum class State { Checking, Shown, Hidden };

    struct ScanReport {
        InstrumentScan scan;
        const char *source = "none";
        bool windowFound = false;
        int windowWidth = 0;
        int windowHeight = 0;
        int captureWidth = 0;
        int captureHeight = 0;
    };

    explicit InstrumentWatcher(QObject *parent = nullptr);
    ~InstrumentWatcher() override;

    static ScanReport probeOnce();

    void setActive(bool active);
    bool isActive() const { return m_active; }
    State state() const { return m_state; }

signals:
    void stateChanged();

private:
    void run();
    void onScan(std::uint64_t generation, const ScanReport &report);

    std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_active = false;
    bool m_quit = false;
    std::uint64_t m_generation = 0;
    State m_state = State::Checking;
    int m_streak = 0;
    std::thread m_worker;
};

}  // namespace sky
