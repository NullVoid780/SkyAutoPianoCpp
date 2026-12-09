#include "core/logger.hpp"

#include <windows.h>

#include <QString>
#include <QtGlobal>

#include <algorithm>
#include <array>
#include <atomic>
#include <fstream>
#include <mutex>
#include <string>

#include "core/log_files.hpp"
#include "core/string_utils.hpp"
#include "core/time_utils.hpp"

namespace sky {

namespace {

constexpr std::uintmax_t kMaxFileBytes = 1024 * 1024;
constexpr std::array<std::string_view, 7> kBreadcrumbCategories = {"app", "playback", "shortcut", "http",
                                                                    "config", "update", "editor"};

std::atomic<Logger::BreadcrumbSink> &breadcrumbSink()
{
    static std::atomic<Logger::BreadcrumbSink> sink{nullptr};
    return sink;
}

bool isBreadcrumbCategory(std::string_view category)
{
    return std::find(kBreadcrumbCategories.begin(), kBreadcrumbCategories.end(), category) !=
           kBreadcrumbCategories.end();
}
struct LoggerState {
    std::mutex mutex;
    std::filesystem::path folder;
    std::filesystem::path path;
    LogStamp stamp;
    std::uint32_t processId = 0;
    int part = 1;
    std::size_t kept = kKeptLogFiles;
    std::ofstream stream;
    std::uintmax_t written = 0;
};

LoggerState &state()
{
    static LoggerState instance;
    return instance;
}

std::string_view levelName(LogLevel level)
{
    switch (level) {
    case LogLevel::Debug:
        return "DEBUG";
    case LogLevel::Info:
        return "INFO";
    case LogLevel::Warning:
        return "WARN";
    case LogLevel::Error:
        return "ERROR";
    }
    return "INFO";
}

void openPartLocked(LoggerState &s)
{
    s.path = s.folder / sessionLogName(s.stamp, s.processId, s.part);
    s.stream.open(s.path, std::ios::binary | std::ios::app);
    std::error_code ec;
    s.written = std::filesystem::exists(s.path, ec) ? std::filesystem::file_size(s.path, ec) : 0;
    pruneLogFiles(s.folder, s.kept, s.path);
}

void rotateLocked(LoggerState &s)
{
    s.stream.close();
    ++s.part;
    openPartLocked(s);
}

void qtMessageHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    LogLevel level = LogLevel::Info;
    switch (type) {
    case QtDebugMsg:
        level = LogLevel::Debug;
        break;
    case QtInfoMsg:
        level = LogLevel::Info;
        break;
    case QtWarningMsg:
        level = LogLevel::Warning;
        break;
    case QtCriticalMsg:
    case QtFatalMsg:
        level = LogLevel::Error;
        break;
    }
    const std::string category = context.category ? context.category : "qt";
    Logger::write(level, category, fromQString(message));
}

}  // namespace

void Logger::init(const std::filesystem::path &folder)
{
    LoggerState &s = state();
    std::lock_guard lock(s.mutex);
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    if (s.stream.is_open()) {
        s.stream.close();
    }
    SYSTEMTIME now{};
    GetLocalTime(&now);
    s.folder = folder;
    s.stamp = LogStamp{now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond};
    s.processId = GetCurrentProcessId();
    s.part = 1;
    openPartLocked(s);
}

void Logger::setKeptFiles(std::size_t count)
{
    LoggerState &s = state();
    std::lock_guard lock(s.mutex);
    s.kept = std::max<std::size_t>(1, count);
    if (!s.folder.empty()) {
        pruneLogFiles(s.folder, s.kept, s.path);
    }
}

std::filesystem::path Logger::currentFile()
{
    LoggerState &s = state();
    std::lock_guard lock(s.mutex);
    return s.path;
}

void Logger::installQtMessageHandler()
{
    qInstallMessageHandler(qtMessageHandler);
}

void Logger::shutdown()
{
    LoggerState &s = state();
    std::lock_guard lock(s.mutex);
    s.stream.flush();
    s.stream.close();
}

void Logger::setBreadcrumbSink(BreadcrumbSink sink)
{
    breadcrumbSink().store(sink);
}

void Logger::write(LogLevel level, std::string_view category, std::string_view message)
{
    if (level != LogLevel::Debug && isBreadcrumbCategory(category)) {
        if (BreadcrumbSink sink = breadcrumbSink().load()) {
            const std::string categoryText(category);
            const std::string messageText(message);
            sink(categoryText.c_str(), messageText.c_str());
        }
    }
    std::string line = isoTimestampUtc();
    line += " [";
    line += levelName(level);
    line += "] ";
    line += category;
    line += ": ";
    line += message;
    line += "\n";

    OutputDebugStringW(toWide(line).c_str());

    LoggerState &s = state();
    std::lock_guard lock(s.mutex);
    if (!s.stream.is_open()) {
        return;
    }
    if (s.written + line.size() > kMaxFileBytes) {
        rotateLocked(s);
    }
    s.stream.write(line.data(), static_cast<std::streamsize>(line.size()));
    s.stream.flush();
    s.written += line.size();
}

void Logger::debug(std::string_view category, std::string_view message)
{
    write(LogLevel::Debug, category, message);
}

void Logger::info(std::string_view category, std::string_view message)
{
    write(LogLevel::Info, category, message);
}

void Logger::warning(std::string_view category, std::string_view message)
{
    write(LogLevel::Warning, category, message);
}

void Logger::error(std::string_view category, std::string_view message)
{
    write(LogLevel::Error, category, message);
}

}  // namespace sky
