#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace sky {

inline constexpr std::size_t kKeptLogFiles = 10;
inline constexpr const char *kLegacyLogName = "skyautopiano.log";

struct LogStamp {
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
};

inline std::string sessionLogName(const LogStamp &stamp, std::uint32_t processId, int part = 1)
{
    char text[48] = {};
    std::snprintf(text, sizeof(text), "%04d-%02d-%02dT%02d-%02d-%02d_%u", stamp.year, stamp.month, stamp.day,
                  stamp.hour, stamp.minute, stamp.second, static_cast<unsigned>(processId));
    std::string name(text);
    if (part > 1) {
        name += "-" + std::to_string(part);
    }
    return name + ".log";
}

inline bool allDigits(const std::string &text)
{
    return !text.empty() &&
           std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

inline bool isSessionLogName(const std::string &name)
{
    if (name.size() < 25 || name.compare(name.size() - 4, 4, ".log") != 0) {
        return false;
    }
    const auto digitsAt = [&name](std::size_t from, std::size_t count) {
        return allDigits(name.substr(from, count));
    };
    return digitsAt(0, 4) && name[4] == '-' && digitsAt(5, 2) && name[7] == '-' && digitsAt(8, 2) &&
           name[10] == 'T' && digitsAt(11, 2) && name[13] == '-' && digitsAt(14, 2) && name[16] == '-' &&
           digitsAt(17, 2) && name[19] == '_';
}

inline bool isSessionLogFor(const std::string &name, std::uint32_t processId)
{
    if (!isSessionLogName(name)) {
        return false;
    }
    const std::string rest = name.substr(20, name.size() - 24);
    const std::string id = std::to_string(processId);
    if (rest == id) {
        return true;
    }
    return rest.size() > id.size() + 1 && rest.compare(0, id.size(), id) == 0 && rest[id.size()] == '-' &&
           allDigits(rest.substr(id.size() + 1));
}

inline bool isAppLogName(const std::string &name)
{
    return isSessionLogName(name) || name.rfind(kLegacyLogName, 0) == 0;
}

inline std::vector<std::filesystem::path> appLogFiles(const std::filesystem::path &folder)
{
    std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> found;
    std::error_code error;
    for (const auto &entry : std::filesystem::directory_iterator(folder, error)) {
        if (!entry.is_regular_file(error) || !isAppLogName(entry.path().filename().string())) {
            continue;
        }
        found.emplace_back(entry.last_write_time(error), entry.path());
    }
    std::sort(found.begin(), found.end(), [](const auto &a, const auto &b) {
        return a.first != b.first ? a.first > b.first : a.second.filename() > b.second.filename();
    });
    std::vector<std::filesystem::path> files;
    files.reserve(found.size());
    for (auto &item : found) {
        files.push_back(std::move(item.second));
    }
    return files;
}

inline std::optional<std::filesystem::path> findSessionLog(const std::filesystem::path &folder,
                                                           std::uint32_t processId)
{
    for (const std::filesystem::path &file : appLogFiles(folder)) {
        if (isSessionLogFor(file.filename().string(), processId)) {
            return file;
        }
    }
    std::error_code error;
    const std::filesystem::path legacy = folder / kLegacyLogName;
    if (std::filesystem::exists(legacy, error)) {
        return legacy;
    }
    return std::nullopt;
}

inline void pruneLogFiles(const std::filesystem::path &folder, std::size_t keep,
                          const std::filesystem::path &current = {})
{
    std::size_t kept = 0;
    std::error_code error;
    for (const std::filesystem::path &file : appLogFiles(folder)) {
        if (file == current || kept < keep) {
            ++kept;
            continue;
        }
        std::filesystem::remove(file, error);
    }
}

}  // namespace sky
