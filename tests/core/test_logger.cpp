#include <catch2/catch_test_macros.hpp>

#include <windows.h>

#include <miniz.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "core/log_files.hpp"
#include "core/logger.hpp"
#include "crash/crash_archive.hpp"
#include "crash/pending_reports.hpp"
#include "qt_test_support.hpp"

using namespace sky;

namespace {

std::string readAll(const std::filesystem::path &file) {
    std::ifstream input(file, std::ios::binary);
    std::ostringstream text;
    text << input.rdbuf();
    return text.str();
}

std::filesystem::path touch(const std::filesystem::path &folder, const std::string &name,
                            int ageMinutes, const std::string &text = "line\n") {
    std::filesystem::create_directories(folder);
    const std::filesystem::path file = folder / name;
    std::ofstream(file, std::ios::binary) << text;
    std::filesystem::last_write_time(file, std::filesystem::file_time_type::clock::now() -
                                               std::chrono::minutes(ageMinutes));
    return file;
}

std::string session(int minute, std::uint32_t processId, int part = 1) {
    return sessionLogName(LogStamp{2026, 11, 30, 16, minute, 42}, processId, part);
}

std::string zipEntry(const std::filesystem::path &archive, const char *name) {
    mz_zip_archive zip{};
    std::string text;
    if (mz_zip_reader_init_file(&zip, archive.string().c_str(), 0)) {
        size_t size = 0;
        if (void *data = mz_zip_reader_extract_file_to_heap(&zip, name, &size, 0)) {
            text.assign(static_cast<const char *>(data), size);
            mz_free(data);
        }
        mz_zip_reader_end(&zip);
    }
    return text;
}

}  // namespace

TEST_CASE("session log names carry the start time and the process id") {
    CHECK(sessionLogName(LogStamp{2026, 11, 30, 16, 2, 42}, 3945) ==
          "2026-11-30T16-02-42_3945.log");
    CHECK(sessionLogName(LogStamp{2026, 1, 5, 7, 8, 9}, 12, 2) == "2026-01-05T07-08-09_12-2.log");
    CHECK(isSessionLogName("2026-11-30T16-02-42_3945.log"));
    CHECK(isSessionLogFor("2026-11-30T16-02-42_3945.log", 3945));
    CHECK(isSessionLogFor("2026-11-30T16-02-42_3945-3.log", 3945));
    CHECK_FALSE(isSessionLogFor("2026-11-30T16-02-42_39450.log", 3945));
    CHECK_FALSE(isSessionLogFor("2026-11-30T16-02-42_945.log", 3945));
    CHECK_FALSE(isSessionLogName("notes.log"));
    CHECK_FALSE(isSessionLogName(kLegacyLogName));
    CHECK(isAppLogName("skyautopiano.log.2"));
}

TEST_CASE("only the newest ten log files are kept and other files are left alone") {
    TempDir dir;
    const std::filesystem::path logs = dir.path() / "logs";
    touch(logs, "skyautopiano.log.1", 200);
    touch(logs, "skyautopiano.log", 190);
    for (int run = 1; run <= 12; ++run) {
        touch(logs, session(run, 1000 + run), 100 - run);
    }
    touch(logs, "notes.txt", 500);

    pruneLogFiles(logs, kKeptLogFiles, logs / session(12, 1012));

    const auto files = appLogFiles(logs);
    REQUIRE(files.size() == kKeptLogFiles);
    CHECK(files.front().filename() == session(12, 1012));
    CHECK(files.back().filename() == session(3, 1003));
    CHECK_FALSE(std::filesystem::exists(logs / session(2, 1002)));
    CHECK_FALSE(std::filesystem::exists(logs / "skyautopiano.log"));
    CHECK(std::filesystem::exists(logs / "notes.txt"));

    pruneLogFiles(logs, 1, logs / session(3, 1003));
    CHECK(std::filesystem::exists(logs / session(3, 1003)));
    CHECK(std::filesystem::exists(logs / session(12, 1012)));
    CHECK(appLogFiles(logs).size() == 2);
}

