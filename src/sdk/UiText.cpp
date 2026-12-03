#include <array>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>

#include <Windows.h>

#include "core/Addresses.hpp"
#include "core/Memory.hpp"
#include "GameText.hpp"
#include "SehCall.hpp"

#include "UiText.hpp"

namespace nierfw::sdk::ui_text {
namespace {
constexpr uintptr_t RESOURCE_MCD = 0x10; // validated live (resource "core")
constexpr uint32_t MAX_COUNT = 0x10000;
constexpr uint32_t MAX_OFFSET = 0x4000000;
constexpr uint16_t LETTER_END = 0x8000;
constexpr uint16_t LETTER_SPACE = 0x8001;

struct Header {
    uint32_t messages, message_count, symbols, symbol_count, glyphs, glyph_count, fonts, font_count, events, event_count;
};

struct Index {
    Header header{};
    std::unordered_map<uint32_t, uint32_t> by_hash{};    // event hash -> message index
    std::unordered_map<uint32_t, std::string> texts{}; // decoded cache
};

std::mutex g_mutex{};
std::unordered_map<uintptr_t, Index> g_indexes{}; // by MCD address

std::optional<uintptr_t> mcd_of(std::string_view set) {
    const auto a = addresses::ui_text_resource;
    if (a == nullptr || !a->ok() || set.empty() || set.size() > 64) {
        return std::nullopt;
    }
    const std::string name{set};
    const uint64_t args[4]{reinterpret_cast<uintptr_t>(name.c_str()), 0, 0, 0}; // (rcx unused, rdx = name)
    uint64_t res{};
    if (!seh::call_generic(*a->get(), 0, args, 0, false, &res) || res == 0) {
        return std::nullopt;
    }
    const auto mcd = mem::safe_read<uintptr_t>(static_cast<uintptr_t>(res) + RESOURCE_MCD);
    return mcd && *mcd != 0 ? mcd : std::nullopt;
}

bool sane(const Header& h) {
    const std::array<std::pair<uint32_t, uint32_t>, 3> sections{
        {{h.messages, h.message_count}, {h.symbols, h.symbol_count}, {h.events, h.event_count}}};
    for (const auto& [off, count] : sections) {
        if (off == 0 || off > MAX_OFFSET || count == 0 || count > MAX_COUNT) {
            return false;
        }
    }
    return true;
}

// Builds (or reuses) the hash index of the file at `mcd`. Caller holds g_mutex.
Index* index_of(uintptr_t mcd) {
    const auto h = mem::safe_read<Header>(mcd);
    if (!h || !sane(*h)) {
        return nullptr;
    }
    if (auto it = g_indexes.find(mcd); it != g_indexes.end()) {
        if (std::memcmp(&it->second.header, &*h, sizeof(Header)) == 0) {
            return &it->second;
        }
        g_indexes.erase(it); // another file was loaded at the same address
    }
    Index idx{};
    idx.header = *h;
    for (uint32_t i = 0; i < h->event_count; ++i) {
        const auto ev = mem::safe_read<std::array<uint32_t, 2>>(mcd + h->events + i * 0x28ull);
        if (!ev) {
            return nullptr;
        }
        if ((*ev)[1] < h->message_count) {
            idx.by_hash.emplace((*ev)[0], (*ev)[1]);
        }
    }
    return &(g_indexes[mcd] = std::move(idx));
}

std::optional<std::string> decode(uintptr_t mcd, const Header& h, uint32_t message) {
    struct Message {
        uint32_t paragraphs, paragraph_count, seq, hash;
    };
    struct Paragraph {
        uint32_t lines, line_count;
        float v, h;
        uint32_t font;
    };
    struct Line {
        uint32_t letters, unknown, count;
    };
    const auto msg = mem::safe_read<Message>(mcd + h.messages + message * 16ull);
    if (!msg || msg->paragraph_count == 0 || msg->paragraphs > MAX_OFFSET) {
        return std::nullopt;
    }
    // Only the first paragraph: the others are the same text in other fonts.
    const auto par = mem::safe_read<Paragraph>(mcd + msg->paragraphs);
    if (!par || par->line_count > 256 || par->lines > MAX_OFFSET) {
        return std::nullopt;
    }
    std::wstring w{};
    for (uint32_t l = 0; l < par->line_count; ++l) {
        const auto line = mem::safe_read<Line>(mcd + par->lines + l * 24ull);
        if (!line || line->letters > MAX_OFFSET || line->count > 4096) {
            return std::nullopt;
        }
        if (l > 0) {
            w.push_back(L'\n');
        }
        for (uint32_t i = 0; i < line->count;) {
            const auto c = mem::safe_read<uint16_t>(mcd + line->letters + i * 2ull);
            if (!c) {
                return std::nullopt;
            }
            if (*c == LETTER_END) {
                break;
            }
            if (*c == LETTER_SPACE) {
                w.push_back(L' ');
                i += 2; // + width
                continue;
            }
            if (*c >= h.symbol_count) {
                ++i; // unknown control code (none seen in "core")
                continue;
            }
            const auto ch = mem::safe_read<uint16_t>(mcd + h.symbols + *c * 8ull + 2);
            if (!ch) {
                return std::nullopt;
            }
            w.push_back(static_cast<wchar_t>(*ch));
            i += 2; // + kerning
        }
    }
    if (w.empty()) {
        return std::nullopt;
    }
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}
} // namespace

std::optional<std::string> get(uint32_t hash, std::string_view set) {
    const auto mcd = mcd_of(set);
    if (!mcd) {
        return std::nullopt;
    }
    std::scoped_lock _{g_mutex};
    auto* idx = index_of(*mcd);
    if (idx == nullptr) {
        return std::nullopt;
    }
    if (const auto t = idx->texts.find(hash); t != idx->texts.end()) {
        return t->second;
    }
    const auto m = idx->by_hash.find(hash);
    if (m == idx->by_hash.end()) {
        return std::nullopt;
    }
    auto s = decode(*mcd, idx->header, m->second);
    if (s) {
        idx->texts.emplace(hash, *s);
    }
    return s;
}

std::optional<std::string> get(std::string_view key, std::string_view set) {
    const auto h = text::hash(key);
    return h ? get(*h, set) : std::nullopt;
}
} // namespace nierfw::sdk::ui_text
