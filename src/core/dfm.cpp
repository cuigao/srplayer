#include "core/dfm.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sr::dfm {
namespace {

bool isIdentifierStart(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

bool isIdentifierChar(char c) {
    return isIdentifierStart(c) || (c >= '0' && c <= '9');
}

std::string trim(const std::string& text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && (text[begin] == ' ' || text[begin] == '\t')) {
        ++begin;
    }
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t')) {
        --end;
    }
    return text.substr(begin, end - begin);
}

bool isUnsignedInteger(const std::string& text) {
    return !text.empty() &&
           std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

Value parseValue(const std::string& raw) {
    Value value;
    const std::string text = trim(raw);
    if (text.empty()) {
        return value;
    }
    if (isUnsignedInteger(text) ||
        (text.size() > 1 && text[0] == '-' && isUnsignedInteger(text.substr(1)))) {
        value.kind = ValueKind::Int;
        value.integer = std::stoll(text);
        return value;
    }
    if (text == "True" || text == "true") {
        value.kind = ValueKind::Bool;
        value.boolean = true;
        return value;
    }
    if (text == "False" || text == "false") {
        value.kind = ValueKind::Bool;
        value.boolean = false;
        return value;
    }
    if (text.front() == '\'') {
        value.kind = ValueKind::String;
        std::string out;
        for (std::size_t i = 1; i < text.size(); ++i) {
            if (text[i] == '\'') {
                if (i + 1 < text.size() && text[i + 1] == '\'') {
                    out.push_back('\'');
                    ++i;
                    continue;
                }
                break;
            }
            out.push_back(text[i]);
        }
        value.text = std::move(out);
        return value;
    }
    if (text.front() == '[') {
        value.kind = ValueKind::Set;
        value.text = text;
        return value;
    }
    if (text.front() == '{') {
        value.kind = ValueKind::Binary;
        value.text = text;
        return value;
    }
    value.kind = ValueKind::Ident;
    value.text = text;
    return value;
}

struct Line {
    std::string text;
    std::size_t next = 0;
    bool valid = false;
};

Line readLine(const std::vector<std::uint8_t>& data, std::size_t offset) {
    Line line;
    if (offset >= data.size()) {
        return line;
    }
    std::size_t end = offset;
    while (end < data.size() && data[end] != '\n') {
        ++end;
    }
    std::size_t contentEnd = end;
    if (contentEnd > offset && data[contentEnd - 1] == '\r') {
        --contentEnd;
    }
    line.text.assign(reinterpret_cast<const char*>(data.data() + offset), contentEnd - offset);
    line.next = end < data.size() ? end + 1 : data.size();
    line.valid = true;
    // Reject binary lines early: forms are text only.
    for (unsigned char c : line.text) {
        if (c == 0) {
            line.valid = false;
            break;
        }
    }
    return line;
}

struct Header {
    std::string name;
    std::string className;
    bool ok = false;
};

Header parseHeader(const std::string& text) {
    Header header;
    const std::string trimmed = trim(text);
    if (trimmed.rfind("object ", 0) != 0) {
        return header;
    }
    std::size_t i = 7;
    while (i < trimmed.size() && (trimmed[i] == ' ' || trimmed[i] == '\t')) {
        ++i;
    }
    const std::size_t nameStart = i;
    while (i < trimmed.size() && isIdentifierChar(trimmed[i])) {
        ++i;
    }
    if (i == nameStart) {
        return header;
    }
    header.name = trimmed.substr(nameStart, i - nameStart);
    while (i < trimmed.size() && (trimmed[i] == ' ' || trimmed[i] == '\t')) {
        ++i;
    }
    if (i >= trimmed.size() || trimmed[i] != ':') {
        return header;
    }
    ++i;
    while (i < trimmed.size() && (trimmed[i] == ' ' || trimmed[i] == '\t')) {
        ++i;
    }
    const std::size_t classStart = i;
    while (i < trimmed.size() && isIdentifierChar(trimmed[i])) {
        ++i;
    }
    if (i == classStart) {
        return header;
    }
    header.className = trimmed.substr(classStart, i - classStart);
    while (i < trimmed.size() && (trimmed[i] == ' ' || trimmed[i] == '\t')) {
        ++i;
    }
    header.ok = i == trimmed.size();
    return header;
}

bool isPropertyLine(const std::string& text) {
    const std::string trimmed = trim(text);
    if (trimmed.empty() || !isIdentifierStart(trimmed[0])) {
        return false;
    }
    std::size_t i = 1;
    // Property names may be dotted (Font.Name, Font.Style, ...).
    while (i < trimmed.size()) {
        if (isIdentifierChar(trimmed[i])) {
            ++i;
        } else if (trimmed[i] == '.' && i + 1 < trimmed.size() &&
                   isIdentifierStart(trimmed[i + 1])) {
            i += 2;
        } else {
            break;
        }
    }
    while (i < trimmed.size() && (trimmed[i] == ' ' || trimmed[i] == '\t')) {
        ++i;
    }
    return i < trimmed.size() && trimmed[i] == '=';
}

bool isFormStart(const std::vector<std::uint8_t>& data, std::size_t offset) {
    if (offset >= data.size()) {
        return false;
    }
    if (offset >= 3 && data[offset - 3] == 0xEF && data[offset - 2] == 0xBB &&
        data[offset - 1] == 0xBF) {
        return true; // UTF-8 BOM
    }
    return offset > 0 && data[offset - 1] == 0x00;
}

// Returns the offset just past the form, or 0 on failure.
std::size_t parseForm(const std::vector<std::uint8_t>& data, std::size_t offset, Form& form,
                      std::size_t& skipped) {
    Line line = readLine(data, offset);
    if (!line.valid) {
        return 0;
    }
    const Header header = parseHeader(line.text);
    if (!header.ok) {
        return 0;
    }

    form = Form{};
    form.name = header.name;
    form.className = header.className;
    form.offset = offset;
    form.root.name = header.name;
    form.root.className = header.className;

    std::vector<Node*> stack{&form.root};
    std::size_t position = line.next;
    while (position < data.size()) {
        line = readLine(data, position);
        if (!line.valid) {
            return 0;
        }
        position = line.next;
        const std::string trimmed = trim(line.text);
        if (trimmed.empty()) {
            continue;
        }
        if (const Header child = parseHeader(trimmed); child.ok) {
            Node node;
            node.name = child.name;
            node.className = child.className;
            stack.back()->children.push_back(std::move(node));
            stack.push_back(&stack.back()->children.back());
            continue;
        }
        if (trimmed == "end") {
            stack.pop_back();
            if (stack.empty()) {
                return position;
            }
            continue;
        }
        if (isPropertyLine(trimmed)) {
            const std::size_t equals = trimmed.find('=');
            const std::string key = trim(trimmed.substr(0, equals));
            const std::string value = trimmed.substr(equals + 1);
            stack.back()->properties.emplace_back(key, parseValue(value));
            continue;
        }
        ++skipped;
    }
    return 0; // unterminated
}

std::vector<std::uint8_t> readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        throw std::runtime_error("dfm: cannot open " + path.string());
    }
    const auto size = static_cast<std::size_t>(in.tellg());
    in.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> data(size);
    if (size != 0 && !in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size))) {
        throw std::runtime_error("dfm: cannot read " + path.string());
    }
    return data;
}

} // namespace

