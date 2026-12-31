#include "app/instrument_watcher.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#ifndef PW_CLIENTONLY
#define PW_CLIENTONLY 0x00000001
#endif
#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>

#include <QMetaObject>

#include "core/logger.hpp"
#include "skyinput/window_info.hpp"

namespace sky {

namespace {

constexpr auto kScanInterval = std::chrono::milliseconds(100);
constexpr int kCaptureHeight = 540;
constexpr int kConfirmScans = 2;
constexpr int kMaxWindowDim = 8192;

const char *viewName(InstrumentView view) {
    switch (view) {
    case InstrumentView::Shown:
        return "shown";
    case InstrumentView::Hidden:
        return "hidden";
    case InstrumentView::Unknown:
        return "unknown";
    }
    return "unknown";
}

struct DibBuffer {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
    void *bits = nullptr;
    int width = 0;
    int height = 0;

    ~DibBuffer() { release(); }

    void release() {
        if (dc && previous) {
            SelectObject(dc, previous);
            previous = nullptr;
        }
        if (bitmap) {
            DeleteObject(bitmap);
            bitmap = nullptr;
        }
        if (dc) {
            DeleteDC(dc);
            dc = nullptr;
        }
        bits = nullptr;
        width = 0;
        height = 0;
    }

    bool ensure(HDC reference, int w, int h) {
        if (w <= 0 || h <= 0 || w > kMaxWindowDim || h > kMaxWindowDim) {
            return false;
        }
        if (dc && bitmap && bits && width == w && height == h) {
            return true;
        }
        release();
        dc = CreateCompatibleDC(reference);
        if (!dc) {
            return false;
        }
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = w;
        info.bmiHeader.biHeight = -h;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        bitmap = CreateDIBSection(reference, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bitmap || !bits) {
            release();
            return false;
        }
        previous = SelectObject(dc, bitmap);
        width = w;
        height = h;
        return true;
    }
};

struct CaptureCache {
    DibBuffer native;
    DibBuffer scaled;

