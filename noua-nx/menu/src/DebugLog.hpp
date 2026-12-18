#pragma once
#include <string>
#include <vector>
#include <mutex>
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <comun/log_utils.hpp>
#include <switch.h>
#include <comun/file_log.hpp>

class DebugLog {
public:
    static constexpr int MAX_LINES = 30;
    static constexpr const char* LOG_DIR  = "sdmc:/config/noua-nx";
    static constexpr const char* LOG_BASE_NAME = "log";
    static constexpr const char* LOG_EXTENSION = ".txt";
    static constexpr const char* LOG_FILE = "sdmc:/config/noua-nx/menu.log";
    static constexpr size_t MAX_LOG_FILES = 5;
    static constexpr size_t MAX_ARCHIVED_LOGS = MAX_LOG_FILES - 1;

    static void openFileLog() {
        auto& self = instance();
        std::lock_guard<std::mutex> lk(self.m_mutex);

        closeCurrentFile(self);
        return;
    }

    static void closeFileLog() {
        auto& self = instance();
        std::lock_guard<std::mutex> lk(self.m_mutex);
        closeCurrentFile(self);
    }

    static void log(const char* fmt, ...) {
        char buf[512];
        va_list args;
        va_start(args, fmt);
        vsnprintf(buf, sizeof(buf), fmt, args);
        va_end(args);

        char timestamp[32];
        comun::log_detail::format_line_timestamp(timestamp, sizeof(timestamp));
        std::string line = std::string("[") + timestamp + "] " + buf;

        auto& self = instance();
        std::lock_guard<std::mutex> lk(self.m_mutex);

        self.m_lines.push_back(line);
        if ((int)self.m_lines.size() > MAX_LINES)
            self.m_lines.erase(self.m_lines.begin());

        comun::FileLog::log("%s", buf);
    }


    static void logMemory(const char* tag) {
        u64 total = 0, used = 0;
        svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
        svcGetInfo(&used,  InfoType_UsedMemorySize,  CUR_PROCESS_HANDLE, 0);
        log("[mem] %-22s total=%luK used=%luK free=%ldK", tag,
            (unsigned long)(total >> 10), (unsigned long)(used >> 10),
            (long)(((s64)total - (s64)used) >> 10));
        fsdevCommitDevice("sdmc");
    }

    static std::vector<std::string> lines() {
        auto& self = instance();
        std::lock_guard<std::mutex> lk(self.m_mutex);
        return self.m_lines;
    }

private:
    static DebugLog& instance() {
        static DebugLog s;
        return s;
    }

    static void closeCurrentFile(DebugLog& self) {
        if (!self.m_sink.is_open())
            return;

        char timestamp[32];
        comun::log_detail::format_line_timestamp(timestamp, sizeof(timestamp));
        self.m_sink.append(std::string("[") + timestamp + "] === noua-nx log end ===");
        self.m_sink.close();
    }

    std::mutex m_mutex;
    std::vector<std::string> m_lines;
    comun::log_detail::buffered_sink m_sink;
};