long long Value::asInt(long long fallback) const {
    if (kind == ValueKind::Int) {
        return integer;
    }
    if (kind == ValueKind::Bool) {
        return boolean ? 1 : 0;
    }
    return fallback;
}

bool Value::asBool(bool fallback) const {
    if (kind == ValueKind::Bool) {
        return boolean;
    }
    if (kind == ValueKind::Int) {
        return integer != 0;
    }
    return fallback;
}

const Value* Node::find(const std::string& key) const {
    for (const auto& [propertyName, value] : properties) {
        if (propertyName == key) {
            return &value;
        }
    }
    return nullptr;
}

long long Node::intOr(const std::string& key, long long fallback) const {
    const Value* value = find(key);
    return value != nullptr ? value->asInt(fallback) : fallback;
}

bool Node::boolOr(const std::string& key, bool fallback) const {
    const Value* value = find(key);
    return value != nullptr ? value->asBool(fallback) : fallback;
}

std::size_t Node::countWidgets() const {
    std::size_t total = 1;
    for (const Node& child : children) {
        total += child.countWidgets();
    }
    return total;
}

ParseReport parseForms(const std::vector<std::uint8_t>& data) {
    ParseReport report;
    const std::string needle = "object ";
    std::size_t offset = 0;
    while (offset < data.size()) {
        const auto found = std::search(data.begin() + static_cast<std::ptrdiff_t>(offset), data.end(),
                                       needle.begin(), needle.end());
        if (found == data.end()) {
            break;
        }
        const std::size_t position =
            static_cast<std::size_t>(std::distance(data.begin(), found));
        offset = position + 1;
        if (!isFormStart(data, position)) {
            continue;
        }
        ++report.candidateCount;
        Form form;
        std::size_t skipped = 0;
        const std::size_t end = parseForm(data, position, form, skipped);
        if (end == 0) {
            ++report.failedCandidates;
            continue;
        }
        report.skippedLines += skipped;
        offset = end;
        const bool duplicate =
            std::any_of(report.forms.begin(), report.forms.end(),
                        [&](const Form& existing) { return existing.name == form.name; });
        if (!duplicate) {
            report.forms.push_back(std::move(form));
        }
    }
    return report;
}

ParseReport loadForms(const std::filesystem::path& exePath) {
    return parseForms(readFile(exePath));
}

} // namespace sr::dfm
