#include "app/instrument_watcher.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <chrono>

#include <QMetaObject>

#include "skyinput/window_info.hpp"

namespace sky {

namespace {

constexpr auto kScanInterval = std::chrono::milliseconds(100);
constexpr int kCaptureHeight = 540;
constexpr int kConfirmScans = 2;

InstrumentView captureAndScan() {
    const auto sky = reinterpret_cast<HWND>(skyinput::findWindow(L"Sky"));
    const HWND foreground = GetForegroundWindow();
    if (!sky || IsIconic(sky) ||
        (foreground != sky && GetAncestor(foreground, GA_ROOTOWNER) != sky)) {
        return InstrumentView::Unknown;
    }
    RECT client{};
    POINT origin{0, 0};
    if (!GetClientRect(sky, &client) || !ClientToScreen(sky, &origin)) {
        return InstrumentView::Unknown;
    }
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    if (width <= 0 || height <= 0) {
        return InstrumentView::Unknown;
    }
    const int outHeight = std::min(height, kCaptureHeight);
    const int outWidth = std::max(1, MulDiv(width, outHeight, height));

    HDC screen = GetDC(nullptr);
    if (!screen) {
        return InstrumentView::Unknown;
    }
    HDC memory = CreateCompatibleDC(screen);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = outWidth;
    info.bmiHeader.biHeight = -outHeight;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HBITMAP bitmap =
        memory ? CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    InstrumentView view = InstrumentView::Unknown;
    if (bitmap && bits) {
        HGDIOBJ previous = SelectObject(memory, bitmap);
        SetStretchBltMode(memory, HALFTONE);
        SetBrushOrgEx(memory, 0, 0, nullptr);
        if (StretchBlt(memory, 0, 0, outWidth, outHeight, screen, origin.x, origin.y, width, height,
                       SRCCOPY)) {
            GdiFlush();
            view = scanInstrument(
                       {outWidth, outHeight, outWidth * 4, static_cast<const std::uint8_t *>(bits)})
                       .view;
        }
        SelectObject(memory, previous);
    }
    if (bitmap) {
        DeleteObject(bitmap);
    }
    if (memory) {
        DeleteDC(memory);
    }
    ReleaseDC(nullptr, screen);
    return view;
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

void InstrumentWatcher::run() {
    std::unique_lock lock(m_mutex);
    while (!m_quit) {
        if (!m_active) {
            m_wake.wait(lock, [this] { return m_quit || m_active; });
            continue;
        }
        const std::uint64_t generation = m_generation;
        lock.unlock();
        const InstrumentView view = captureAndScan();
        QMetaObject::invokeMethod(
            this, [this, generation, view] { onScan(generation, view); }, Qt::QueuedConnection);
        lock.lock();
        m_wake.wait_for(lock, kScanInterval,
                        [this, generation] { return m_quit || m_generation != generation; });
    }
}

void InstrumentWatcher::onScan(std::uint64_t generation, InstrumentView view) {
    {
        const std::lock_guard lock(m_mutex);
        if (!m_active || generation != m_generation) {
            return;
        }
    }
    const State next = view == InstrumentView::Hidden ? State::Hidden : State::Shown;
    if (m_state == State::Checking) {
        m_state = next;
        m_streak = 0;
        emit stateChanged();
        return;
    }
    if (next == m_state) {
        m_streak = 0;
        return;
    }
    if (++m_streak < kConfirmScans) {
        return;
    }
    m_state = next;
    m_streak = 0;
    emit stateChanged();
}

}  // namespace sky