TEST_CASE("the crash reporter finds the log of the session that crashed") {
    TempDir dir;
    const std::filesystem::path logs = dir.path() / "logs";
    touch(logs, session(1, 100), 30);
    touch(logs, session(1, 100, 2), 20);
    touch(logs, session(2, 200), 10);

    CHECK(findSessionLog(logs, 100) == logs / session(1, 100, 2));
    CHECK(findSessionLog(logs, 200) == logs / session(2, 200));
    CHECK_FALSE(findSessionLog(logs, 300));
    touch(logs, kLegacyLogName, 40);
    CHECK(findSessionLog(logs, 300) == logs / kLegacyLogName);
}

TEST_CASE("a crash archive carries the crashed session's log and its name") {
    TempDir dir;
    const std::filesystem::path logs = dir.path() / "logs";
    touch(logs, session(1, 4242), 5, "crashed session line\n");
    touch(logs, session(2, 7777), 1, "other session line\n");
    const std::filesystem::path archive = dir.path() / "report.sapcr";
    CrashArchiveInput input{"test-crash", nlohmann::ordered_json::object(), std::nullopt,
                            dir.path(), 4242};
    REQUIRE(writeCrashArchive(archive, input));

    CHECK(zipEntry(archive, "log.txt").find("crashed session line") != std::string::npos);
    const auto manifest = nlohmann::ordered_json::parse(zipEntry(archive, "report.json"));
    CHECK(manifest["logFile"] == session(1, 4242));
}

TEST_CASE("the logger writes each launch to its own session file") {
    TempDir dir;
    const std::filesystem::path logs = dir.path() / "logs";
    Logger::init(logs);
    const std::filesystem::path first = Logger::currentFile();
    CHECK(first.parent_path() == logs);
    CHECK(isSessionLogFor(first.filename().string(), GetCurrentProcessId()));
    Logger::info("test", "hello from this session");

    const std::string line(1023, 'x');
    for (int i = 0; i < 1100; ++i) {
        Logger::info("test", line);
    }
    const std::filesystem::path second = Logger::currentFile();
    Logger::shutdown();

    CHECK(second != first);
    CHECK(second.filename().string().find("-2.log") != std::string::npos);
    CHECK(isSessionLogFor(second.filename().string(), GetCurrentProcessId()));
    CHECK(readAll(first).find("hello from this session") != std::string::npos);
    CHECK(std::filesystem::file_size(first) <= 1024 * 1024);
}

TEST_CASE("changing how many log files to keep cleans up straight away") {
    TempDir dir;
    const std::filesystem::path logs = dir.path() / "logs";
    for (int run = 1; run <= 8; ++run) {
        touch(logs, session(run, 2000 + run), 100 - run);
    }
    Logger::init(logs);
    const std::filesystem::path current = Logger::currentFile();
    CHECK(appLogFiles(logs).size() == 9);
    Logger::setKeptFiles(3);
    Logger::shutdown();
    const auto files = appLogFiles(logs);
    REQUIRE(files.size() == 3);
    CHECK(std::find(files.begin(), files.end(), current) != files.end());
    Logger::setKeptFiles(kKeptLogFiles);
}

TEST_CASE("the crash reporter reads how many reports to keep from the settings") {
    TempDir dir;
    CHECK(keptCrashReports(dir.path()) == kKeptCrashReports);
    std::filesystem::create_directories(dir.path() / "config");
    const auto write = [&](const std::string &text) {
        std::ofstream(dir.path() / "config" / "config.json", std::ios::binary) << text;
    };
    write(R"({"advanced": {"keepCrashReports": 20}})");
    CHECK(keptCrashReports(dir.path()) == 20);
    write(R"({"advanced": {"keepCrashReports": 9000}})");
    CHECK(keptCrashReports(dir.path()) == 100);
    write(R"({"advanced": {"keepCrashReports": "many"}})");
    CHECK(keptCrashReports(dir.path()) == kKeptCrashReports);
    write("not json");
    CHECK(keptCrashReports(dir.path()) == kKeptCrashReports);
}
