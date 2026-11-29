#include <system_error>

#include <Windows.h>

#include "Paths.hpp"

namespace nierfw::paths {
std::filesystem::path game_dir() {
    wchar_t buf[MAX_PATH * 2]{};
    const auto len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    return std::filesystem::path{std::wstring{buf, len}}.parent_path();
}

std::filesystem::path framework_dir() {
    auto dir = game_dir() / L"nierframework";
    std::error_code ec{};
    std::filesystem::create_directories(dir, ec);
    return dir;
}

std::string to_utf8(const std::filesystem::path& p) {
    const auto& w = p.native();
    if (w.empty()) {
        return {};
    }

    const auto len = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(len), char{});
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), len, nullptr, nullptr);
    return out;
}
} // namespace nierfw::paths
