// SPDX-License-Identifier: MIT
// Reading Windows Terminal's settings.json and state.json for in-place text edits (wt/LegacyProfile,
// wt/TerminalSettings). Their dialect is JSON plus // and /* */ comments and trailing commas. Each
// value keeps its byte range, so a change can be made in the text itself: the rest of the file
// (comments, formatting, order) stays byte for byte, the file is never re-serialized.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace winserial::wt::jsonc
{

// A value in a JSONC text: its byte range and, for objects and arrays, its members.
struct Node
{
    enum class Kind
    {
        Object,
        Array,
        String,
        Other, // number, true, false, null
    };
    Kind kind = Kind::Other;
    size_t begin = 0;
    size_t end = 0;     // one past the last byte
    std::string string; // decoded, for strings
    std::vector<std::pair<std::string, Node>> members; // objects
    std::vector<Node> items;                           // arrays

    const Node *Member(std::string_view key) const;
};

// The whole text (a UTF-8 BOM is skipped). On failure, `error` says why ("not valid JSON (...)").
std::optional<Node> Parse(std::string_view text, std::string *error = nullptr);

// "profiles"."list", or the older "profiles" array; nullptr if there is none.
const Node *ProfileList(const Node &root);

// A JSON string literal for s.
std::string JsonString(std::string_view s);

// ASCII lower case (GUIDs are compared without case).
std::string Lower(std::string s);

// The file as it is on disk (BOM and line ends included), so it can be written back unchanged.
std::optional<std::string> ReadBytes(const std::filesystem::path &path);

std::wstring GetEnv(const wchar_t *name);

} // namespace winserial::wt::jsonc