    void release() {
        native.release();
        scaled.release();
    }
};

InstrumentScan scanScaled(const DibBuffer &scaled) {
    GdiFlush();
    return scanInstrument({scaled.width, scaled.height, scaled.width * 4,
                           static_cast<const std::uint8_t *>(scaled.bits)});
}

}  // namespace

InstrumentWatcher::InstrumentWatcher(QObject *parent) : QObject(parent) {
    m_worker = std::thread([this] { run(); });
}

InstrumentWatcher::~InstrumentWatcher() {
    {
        const std::lock_guard lock(m_mutex);
        m_quit = true;
    }
    m_wake.notify_all();
    if (m_worker.joinable()) {
        m_worker.join();
    }
}

void InstrumentWatcher::setActive(bool active) {
    if (active == m_active) {
        return;
    }
    {
        const std::lock_guard lock(m_mutex);
        m_active = active;
        ++m_generation;
    }
    m_state = State::Checking;
    m_streak = 0;
    m_wake.notify_all();
}

InstrumentWatcher::ScanReport InstrumentWatcher::probeOnce() {
    ScanReport report;
    CaptureCache cache;
    const auto sky = reinterpret_cast<HWND>(skyinput::findWindow(L"Sky"));
    if (!sky || IsIconic(sky)) {
        return report;
    }
    report.windowFound = true;
    RECT client{};
    POINT origin{0, 0};
    if (!GetClientRect(sky, &client) || !ClientToScreen(sky, &origin)) {
        return report;
    }
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    report.windowWidth = width;
    report.windowHeight = height;
    if (width <= 0 || height <= 0 || width > kMaxWindowDim || height > kMaxWindowDim) {
        return report;
    }
    const int outHeight = std::min(height, kCaptureHeight);
    const int outWidth = std::max(1, MulDiv(width, outHeight, height));
    report.captureWidth = outWidth;
    report.captureHeight = outHeight;

    HDC screen = GetDC(nullptr);
    if (screen && cache.scaled.ensure(screen, outWidth, outHeight)) {
        SetStretchBltMode(cache.scaled.dc, HALFTONE);
        SetBrushOrgEx(cache.scaled.dc, 0, 0, nullptr);
        if (cache.native.ensure(screen, width, height) &&
            PrintWindow(sky, cache.native.dc, PW_CLIENTONLY | PW_RENDERFULLCONTENT) &&
            StretchBlt(cache.scaled.dc, 0, 0, outWidth, outHeight, cache.native.dc, 0, 0, width,
                       height, SRCCOPY)) {
            report.scan = scanScaled(cache.scaled);
            report.source = "window";
        }
        const HWND foreground = GetForegroundWindow();
        const bool inFront = foreground == sky || GetAncestor(foreground, GA_ROOTOWNER) == sky;
        if (inFront && report.scan.view == InstrumentView::Unknown &&
            StretchBlt(cache.scaled.dc, 0, 0, outWidth, outHeight, screen, origin.x, origin.y,
                       width, height, SRCCOPY)) {
            report.scan = scanScaled(cache.scaled);
            report.source = "screen";
        }
    }
    if (screen) {
        ReleaseDC(nullptr, screen);
    }
    cache.release();
    return report;
}

void InstrumentWatcher::run() {
    CaptureCache cache;
    std::unique_lock lock(m_mutex);
    while (!m_quit) {
        if (!m_active) {
            lock.unlock();
            cache.release();
            lock.lock();
            m_wake.wait(lock, [this] { return m_quit || m_active; });
            continue;
        }
        const std::uint64_t generation = m_generation;
        lock.unlock();

        ScanReport report;
        const auto sky = reinterpret_cast<HWND>(skyinput::findWindow(L"Sky"));
        const HWND foreground = GetForegroundWindow();
        if (sky && !IsIconic(sky) &&
            (foreground == sky || GetAncestor(foreground, GA_ROOTOWNER) == sky)) {
            RECT client{};
            POINT origin{0, 0};
            if (GetClientRect(sky, &client) && ClientToScreen(sky, &origin)) {
                const int width = client.right - client.left;
                const int height = client.bottom - client.top;
                report.windowWidth = width;
                report.windowHeight = height;
                if (width > 0 && height > 0 && width <= kMaxWindowDim && height <= kMaxWindowDim) {
                    const int outHeight = std::min(height, kCaptureHeight);
                    const int outWidth = std::max(1, MulDiv(width, outHeight, height));
                    report.captureWidth = outWidth;
                    report.captureHeight = outHeight;

                    HDC screen = GetDC(nullptr);
                    if (screen && cache.scaled.ensure(screen, outWidth, outHeight)) {
                        SetStretchBltMode(cache.scaled.dc, HALFTONE);
                        SetBrushOrgEx(cache.scaled.dc, 0, 0, nullptr);

                        // Prefer DWM client capture so overlays on top of Sky don't interfere.
                        if (cache.native.ensure(screen, width, height) &&
                            PrintWindow(sky, cache.native.dc,
                                        PW_CLIENTONLY | PW_RENDERFULLCONTENT) &&
                            StretchBlt(cache.scaled.dc, 0, 0, outWidth, outHeight, cache.native.dc,
                                       0, 0, width, height, SRCCOPY)) {
                            report.scan = scanScaled(cache.scaled);
                            report.source = "window";
                        }

                        // Fall back to desktop readback when PrintWindow fails or returns a blank
                        // frame (for example in exclusive fullscreen or certain GPU drivers).
                        if (report.scan.view == InstrumentView::Unknown &&
                            StretchBlt(cache.scaled.dc, 0, 0, outWidth, outHeight, screen, origin.x,
                                       origin.y, width, height, SRCCOPY)) {
                            report.scan = scanScaled(cache.scaled);
                            report.source = "screen";
                        }
                    }
                    if (screen) {
                        ReleaseDC(nullptr, screen);
                    }
                }
            }
        }

        QMetaObject::invokeMethod(
            this, [this, generation, report] { onScan(generation, report); }, Qt::QueuedConnection);
        lock.lock();
        m_wake.wait_for(lock, kScanInterval,
                        [this, generation] { return m_quit || m_generation != generation; });
    }
    lock.unlock();
    cache.release();
}

void InstrumentWatcher::onScan(std::uint64_t generation, const ScanReport &report) {
    {
        const std::lock_guard lock(m_mutex);
        if (!m_active || generation != m_generation) {
            return;
        }
    }
    // Fail-closed: only allow playback when the instrument is positively detected.
    const State next = report.scan.view == InstrumentView::Shown ? State::Shown : State::Hidden;
    const bool logState = m_state == State::Checking || next != m_state;
    if (m_state == State::Checking) {
        m_state = next;
        m_streak = 0;
    } else if (next == m_state) {
        m_streak = 0;
        return;
    } else if (++m_streak < kConfirmScans) {
        return;
    } else {
        m_state = next;
        m_streak = 0;
    }

    if (logState) {
        char line[256]{};
        std::snprintf(line, sizeof(line),
                      "instrument scan=%s src=%s keys=%d/%d need=%d win=%dx%d cap=%dx%d "
                      "step=%.3f cx=%.3f top=%.3f",
                      viewName(report.scan.view), report.source, report.scan.keysFound,
                      report.scan.keysExpected, report.scan.keysNeeded, report.windowWidth,
                      report.windowHeight, report.captureWidth, report.captureHeight,
                      report.scan.stepRatio, report.scan.centerX, report.scan.topRowY);
        Logger::info("playback", line);
    }
    emit stateChanged();
}

}  // namespace sky
