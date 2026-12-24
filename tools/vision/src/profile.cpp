#include "profile.h"

#include "core/json.h"

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace srvision {
namespace {

const sr::json::Value* child(const sr::json::Value& parent, const char* key) {
    if (!parent.isObject()) {
        return nullptr;
    }
    return parent.find(key);
}

double numberOr(const sr::json::Value& parent, const char* key, double fallback) {
    const auto* v = child(parent, key);
    if (v == nullptr || !v->isNumber()) {
        return fallback;
    }
    return v->number;
}

int intOr(const sr::json::Value& parent, const char* key, int fallback) {
    return static_cast<int>(numberOr(parent, key, fallback));
}

bool boolOr(const sr::json::Value& parent, const char* key, bool fallback) {
    const auto* v = child(parent, key);
    if (v == nullptr || !v->isBool()) {
        return fallback;
    }
    return v->boolean;
}

void requirePositive(double value, const char* name) {
    if (!(value > 0.0)) {
        throw std::runtime_error(std::string("profile: ") + name + " must be > 0");
    }
}

void requireNonNegative(double value, const char* name) {
    if (!(value >= 0.0)) {
        throw std::runtime_error(std::string("profile: ") + name + " must be >= 0");
    }
}

} // namespace

Profile Profile::defaults() {
    return Profile{};
}

void Profile::applyJson(const std::string& text) {
    const auto root = sr::json::Value::parse(text);
    if (!root.isObject()) {
        throw std::runtime_error("profile: top level must be an object");
    }
    schema = intOr(root, "schema", schema);

    if (const auto* c = root.find("capture"); c != nullptr && c->isObject()) {
        capture.roiX = intOr(*c, "roi_x", capture.roiX);
        capture.roiY = intOr(*c, "roi_y", capture.roiY);
        capture.roiW = intOr(*c, "roi_w", capture.roiW);
        capture.roiH = intOr(*c, "roi_h", capture.roiH);
    }
    if (const auto* m = root.find("model"); m != nullptr && m->isObject()) {
        model.confThresh = numberOr(*m, "conf_thresh", model.confThresh);
        model.clsThresh = numberOr(*m, "cls_thresh", model.clsThresh);
        model.minDistance = numberOr(*m, "min_distance", model.minDistance);
        model.maxPosActive = intOr(*m, "max_pos_active", model.maxPosActive);
    }
    if (const auto* t = root.find("tracker"); t != nullptr && t->isObject()) {
        tracker.distancePx = numberOr(*t, "distance_px", tracker.distancePx);
        tracker.historyDepth = intOr(*t, "history_depth", tracker.historyDepth);
        tracker.initialFps = numberOr(*t, "initial_fps", tracker.initialFps);
    }
    if (const auto* t = root.find("trigger"); t != nullptr && t->isObject()) {
        trigger.playOfsPx = numberOr(*t, "play_ofs_px", trigger.playOfsPx);
        trigger.minXBase = numberOr(*t, "min_x_base", trigger.minXBase);
        trigger.maxXBase = numberOr(*t, "max_x_base", trigger.maxXBase);
        trigger.preXBase = numberOr(*t, "pre_x_base", trigger.preXBase);
        trigger.startMinX = numberOr(*t, "start_min_x", trigger.startMinX);
        trigger.leadMs = numberOr(*t, "lead_ms", trigger.leadMs);
        trigger.holdFrames = intOr(*t, "hold_frames", trigger.holdFrames);
        trigger.preLookahead = boolOr(*t, "pre_lookahead", trigger.preLookahead);
        trigger.scheduledTrigger = boolOr(*t, "scheduled_trigger", trigger.scheduledTrigger);
        trigger.holdMs = numberOr(*t, "hold_ms", trigger.holdMs);
        trigger.scheduleHorizonMs = numberOr(*t, "schedule_horizon_ms", trigger.scheduleHorizonMs);
        trigger.usePresentQpc = boolOr(*t, "use_present_qpc", trigger.usePresentQpc);
    }
    if (const auto* l = root.find("lifecycle"); l != nullptr && l->isObject()) {
        lifecycle.lostFrames = intOr(*l, "lost_frames", lifecycle.lostFrames);
        lifecycle.minAliveX = numberOr(*l, "min_alive_x", lifecycle.minAliveX);
    }
    if (const auto* s = root.find("score"); s != nullptr && s->isObject()) {
        score.enabled = boolOr(*s, "enabled", score.enabled);
        score.digit0X = intOr(*s, "digit0_x", score.digit0X);
        score.digit0Y = intOr(*s, "digit0_y", score.digit0Y);
        score.dx = intOr(*s, "dx", score.dx);
        score.digits = intOr(*s, "digits", score.digits);
        score.brightness = numberOr(*s, "brightness", score.brightness);
    }
    if (const auto* r = root.find("runtime"); r != nullptr && r->isObject()) {
        runtime.warmupFrames = intOr(*r, "warmup_frames", runtime.warmupFrames);
    }

    requirePositive(capture.roiW, "capture.roi_w");
    requirePositive(capture.roiH, "capture.roi_h");
    requirePositive(tracker.distancePx, "tracker.distance_px");
    if (tracker.historyDepth < 2) {
        throw std::runtime_error("profile: tracker.history_depth must be >= 2");
    }
    requirePositive(tracker.initialFps, "tracker.initial_fps");
    if (trigger.holdFrames < 1) {
        throw std::runtime_error("profile: trigger.hold_frames must be >= 1");
    }
    if (!(trigger.holdMs > 0.0)) {
        throw std::runtime_error("profile: trigger.hold_ms must be > 0");
    }
    if (!(trigger.scheduleHorizonMs > 0.0)) {
        throw std::runtime_error("profile: trigger.schedule_horizon_ms must be > 0");
    }
    if (lifecycle.lostFrames < 0) {
        throw std::runtime_error("profile: lifecycle.lost_frames must be >= 0");
    }
    if (score.enabled) {
        requirePositive(score.dx, "score.dx");
        if (score.digits < 1 || score.digits > 9) {
            throw std::runtime_error("profile: score.digits must be 1..9");
        }
    }
    if (runtime.warmupFrames < 0) {
        throw std::runtime_error("profile: runtime.warmup_frames must be >= 0");
    }
}

Profile Profile::load(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot open profile: " + path);
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    Profile profile;
    profile.applyJson(ss.str());
    return profile;
}

std::string Profile::resolvedJson() const {
    using sr::json::Value;
    Value root = Value::makeObject();
    root["schema"] = Value::makeNumber(schema);

    Value c = Value::makeObject();
    c["roi_x"] = Value::makeNumber(capture.roiX);
    c["roi_y"] = Value::makeNumber(capture.roiY);
    c["roi_w"] = Value::makeNumber(capture.roiW);
    c["roi_h"] = Value::makeNumber(capture.roiH);
    root["capture"] = std::move(c);

    Value m = Value::makeObject();
    m["conf_thresh"] = Value::makeNumber(model.confThresh);
    m["cls_thresh"] = Value::makeNumber(model.clsThresh);
    m["min_distance"] = Value::makeNumber(model.minDistance);
    m["max_pos_active"] = Value::makeNumber(model.maxPosActive);
    root["model"] = std::move(m);

    Value tr = Value::makeObject();
    tr["distance_px"] = Value::makeNumber(tracker.distancePx);
    tr["history_depth"] = Value::makeNumber(tracker.historyDepth);
    tr["initial_fps"] = Value::makeNumber(tracker.initialFps);
    root["tracker"] = std::move(tr);

    Value tg = Value::makeObject();
    tg["play_ofs_px"] = Value::makeNumber(trigger.playOfsPx);
    tg["min_x_base"] = Value::makeNumber(trigger.minXBase);
    tg["max_x_base"] = Value::makeNumber(trigger.maxXBase);
    tg["pre_x_base"] = Value::makeNumber(trigger.preXBase);
    tg["start_min_x"] = Value::makeNumber(trigger.startMinX);
    tg["lead_ms"] = Value::makeNumber(trigger.leadMs);
    tg["hold_frames"] = Value::makeNumber(trigger.holdFrames);
    tg["pre_lookahead"] = Value::makeBool(trigger.preLookahead);
    tg["scheduled_trigger"] = Value::makeBool(trigger.scheduledTrigger);
    tg["hold_ms"] = Value::makeNumber(trigger.holdMs);
    tg["schedule_horizon_ms"] = Value::makeNumber(trigger.scheduleHorizonMs);
    tg["use_present_qpc"] = Value::makeBool(trigger.usePresentQpc);
    root["trigger"] = std::move(tg);

    Value lc = Value::makeObject();
    lc["lost_frames"] = Value::makeNumber(lifecycle.lostFrames);
    lc["min_alive_x"] = Value::makeNumber(lifecycle.minAliveX);
    root["lifecycle"] = std::move(lc);

    Value sc = Value::makeObject();
    sc["enabled"] = Value::makeBool(score.enabled);
    sc["digit0_x"] = Value::makeNumber(score.digit0X);
    sc["digit0_y"] = Value::makeNumber(score.digit0Y);
    sc["dx"] = Value::makeNumber(score.dx);
    sc["digits"] = Value::makeNumber(score.digits);
    sc["brightness"] = Value::makeNumber(score.brightness);
    root["score"] = std::move(sc);

    Value rt = Value::makeObject();
    rt["warmup_frames"] = Value::makeNumber(runtime.warmupFrames);
    root["runtime"] = std::move(rt);

    return root.dump(2);
}

} // namespace srvision
