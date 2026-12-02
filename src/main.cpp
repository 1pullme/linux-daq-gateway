// Data acquisition gateway: collector thread -> lock-free ring buffer ->
// uploader thread -> TCP server. Collector and uploader are fully decoupled,
// so a slow or broken network never blocks sampling.
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "logger.h"
#include "ring_buffer.h"
#include "tcp_client.h"

namespace {

struct Sample {
    uint64_t ts_ms;
    double   value;
};

struct Config {
    std::string host = "127.0.0.1";
    uint16_t    port = 9000;
    int         sample_ms = 20;       // sampling period
    int         batch_size = 50;      // samples per TCP write
    size_t      buffer_size = 4096;   // ring buffer capacity (power of two)
    std::string log_file = "gateway.log";
};

std::atomic<bool> g_running{true};

void on_signal(int) { g_running = false; }

// Very small "key = value" config parser; unknown keys are ignored.
bool load_config(const std::string& path, Config* cfg) {
    std::FILE* fp = std::fopen(path.c_str(), "r");
    if (!fp) return false;
    char line[256];
    while (std::fgets(line, sizeof(line), fp)) {
        char key[64], value[128];
        if (std::sscanf(line, "%63[^=]=%127s", key, value) != 2) continue;
        std::string k(key);
        while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
        while (!k.empty() && (k.front() == ' ' || k.front() == '\t')) k.erase(k.begin());
        if (k == "host")            cfg->host = value;
        else if (k == "port")       cfg->port = static_cast<uint16_t>(std::atoi(value));
        else if (k == "sample_ms")  cfg->sample_ms = std::atoi(value);
        else if (k == "batch_size") cfg->batch_size = std::atoi(value);
        else if (k == "buffer_size") cfg->buffer_size = static_cast<size_t>(std::atol(value));
        else if (k == "log_file")   cfg->log_file = value;
    }
    std::fclose(fp);
    return true;
}

uint64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

// Stand-in for a real sensor: slow sine + noise, enough to see gaps/ordering.
double read_sensor() {
    static uint32_t counter = 0;
    ++counter;
    double base = 25.0 + 10.0 * std::sin(counter * 0.01);
    double noise = (static_cast<int>(counter * 2654435761u) % 100) / 500.0;
    return base + noise;
}

void collector_thread(const Config& cfg, RingBuffer<Sample>& rb,
                      std::atomic<uint64_t>* produced, std::atomic<uint64_t>* dropped) {
    Logger::instance().info("collector started (period=%d ms)", cfg.sample_ms);
    while (g_running.load()) {
        Sample s{now_ms(), read_sensor()};
        if (rb.push(s)) {
            produced->fetch_add(1, std::memory_order_relaxed);
        } else {
            dropped->fetch_add(1, std::memory_order_relaxed);  // buffer full
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(cfg.sample_ms));
    }
    Logger::instance().info("collector stopped");
}

void uploader_thread(const Config& cfg, RingBuffer<Sample>& rb,
                     std::atomic<uint64_t>* sent) {
    Logger::instance().info("uploader started (target=%s:%u)", cfg.host.c_str(), cfg.port);

    TcpClient client;
    int backoff_ms = 500;
    std::vector<Sample> batch;
    batch.reserve(static_cast<size_t>(cfg.batch_size));

    while (g_running.load()) {
        if (!client.connected()) {
            if (client.connect_to(cfg.host, cfg.port)) {
                Logger::instance().info("connected to %s:%u", cfg.host.c_str(), cfg.port);
                backoff_ms = 500;
            } else {
                Logger::instance().warn("connect failed, retry in %d ms", backoff_ms);
                std::this_thread::sleep_for(std::chrono::milliseconds(backoff_ms));
                backoff_ms = std::min(backoff_ms * 2, 8000);
                continue;
            }
        }

        batch.clear();
        Sample s{};
        while (batch.size() < static_cast<size_t>(cfg.batch_size) && rb.pop(s)) {
            batch.push_back(s);
        }

        if (batch.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }

        std::string payload;
        payload.reserve(batch.size() * 32);
        char line[64];
        for (const auto& item : batch) {
            int n = std::snprintf(line, sizeof(line), "%llu,%.2f\n",
                                  static_cast<unsigned long long>(item.ts_ms), item.value);
            payload.append(line, static_cast<size_t>(n));
        }

        if (client.send_all(payload.data(), payload.size())) {
            sent->fetch_add(batch.size(), std::memory_order_relaxed);
        }
    }
    Logger::instance().info("uploader stopped");
}

}  // namespace

int main(int argc, char** argv) {
    Config cfg;
    if (argc > 1) {
        if (!load_config(argv[1], &cfg)) {
            std::fprintf(stderr, "cannot open config: %s\n", argv[1]);
            return 1;
        }
    }

    Logger::instance().set_level(LogLevel::kInfo);
    Logger::instance().open_file(cfg.log_file);

    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    RingBuffer<Sample> rb(cfg.buffer_size);
    std::atomic<uint64_t> produced{0}, dropped{0}, sent{0};

    std::thread collector(collector_thread, std::cref(cfg), std::ref(rb), &produced, &dropped);
    std::thread uploader(uploader_thread, std::cref(cfg), std::ref(rb), &sent);

    Logger::instance().info("gateway running, Ctrl-C to stop");
    while (g_running.load()) {
        std::this_thread::sleep_for(std::chrono::seconds(5));
        Logger::instance().info("stats produced=%llu sent=%llu dropped=%llu buffered=%zu",
                                static_cast<unsigned long long>(produced.load()),
                                static_cast<unsigned long long>(sent.load()),
                                static_cast<unsigned long long>(dropped.load()),
                                rb.size());
    }

    collector.join();
    uploader.join();
    Logger::instance().info("gateway exited");
    return 0;
}
