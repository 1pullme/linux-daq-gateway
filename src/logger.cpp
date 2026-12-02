#include "logger.h"

#include <chrono>
#include <cstdarg>
#include <ctime>

namespace {
const char* short_name(LogLevel level) {
    switch (level) {
        case LogLevel::kDebug: return "DBG";
        case LogLevel::kInfo:  return "INF";
        case LogLevel::kWarn:  return "WRN";
        case LogLevel::kError: return "ERR";
    }
    return "???";
}

void timestamp(char* out, size_t n) {
    using namespace std::chrono;
    auto now = system_clock::now();
    auto ms = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
    std::time_t t = system_clock::to_time_t(now);
    std::tm tm_buf{};
#ifdef _WIN32
    localtime_s(&tm_buf, &t);
#else
    localtime_r(&t, &tm_buf);
#endif
    std::snprintf(out, n, "%02d:%02d:%02d.%03d",
                  tm_buf.tm_hour, tm_buf.tm_min, tm_buf.tm_sec,
                  static_cast<int>(ms.count()));
}
}  // namespace

Logger& Logger::instance() {
    static Logger logger;
    return logger;
}

bool Logger::open_file(const std::string& path) {
    std::lock_guard<std::mutex> lock(mu_);
    if (fp_) std::fclose(fp_);
    fp_ = std::fopen(path.c_str(), "a");
    return fp_ != nullptr;
}

void Logger::debug(const char* fmt, ...) { va_list ap; va_start(ap, fmt); write(LogLevel::kDebug, fmt, ap); va_end(ap); }
void Logger::info(const char* fmt, ...)  { va_list ap; va_start(ap, fmt); write(LogLevel::kInfo,  fmt, ap); va_end(ap); }
void Logger::warn(const char* fmt, ...)  { va_list ap; va_start(ap, fmt); write(LogLevel::kWarn,  fmt, ap); va_end(ap); }
void Logger::error(const char* fmt, ...) { va_list ap; va_start(ap, fmt); write(LogLevel::kError, fmt, ap); va_end(ap); }

void Logger::write(LogLevel level, const char* fmt, va_list ap) {
    if (level < level_) return;

    char ts[32];
    timestamp(ts, sizeof(ts));

    char body[512];
    std::vsnprintf(body, sizeof(body), fmt, ap);

    std::lock_guard<std::mutex> lock(mu_);
    std::fprintf(stdout, "[%s] %s %s\n", ts, short_name(level), body);
    std::fflush(stdout);
    if (fp_) {
        std::fprintf(fp_, "[%s] %s %s\n", ts, short_name(level), body);
        std::fflush(fp_);
    }
}
