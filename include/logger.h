// Minimal leveled logger: console + optional rotating file sink.
#pragma once

#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>

enum class LogLevel { kDebug = 0, kInfo, kWarn, kError };

class Logger {
public:
    static Logger& instance();

    void set_level(LogLevel level) { level_ = level; }
    bool open_file(const std::string& path);

    void debug(const char* fmt, ...);
    void info(const char* fmt, ...);
    void warn(const char* fmt, ...);
    void error(const char* fmt, ...);

private:
    void write(LogLevel level, const char* fmt, va_list ap);
    static const char* name(LogLevel level);

    std::mutex mu_;
    std::FILE* fp_ = nullptr;
    LogLevel level_ = LogLevel::kInfo;
};
