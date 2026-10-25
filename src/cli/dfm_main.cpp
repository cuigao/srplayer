#include "core/dfm.h"
#include "core/layout.h"
#include "import/layout_import.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void printUsage() {
    std::cout
        << "srdfm - engine form layout tool\n\n"
        << "usage:\n"
        << "  srdfm list <SR.exe>\n"
        << "  srdfm dump <SR.exe> <form> [-o file]\n"
        << "  srdfm widgets <SR.exe> <form>\n"
        << "  srdfm check   <SR.exe> <form>        import diagnostics\n"
        << "  srdfm export  <SR.exe> <form> [-o layout.json] [--id NAME]\n";
}

const char* kindName(sr::dfm::ValueKind kind) {
    switch (kind) {
    case sr::dfm::ValueKind::Int: return "int";
    case sr::dfm::ValueKind::Bool: return "bool";
    case sr::dfm::ValueKind::Ident: return "ident";
    case sr::dfm::ValueKind::String: return "string";
    case sr::dfm::ValueKind::Set: return "set";
    case sr::dfm::ValueKind::Binary: return "binary";
    default: return "unknown";
    }
}

void dumpNode(std::ostream& out, const sr::dfm::Node& node, int depth) {
    const std::string indent(static_cast<std::size_t>(depth) * 2, ' ');
    out << indent << "object " << node.name << ": " << node.className << '\n';
    for (const auto& [key, value] : node.properties) {
        out << indent << "  " << key << " = ";
        switch (value.kind) {
        case sr::dfm::ValueKind::Int:
            out << value.integer;
            break;
        case sr::dfm::ValueKind::Bool:
            out << (value.boolean ? "True" : "False");
            break;
        case sr::dfm::ValueKind::String:
            out << '\'' << value.text << '\'';
            break;
        default:
            out << value.text;
            break;
        }
        out << '\n';
    }
    for (const sr::dfm::Node& child : node.children) {
        dumpNode(out, child, depth + 1);
    }
    out << indent << "end\n";
}

void listCommand(std::ostream& out, const sr::dfm::ParseReport& report) {
    out << "forms        " << report.forms.size() << '\n'
        << "candidates   " << report.candidateCount << '\n'
        << "failed       " << report.failedCandidates << '\n'
        << "skipped      " << report.skippedLines << '\n'
        << '\n'
        << "form                 class              widgets  offset\n";
    for (const auto& form : report.forms) {
        char line[128];
        std::snprintf(line, sizeof(line), "%-20s %-18s %7zu  %#08zx",
                      form.name.c_str(), form.className.c_str(),
                      form.root.countWidgets(), form.offset);
        out << line << '\n';
    }
}

const sr::dfm::Form* findForm(const sr::dfm::ParseReport& report, const std::string& name) {
    for (const auto& form : report.forms) {
        if (form.name == name) {
            return &form;
        }
    }
    return nullptr;
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 3) {
            printUsage();
            return 1;
        }
        const std::string command = argv[1];
        const std::filesystem::path exePath = argv[2];
        std::string formName;
        std::string layoutId;
        std::filesystem::path outPath;
        for (int i = 3; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "-o" || arg == "--out") {
                if (i + 1 >= argc) {
                    throw std::runtime_error("-o requires a file name");
                }
                outPath = argv[++i];
            } else if (arg == "--id") {
                if (i + 1 >= argc) {
                    throw std::runtime_error("--id requires a name");
                }
                layoutId = argv[++i];
            } else if (!arg.empty() && arg[0] == '-') {
                throw std::runtime_error("unknown option: " + arg);
            } else if (formName.empty()) {
                formName = arg;
            } else {
                throw std::runtime_error("unexpected argument: " + arg);
            }
        }

        const sr::dfm::ParseReport report = sr::dfm::loadForms(exePath);

        std::ofstream fileOut;
        if (!outPath.empty()) {
            fileOut.open(outPath, std::ios::binary);
            if (!fileOut) {
                throw std::runtime_error("cannot open output: " + outPath.string());
            }
        }
        std::ostream& out = outPath.empty() ? std::cout : fileOut;

        if (command == "list") {
            listCommand(out, report);
            return 0;
        }
        if (command == "check" || command == "export") {
            if (formName.empty()) {
                throw std::runtime_error("form name required");
            }
            const sr::dfm::Form* form = findForm(report, formName);
            if (form == nullptr) {
                std::cerr << "error: form not found: " << formName << '\n';
                return 2;
            }
            const sr::import::LayoutResult imported =
                sr::import::layoutFromForm(*form, layoutId.empty() ? form->name : layoutId);
            if (command == "check") {
                out << "form         " << form->name << '\n'
                    << "widgets      " << imported.layout.countWidgets() << '\n'
                    << "canvas       " << imported.layout.width << "x"
                    << imported.layout.height << '\n'
                    << "warnings     " << imported.warnings.size() << '\n';
                for (const auto& warning : imported.warnings) {
                    out << "  " << warning.widget << ": " << warning.message << '\n';
                }
                return 0;
            }
            out << sr::layout::toJson(imported.layout).dump(2) << '\n';
            for (const auto& warning : imported.warnings) {
                std::cerr << "warn: " << warning.widget << ": " << warning.message << '\n';
            }
            return 0;
        }
        if (command == "dump" || command == "widgets") {
            if (formName.empty()) {
                throw std::runtime_error("form name required");
            }
            const sr::dfm::Form* form = findForm(report, formName);
            if (form == nullptr) {
                std::cerr << "error: form not found: " << formName << '\n';
                return 2;
            }
            if (command == "dump") {
                dumpNode(out, form->root, 0);
            } else {
                for (const auto& child : form->root.children) {
                    out << child.name << '\t' << child.className << '\t'
                        << child.intOr("OffsetX", 0) << '\t' << child.intOr("OffsetY", 0) << '\t'
                        << child.intOr("SizeX", 0) << '\t' << child.intOr("SizeY", 0) << '\n';
                }
            }
            return 0;
        }

        printUsage();
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 2;
    }
}
