#include <algorithm>
#include <cctype>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include <spdlog/spdlog.h>

#include "core/Paths.hpp"

#include "ConfigBindings.hpp"

namespace nierfw::lua {
namespace {
// Settings file of a config name. Names are restricted so a script can't write outside the nierframework folder.
std::filesystem::path config_path(const std::string& name) {
    const bool valid = !name.empty() && name.size() <= 64 && std::ranges::all_of(name, [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-';
    });
    if (!valid) {
        throw sol::error{std::format("nier.config: invalid name '{}' (letters, digits, _ and - only, up to 64)", name)};
    }
    return paths::framework_dir() / (name + ".cfg");
}

std::string trim(std::string_view s) {
    const auto b = s.find_first_not_of(" \t\r");
    if (b == std::string_view::npos) {
        return {};
    }
    const auto e = s.find_last_not_of(" \t\r");
    return std::string{s.substr(b, e - b + 1)};
}

// table -> sorted "key=value" lines; nested tables become "parent.child". Only string keys and boolean / number /
// string values (anything else is skipped).
void flatten(const sol::table& t, const std::string& prefix, std::vector<std::string>& out, int depth) {
    if (depth > 8) {
        return; // cycles / absurd nesting
    }
    std::vector<std::pair<std::string, sol::object>> entries{};
    for (const auto& [k, v] : t) {
        if (k.get_type() == sol::type::string) {
            entries.emplace_back(k.as<std::string>(), v);
        }
    }
    std::ranges::sort(entries, {}, &std::pair<std::string, sol::object>::first);
    for (const auto& [key, v] : entries) {
        const auto full = prefix.empty() ? key : prefix + "." + key;
        switch (v.get_type()) {
        case sol::type::boolean: out.push_back(full + "=" + (v.as<bool>() ? "true" : "false")); break;
        case sol::type::number:
            out.push_back(full + "=" + (v.is<int64_t>() ? std::to_string(v.as<int64_t>()) : std::format("{}", v.as<double>())));
            break;
        case sol::type::string: {
            auto s = v.as<std::string>();
            std::ranges::replace(s, '\n', ' ');
            out.push_back(full + "=" + s);
            break;
        }
        case sol::type::table: flatten(v.as<sol::table>(), full, out, depth + 1); break;
        default: break;
        }
    }
}

// Sets into[key path] from the text value, only if that field exists in `into` with a boolean / number / string value
// (the defaults define which keys and types are valid). Returns true if applied.
bool apply(sol::table into, const std::string& key, const std::string& value, sol::state_view lua) {
    sol::table t = into;
    std::string_view rest{key};
    for (auto dot = rest.find('.'); dot != std::string_view::npos; dot = rest.find('.')) {
        const sol::object child = t[std::string{rest.substr(0, dot)}];
        if (child.get_type() != sol::type::table) {
            return false;
        }
        t = child.as<sol::table>();
        rest.remove_prefix(dot + 1);
    }
    const std::string leaf{rest};
    const sol::object current = t[leaf];
    switch (current.get_type()) {
    case sol::type::boolean: t[leaf] = value == "true"; return true;
    case sol::type::number: {
        const sol::object n = lua["tonumber"](value);
        if (n.get_type() == sol::type::number) {
            t[leaf] = n;
            return true;
        }
        return false;
    }
    case sol::type::string: t[leaf] = value; return true;
    default: return false;
    }
}
} // namespace

void bind_config(sol::state& lua, sol::table nier) {
    auto config = lua.create_table();
    nier["config"] = config;

    // nier.config.load(name, settings) -> true if the file exists. Fills `settings` (your table with the default
    // values) from nierframework/<name>.cfg: only keys that already exist in it are read, converted to the type of
    // their default; unknown keys and bad values are ignored. Nested tables use dotted keys ("idle.distance=0.9").
    config["load"] = [](const std::string& name, sol::table settings, sol::this_state ts) {
        std::ifstream in{config_path(name)};
        if (!in) {
            return false;
        }
        std::string line{};
        while (std::getline(in, line)) {
            const auto t = trim(line);
            const auto eq = t.find('=');
            if (t.empty() || t[0] == '#' || eq == std::string::npos) {
                continue;
            }
            apply(settings, trim(std::string_view{t}.substr(0, eq)), trim(std::string_view{t}.substr(eq + 1)), ts);
        }
        return true;
    };

    // nier.config.save(name, settings) -> true, or false + error message. Writes every boolean / number / string field
    // of `settings` (nested tables as dotted keys) to nierframework/<name>.cfg, replacing the file.
    config["save"] = [](const std::string& name, sol::table settings) -> std::tuple<bool, sol::optional<std::string>> {
        const auto path = config_path(name);
        std::vector<std::string> lines{};
        flatten(settings, "", lines, 0);

        auto tmp = path;
        tmp += ".tmp";
        {
            std::ofstream out{tmp, std::ios::trunc};
            out << "# " << name << " settings (nier.config)\n";
            for (const auto& l : lines) {
                out << l << '\n';
            }
            if (!out) {
                return {false, std::format("cannot write {}", paths::to_utf8(tmp))};
            }
        }
        std::error_code ec{};
        std::filesystem::rename(tmp, path, ec); // replaces: a crash mid-write never leaves a half file
        if (ec) {
            spdlog::warn("[Lua] nier.config.save({}): {}", name, ec.message());
            return {false, ec.message()};
        }
        return {true, sol::nullopt};
    };

    // Absolute path of the settings file (for scripts that want to show it).
    config["path"] = [](const std::string& name) { return paths::to_utf8(config_path(name)); };
}
} // namespace nierfw::lua
