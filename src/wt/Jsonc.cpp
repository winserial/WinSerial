// SPDX-License-Identifier: MIT
#include "wt/Jsonc.h"

#include <windows.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace winserial::wt::jsonc
{
namespace
{

// Windows Terminal's settings.json dialect: JSON plus // and /* */ comments and trailing commas.
class Parser
{
public:
    explicit Parser(std::string_view text) : t_(text) {}

    std::optional<Node> ParseDocument()
    {
        if (t_.substr(0, 3) == "\xEF\xBB\xBF")
            p_ = 3; // UTF-8 BOM
        Node root;
        if (!Value(root, 0))
            return std::nullopt;
        SkipSpace();
        if (p_ != t_.size())
            return Fail("unexpected text after the end");
        return root;
    }

    const std::string &Error() const
    {
        return error_;
    }

private:
    std::nullopt_t Fail(const std::string &what)
    {
        if (error_.empty())
            error_ = what + " at byte " + std::to_string(p_);
        return std::nullopt;
    }

    bool Bad(const std::string &what)
    {
        Fail(what);
        return false;
    }

    void SkipSpace()
    {
        while (p_ < t_.size())
        {
            const char c = t_[p_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
                ++p_;
            else if (c == '/' && p_ + 1 < t_.size() && t_[p_ + 1] == '/')
            {
                while (p_ < t_.size() && t_[p_] != '\n')
                    ++p_;
            }
            else if (c == '/' && p_ + 1 < t_.size() && t_[p_ + 1] == '*')
            {
                const size_t close = t_.find("*/", p_ + 2);
                p_ = close == std::string_view::npos ? t_.size() : close + 2;
            }
            else
                break;
        }
    }

    static void AppendUtf8(std::string &out, unsigned cp)
    {
        if (cp < 0x80)
            out += static_cast<char>(cp);
        else if (cp < 0x800)
        {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
        else
        {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    bool String(std::string &out)
    {
        ++p_; // opening quote
        while (p_ < t_.size())
        {
            const char c = t_[p_++];
            if (c == '"')
                return true;
            if (c != '\\')
            {
                out += c;
                continue;
            }
            if (p_ >= t_.size())
                break;
            const char e = t_[p_++];
            switch (e)
            {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'u':
            {
                if (p_ + 4 > t_.size())
                    return false;
                unsigned cp = 0;
                for (int i = 0; i < 4; ++i)
                {
                    const char h = t_[p_++];
                    if (!std::isxdigit(static_cast<unsigned char>(h)))
                        return false;
                    cp = cp * 16 + static_cast<unsigned>(std::isdigit(static_cast<unsigned char>(h))
                                                             ? h - '0'
                                                             : std::tolower(static_cast<unsigned char>(h)) - 'a' + 10);
                }
                AppendUtf8(out, cp); // surrogate pairs are not needed for the keys and paths we compare
                break;
            }
            default: out += e; break; // \" \\ \/
            }
        }
        return false;
    }

    bool Value(Node &node, int depth)
    {
        if (depth > 64)
            return Bad("nested too deeply");
        SkipSpace();
        if (p_ >= t_.size())
            return Bad("unexpected end");
        node.begin = p_;
        const char c = t_[p_];
        if (c == '{')
        {
            node.kind = Node::Kind::Object;
            ++p_;
            for (;;)
            {
                SkipSpace();
                if (p_ < t_.size() && t_[p_] == '}')
                {
                    ++p_;
                    break;
                }
                if (p_ >= t_.size() || t_[p_] != '"')
                    return Bad("expected a key");
                std::string key;
                if (!String(key))
                    return Bad("bad string");
                SkipSpace();
                if (p_ >= t_.size() || t_[p_] != ':')
                    return Bad("expected ':'");
                ++p_;
                Node child;
                if (!Value(child, depth + 1))
                    return false;
                node.members.emplace_back(std::move(key), std::move(child));
                SkipSpace();
                if (p_ < t_.size() && t_[p_] == ',')
                    ++p_; // a trailing comma is allowed
                else if (p_ < t_.size() && t_[p_] == '}')
                    continue;
                else
                    return Bad("expected ',' or '}'");
            }
        }
        else if (c == '[')
        {
            node.kind = Node::Kind::Array;
            ++p_;
            for (;;)
            {
                SkipSpace();
                if (p_ < t_.size() && t_[p_] == ']')
                {
                    ++p_;
                    break;
                }
                Node child;
                if (!Value(child, depth + 1))
                    return false;
                node.items.push_back(std::move(child));
                SkipSpace();
                if (p_ < t_.size() && t_[p_] == ',')
                    ++p_;
                else if (p_ < t_.size() && t_[p_] == ']')
                    continue;
                else
                    return Bad("expected ',' or ']'");
            }
        }
        else if (c == '"')
        {
            node.kind = Node::Kind::String;
            if (!String(node.string))
                return Bad("bad string");
        }
        else
        {
            // number, true, false, null: up to the next delimiter
            while (p_ < t_.size() && std::string_view(",]} \t\r\n/").find(t_[p_]) == std::string_view::npos)
                ++p_;
            if (p_ == node.begin)
                return Bad("unexpected character");
        }
        node.end = p_;
        return true;
    }

    std::string_view t_;
    size_t p_ = 0;
    std::string error_;
};

} // namespace

const Node *Node::Member(std::string_view key) const
{
    for (const auto &m : members)
    {
        if (m.first == key)
            return &m.second;
    }
    return nullptr;
}

std::optional<Node> Parse(std::string_view text, std::string *error)
{
    Parser parser(text);
    auto root = parser.ParseDocument();
    if (!root && error)
        *error = "not valid JSON (" + parser.Error() + ")";
    return root;
}

const Node *ProfileList(const Node &root)
{
    if (root.kind != Node::Kind::Object)
        return nullptr;
    const Node *profiles = root.Member("profiles");
    if (!profiles)
        return nullptr;
    const Node *list = profiles->kind == Node::Kind::Array ? profiles : profiles->Member("list");
    return list && list->kind == Node::Kind::Array ? list : nullptr;
}

std::string JsonString(std::string_view s)
{
    // Control characters escaped; invalid UTF-8 replaced instead of throwing (names come from
    // profiles.json and may hold any character).
    return nlohmann::json(std::string(s)).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

std::string Lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::optional<std::string> ReadBytes(const std::filesystem::path &path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

std::wstring GetEnv(const wchar_t *name)
{
    const DWORD n = ::GetEnvironmentVariableW(name, nullptr, 0);
    if (n <= 1)
        return {};
    std::wstring v(n, L'\0');
    v.resize(::GetEnvironmentVariableW(name, v.data(), n));
    return v;
}

} // namespace winserial::wt::jsonc
