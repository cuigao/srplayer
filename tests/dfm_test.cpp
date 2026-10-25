#include "core/dfm.h"

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {

int failures = 0;

void expect(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

void append(std::vector<std::uint8_t>& data, const std::string& text) {
    data.insert(data.end(), text.begin(), text.end());
}

std::vector<std::uint8_t> buildSample() {
    std::vector<std::uint8_t> data;
    data.push_back(0xEF);
    data.push_back(0xBB);
    data.push_back(0xBF);
    append(data,
           "object Root: TRoot\r\n"
           "  Left = 10\r\n"
           "  Width = -3\r\n"
           "  object Child: TPanel\r\n"
           "    SizeX = 20\r\n"
           "    Visible = False\r\n"
           "    Font.Name = 'MS Gothic'\r\n"
           "    Font.Style = [fsBold]\r\n"
           "    Flags = 1\r\n"
           "    Name = 'it''s ok'\r\n"
           "  end\r\n"
           "end\r\n");
    return data;
}

void checkSample() {
    const std::vector<std::uint8_t> data = buildSample();
    const sr::dfm::ParseReport report = sr::dfm::parseForms(data);

    expect(report.forms.size() == 1, "one form parsed");
    expect(report.candidateCount == 1, "one candidate");
    expect(report.failedCandidates == 0, "no failed candidates");
    expect(report.skippedLines == 0, "no skipped lines");
    if (report.forms.empty()) {
        return;
    }

    const sr::dfm::Form& form = report.forms.front();
    expect(form.name == "Root", "form name");
    expect(form.className == "TRoot", "form class");
    expect(form.root.children.size() == 1, "one child");
    expect(form.root.countWidgets() == 2, "widget count");

    expect(form.root.intOr("Left", 0) == 10, "positive int property");
    expect(form.root.intOr("Width", 0) == -3, "negative int property");

    if (!form.root.children.empty()) {
        const sr::dfm::Node& child = form.root.children.front();
        expect(child.name == "Child", "child name");
        expect(child.className == "TPanel", "child class");
        expect(child.intOr("SizeX", 0) == 20, "child int property");
        expect(child.boolOr("Visible", true) == false, "child bool property");
        const sr::dfm::Value* font = child.find("Font.Name");
        expect(font != nullptr && font->kind == sr::dfm::ValueKind::String, "dotted string property");
        expect(font != nullptr && font->asString() == "MS Gothic", "string value");
        const sr::dfm::Value* style = child.find("Font.Style");
        expect(style != nullptr && style->kind == sr::dfm::ValueKind::Set, "set property");
        const sr::dfm::Value* name = child.find("Name");
        expect(name != nullptr && name->asString() == "it's ok", "escaped quote");
        const sr::dfm::Value* flags = child.find("Flags");
        expect(flags != nullptr && flags->kind == sr::dfm::ValueKind::Int, "int kind");
    }
}

void checkMultipleForms() {
    std::vector<std::uint8_t> data = buildSample();
    data.push_back(0x00);
    append(data, "object Second: TSecond\r\n  Left = 1\r\nend\r\n");
    const sr::dfm::ParseReport report = sr::dfm::parseForms(data);
    expect(report.forms.size() == 2, "two forms parsed");
    expect(report.forms.size() == 2 && report.forms[1].name == "Second", "second form name");
}

void checkRejects() {
    {
        // "object " in the middle of a line must not be treated as a form start.
        std::vector<std::uint8_t> data;
        append(data, "xx object NotAForm: TX\r\nend\r\n");
        const sr::dfm::ParseReport report = sr::dfm::parseForms(data);
        expect(report.candidateCount == 0, "inline object is not a candidate");
    }
    {
        // Unterminated form.
        std::vector<std::uint8_t> data;
        data.push_back(0x00);
        append(data, "object Broken: TBroken\r\n  Left = 1\r\n");
        const sr::dfm::ParseReport report = sr::dfm::parseForms(data);
        expect(report.forms.empty(), "unterminated form rejected");
        expect(report.failedCandidates == 1, "failure counted");
    }
    {
        // Binary inside a form must abort it.
        std::vector<std::uint8_t> data;
        data.push_back(0x00);
        append(data, "object Junk: TJunk\r\n");
        data.push_back(0x00);
        append(data, "end\r\n");
        const sr::dfm::ParseReport report = sr::dfm::parseForms(data);
        expect(report.forms.empty(), "binary line rejected");
    }
}

} // namespace

int main() {
    checkSample();
    checkMultipleForms();
    checkRejects();

    if (failures == 0) {
        std::cout << "dfm_test: ok\n";
        return 0;
    }
    std::cerr << "dfm_test: " << failures << " failure(s)\n";
    return 1;
}
