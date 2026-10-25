#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

// Parser for the engine's text form definitions (the "DFM" subset that
// Symphonic Rain embeds in SR.exe).
//
// The parser is intentionally tolerant: forms live inside a binary image, are
// UTF-8 with a byte-order mark, and are padded with zeros. It only recovers the
// widget tree and properties; it never interprets engine classes.
namespace sr::dfm {

enum class ValueKind { Int, Bool, Ident, String, Set, Binary, Unknown };

struct Value {
    ValueKind kind = ValueKind::Unknown;
    long long integer = 0;
    bool boolean = false;
    std::string text; // quoted string content, identifier, set or binary text

    long long asInt(long long fallback = 0) const;
    bool asBool(bool fallback = false) const;
    const std::string& asString() const { return text; }
};

struct Node {
    std::string name;
    std::string className;
    std::vector<std::pair<std::string, Value>> properties;
    std::vector<Node> children;

    const Value* find(const std::string& key) const;
    long long intOr(const std::string& key, long long fallback) const;
    bool boolOr(const std::string& key, bool fallback) const;
    std::size_t countWidgets() const; // including this node
};

struct Form {
    std::string name;
    std::string className;
    std::size_t offset = 0;
    Node root;
};

struct ParseReport {
    std::vector<Form> forms;
    std::size_t candidateCount = 0;  // positions that looked like a form start
    std::size_t failedCandidates = 0;
    std::size_t skippedLines = 0;    // lines inside forms that were not understood
};

ParseReport parseForms(const std::vector<std::uint8_t>& data);
ParseReport loadForms(const std::filesystem::path& exePath);

} // namespace sr::dfm
