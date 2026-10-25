#pragma once

#include "core/dfm.h"
#include "core/layout.h"

#include <string>
#include <vector>

// Import-time conversion from an engine form to our neutral layout.
//
// The mapping below is the only place that knows about engine widget classes and
// widget names. Its output contains semantic ids and neutral kinds only, so the
// runtime never sees THyRGB* classes or Parent/Offset fields.
namespace sr::import {

struct LayoutWarning {
    std::string widget;
    std::string message;
};

struct LayoutResult {
    sr::layout::Layout layout;
    std::vector<LayoutWarning> warnings;
};

LayoutResult layoutFromForm(const sr::dfm::Form& form, const std::string& layoutId);

} // namespace sr::import
