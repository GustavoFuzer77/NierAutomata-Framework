// Minimal MSVC type-name demangler, limited to what PuidClassCall2 RTTI names use:
//   .?AV?$PuidClassCall2@<owner type><member function pointer type>@detail@hap@@
// Member function pointer: P8 <class name> E <cv: A|B> A(__cdecl) <return type> <args> (@Z | XZ)

#include "ScriptSignature.hpp"

#include <cctype>
#include <format>

namespace nierfw::sdk::script {
namespace {
constexpr std::string_view PREFIX = ".?AV?$PuidClassCall2@";

class Parser {
public:
    explicit Parser(std::string_view s)
        : m_s{s} {}

    bool eat(std::string_view token) {
        if (m_s.substr(m_pos).starts_with(token)) {
            m_pos += token.size();
            return true;
        }
        return false;
    }
    bool done() const { return m_pos >= m_s.size(); }
    char peek() const { return done() ? '\0' : m_s[m_pos]; }
    char next() { return done() ? '\0' : m_s[m_pos++]; }
    size_t pos() const { return m_pos; }

    // Qualified name: fragments (innermost first) terminated by a lone '@'. Returns "outer::inner".
    std::optional<std::string> name() {
        std::vector<std::string> frags{};
        while (!done()) {
            if (eat("@")) {
                std::string out{};
                for (auto it = frags.rbegin(); it != frags.rend(); ++it) {
                    out += (out.empty() ? "" : "::") + *it;
                }
                return out;
            }
            auto frag = fragment();
            if (!frag) {
                return std::nullopt;
            }
            frags.push_back(std::move(*frag));
        }
        return std::nullopt;
    }

    // One type. `args` = we're in a function argument list (digits are argument back-references).
    std::optional<Param> type(bool args) {
        const auto start = pos();
        auto p = type_inner(args);
        // Argument types longer than one character are memorized for back-references.
        if (p && args && pos() - start > 1) {
            m_arg_memo.push_back(*p);
        }
        return p;
    }

    void seed_name(std::string n) { m_names.push_back(std::move(n)); }

private:
    std::optional<std::string> fragment() {
        const char c = peek();
        if (std::isdigit(static_cast<unsigned char>(c))) {
            ++m_pos;
            const size_t i = static_cast<size_t>(c - '0');
            if (i >= m_names.size()) {
                return std::nullopt;
            }
            return m_names[i];
        }
        if (eat("?$")) {
            // Template: name@ <args>@
            auto base = ident();
            if (!base) {
                return std::nullopt;
            }
            std::string targs{};
            while (!done() && peek() != '@') {
                auto t = type(false);
                if (!t) {
                    return std::nullopt;
                }
                targs += (targs.empty() ? "" : ", ") + t->text;
            }
            if (!eat("@")) {
                return std::nullopt;
            }
            auto full = std::format("{}<{}>", *base, targs);
            m_names.push_back(full);
            return full;
        }
        auto id = ident();
        if (id) {
            m_names.push_back(*id);
        }
        return id;
    }

    std::optional<std::string> ident() {
        const auto end = m_s.find('@', m_pos);
        if (end == std::string_view::npos || end == m_pos) {
            return std::nullopt;
        }
        std::string out{m_s.substr(m_pos, end - m_pos)};
        m_pos = end + 1;
        return out;
    }

