#include <algorithm>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <vector>

#include <Windows.h>

#include <spdlog/sinks/base_sink.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/msvc_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>

#include "Paths.hpp"

#include "Log.hpp"

namespace nierfw::log {
namespace {
constexpr size_t MAX_LINES = 2000;

std::mutex g_lines_mutex{};
std::deque<Line> g_lines{};

// Keeps the most recent formatted lines in memory for the ImGui log console.
class MemorySink final : public spdlog::sinks::base_sink<std::mutex> {
protected:
    void sink_it_(const spdlog::details::log_msg& msg) override {
        spdlog::memory_buf_t buf{};
        formatter_->format(msg, buf);

        std::string text{buf.data(), buf.size()};
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
            text.pop_back();
        }

        std::scoped_lock _{g_lines_mutex};
        g_lines.push_back(Line{msg.level, std::move(text)});
        if (g_lines.size() > MAX_LINES) {
            g_lines.pop_front();
        }
    }

    void flush_() override {}
};

void open_console() {
    if (!AllocConsole()) {
        return;
    }

    SetConsoleTitleW(L"NierFramework");
    FILE* f{};
    freopen_s(&f, "CONOUT$", "w", stdout);
    freopen_s(&f, "CONOUT$", "w", stderr);
    freopen_s(&f, "CONIN$", "r", stdin);
}
} // namespace

void init(bool console, int level) {
    std::vector<spdlog::sink_ptr> sinks{};

    const auto file = paths::framework_dir() / L"log.txt";
    // Keep the previous run's log (log.prev.txt): after a crash the game is usually restarted right away, and the new
    // run would otherwise overwrite the evidence.
    std::error_code ec{};
    if (std::filesystem::exists(file, ec)) {
        std::filesystem::copy_file(file, paths::framework_dir() / L"log.prev.txt", std::filesystem::copy_options::overwrite_existing, ec);
    }
    try {
        sinks.push_back(std::make_shared<spdlog::sinks::basic_file_sink_mt>(file.wstring(), true));
    } catch (const spdlog::spdlog_ex&) {
        // Can't write the log file (permissions?). Keep going with the other sinks.
    }

    sinks.push_back(std::make_shared<spdlog::sinks::msvc_sink_mt>()); // OutputDebugString (DebugView / debugger)
    sinks.push_back(std::make_shared<MemorySink>());

    if (console) {
        open_console();
        sinks.push_back(std::make_shared<spdlog::sinks::stdout_color_sink_mt>());
    }

    auto logger = std::make_shared<spdlog::logger>("nierfw", sinks.begin(), sinks.end());
    logger->set_pattern("[%H:%M:%S.%e] [%^%l%$] [t%t] %v");
    logger->set_level(static_cast<spdlog::level::level_enum>(std::clamp(level, 0, 6)));
    logger->flush_on(spdlog::level::info);

    spdlog::set_default_logger(logger);
}

void shutdown() {
    spdlog::shutdown();
}

void for_each_line(const std::function<void(const Line&)>& fn) {
    std::scoped_lock _{g_lines_mutex};
    for (const auto& line : g_lines) {
        fn(line);
    }
}

void clear_lines() {
    std::scoped_lock _{g_lines_mutex};
    g_lines.clear();
}
} // namespace nierfw::log
