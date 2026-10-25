#include "core/dfm.h"
#include "core/layout.h"
#include "import/layout_import.h"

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

void checkLayoutImport() {
    std::vector<std::uint8_t> data;
    data.push_back(0xEF);
    data.push_back(0xBB);
    data.push_back(0xBF);
    append(data,
           "object MusicUnit: TMusicUnit\r\n"
           "  object MusicPanel: THyRGBPanel\r\n"
           "    SizeX = 1280\r\n"
           "    SizeY = 720\r\n"
           "  end\r\n"
           "  object BGPanel: THyRGBPanel\r\n"
           "    Parent = MusicPanel\r\n"
           "    SizeX = 1280\r\n"
           "    SizeY = 450\r\n"
           "  end\r\n"
           "  object Curtain00: THyRGBPanel\r\n"
           "    Parent = MusicPanel\r\n"
           "    SizeX = 1280\r\n"
           "    SizeY = 24\r\n"
           "    NumBlock = 3\r\n"
           "  end\r\n"
           "  object Curtain03: THyRGBPanel\r\n"
           "    Parent = MusicPanel\r\n"
           "    SizeX = 1280\r\n"
           "    SizeY = 24\r\n"
           "    NumBlock = 3\r\n"
           "  end\r\n"
           "  object SheetP: THyRGBPanel\r\n"
           "    Parent = MusicPanel\r\n"
           "    OffsetX = 267\r\n"
           "    OffsetY = 450\r\n"
           "    SizeX = 1013\r\n"
           "    SizeY = 270\r\n"
           "  end\r\n"
           "end\r\n");

    const sr::dfm::ParseReport report = sr::dfm::parseForms(data);
    expect(report.forms.size() == 1, "layout: form parsed");
    if (report.forms.empty()) {
        return;
    }
    const sr::import::LayoutResult imported =
        sr::import::layoutFromForm(report.forms.front(), "music");
    expect(imported.warnings.empty(), "layout: no warnings");
    expect(imported.layout.width == 1280 && imported.layout.height == 720, "layout: canvas");
    expect(imported.layout.widgets.size() == 4, "layout: canvas children are top level");

    const sr::layout::Widget* bg = imported.layout.find("bg");
    expect(bg != nullptr && bg->rect.w == 1280 && bg->rect.h == 450, "layout: bg rect");
    const sr::layout::Widget* curtain = imported.layout.find("curtain.00");
    expect(curtain != nullptr && curtain->kind == sr::layout::Kind::StripGroup,
           "layout: curtain kind");
    expect(curtain != nullptr && curtain->cells == 3, "layout: curtain cells");
    const sr::layout::Widget* curtain3 = imported.layout.find("curtain.03");
    expect(curtain3 != nullptr && curtain3->rect.y == 72, "layout: curtain strips are stacked");
    const sr::layout::Widget* sheet = imported.layout.find("sheet");
    expect(sheet != nullptr && sheet->rect.x == 267 && sheet->rect.y == 450,
           "layout: sheet offset resolved");
    expect(sheet != nullptr && sheet->rect.w == 1013 && sheet->rect.h == 270,
           "layout: sheet size");

    // The exported JSON must be neutral: no engine class names, no DFM fields.
    const std::string text = sr::layout::toJson(imported.layout).dump(0);
    expect(text.find("THyRGB") == std::string::npos, "layout: no engine class names");
    expect(text.find("Parent") == std::string::npos, "layout: no parent references");
    expect(text.find("OffsetX") == std::string::npos, "layout: no DFM offsets");
    expect(text.find("SizeX") == std::string::npos, "layout: no DFM sizes");

    // Round trip.
    const sr::layout::Layout parsed =
        sr::layout::fromJson(sr::json::Value::parse(text));
    expect(parsed.width == 1280 && parsed.height == 720, "layout: round trip canvas");
    const sr::layout::Widget* roundSheet = parsed.find("sheet");
    expect(roundSheet != nullptr && roundSheet->rect.x == 267 && roundSheet->rect.y == 450,
           "layout: round trip sheet");
    const sr::layout::Widget* roundCurtain = parsed.find("curtain.00");
    expect(roundCurtain != nullptr && roundCurtain->cells == 3, "layout: round trip cells");
}

} // namespace

int main() {
    checkSample();
    checkMultipleForms();
    checkRejects();
    checkLayoutImport();

    if (failures == 0) {
        std::cout << "dfm_test: ok\n";
        return 0;
    }
    std::cerr << "dfm_test: " << failures << " failure(s)\n";
    return 1;
}