    std::optional<Param> type_inner(bool args) {
        const char c = next();
        if (args && std::isdigit(static_cast<unsigned char>(c))) {
            const size_t i = static_cast<size_t>(c - '0');
            if (i >= m_arg_memo.size()) {
                return std::nullopt;
            }
            return m_arg_memo[i];
        }
        switch (c) {
        case 'X': return Param{Type::Void, "void"};
        case 'H': return Param{Type::Int32, "int"};
        case 'I': return Param{Type::UInt32, "unsigned int"};
        case 'J': return Param{Type::Int32, "long"};
        case 'K': return Param{Type::UInt32, "unsigned long"};
        case 'M': return Param{Type::Float, "float"};
        case 'N': return Param{Type::Double, "double"};
        case 'D': return Param{Type::Other, "char"};
        case 'E': return Param{Type::Other, "unsigned char"};
        case 'F': return Param{Type::Other, "short"};
        case 'G': return Param{Type::Other, "unsigned short"};
        case '_':
            switch (next()) {
            case 'N': return Param{Type::Bool, "bool"};
            case 'J': return Param{Type::Int64, "__int64"};
            case 'K': return Param{Type::UInt64, "unsigned __int64"};
            case 'W': return Param{Type::Other, "wchar_t"};
            default: return std::nullopt;
            }
        case '?': {
            // cv-qualified value (return types): ?A (none) ?B (const)
            const char cv = next();
            auto t = type_inner(false);
            if (!t) {
                return std::nullopt;
            }
            if (cv == 'B' || cv == 'D') {
                t->text = "const " + t->text;
            }
            return t;
        }
        case 'V':
        case 'U':
        case 'T': {
            auto n = name();
            return n ? std::optional{Param{Type::Other, *n}} : std::nullopt;
        }
        case 'W': {
            if (next() != '4') {
                return std::nullopt;
            }
            auto n = name();
            return n ? std::optional{Param{Type::Enum, *n}} : std::nullopt;
        }
        case 'A':
        case 'P': {
            // Reference / pointer: E (ptr64) then cv (A none, B const, C volatile, D const volatile)
            if (!eat("E")) {
                return std::nullopt;
            }
            const char cv = next();
            auto t = type_inner(false);
            if (!t) {
                return std::nullopt;
            }
            const auto q = (cv == 'B' || cv == 'D') ? "const " : "";
            auto text = std::format("{}{}{}", q, t->text, c == 'A' ? "&" : "*");
            // const Hw::cVec4& (the game's 16-byte vector): callable, Lua passes {x, y, z[, w]}.
            return Param{text == "const Hw::cVec4&" ? Type::Vec4Ref : Type::Other, std::move(text)};
        }
        default: return std::nullopt;
        }
    }

    std::string_view m_s;
    size_t m_pos{};
    std::vector<std::string> m_names{};
    std::vector<Param> m_arg_memo{};
};

bool is_value(Type t, bool ret) {
    switch (t) {
    case Type::Bool:
    case Type::Int32:
    case Type::UInt32:
    case Type::Int64:
    case Type::UInt64:
    case Type::Float:
    case Type::Enum: return true;
    case Type::Vec4Ref: return !ret;
    case Type::Void: return ret;
    default: return false;
    }
}
} // namespace

bool Signature::callable() const {
    if (!is_value(ret.type, true) || args.size() > MAX_ARGS) {
        return false;
    }
    for (const auto& a : args) {
        if (!is_value(a.type, false)) {
            return false;
        }
    }
    return true;
}

std::string Signature::format(std::string_view name) const {
    std::string a{};
    for (const auto& p : args) {
        a += (a.empty() ? "" : ", ") + p.text;
    }
    return std::format("{} {}({}){}", ret.text, name, a, is_const ? " const" : "");
}

std::optional<Signature> parse_puid_class_call(std::string_view decorated) {
    if (!decorated.starts_with(PREFIX)) {
        return std::nullopt;
    }

    Parser p{decorated.substr(PREFIX.size())};
    p.seed_name("PuidClassCall2"); // back-reference 0 inside the template argument list

    Signature sig{};
    const auto owner = p.type(false);
    if (!owner || owner->type != Type::Other) {
        return std::nullopt;
    }
    sig.owner = owner->text;

    if (!p.eat("P8")) {
        return std::nullopt;
    }
    const auto cls = p.name();
    if (!cls || !p.eat("E")) {
        return std::nullopt;
    }
    sig.declared_in = *cls;

    if (p.eat("B")) {
        sig.is_const = true;
    } else if (!p.eat("A")) {
        return std::nullopt;
    }
    if (!p.eat("A")) { // __cdecl
        return std::nullopt;
    }

    const auto ret = p.type(false);
    if (!ret) {
        return std::nullopt;
    }
    sig.ret = *ret;

    if (!p.eat("XZ")) {
        while (!p.done() && p.peek() != '@') {
            auto a = p.type(true);
            if (!a || a->type == Type::Void) {
                return std::nullopt;
            }
            sig.args.push_back(std::move(*a));
        }
        if (!p.eat("@Z")) {
            return std::nullopt;
        }
    }
    return sig;
}
} // namespace nierfw::sdk::script
