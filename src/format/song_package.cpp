#include "format/song_package.h"

#include "core/chart.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sr::format {
namespace {

std::string trim(std::string value) {
    auto isSpace = [](unsigned char c) { return std::isspace(c) != 0; };
    value.erase(value.begin(), std::find_if_not(value.begin(), value.end(), isSpace));
    value.erase(std::find_if_not(value.rbegin(), value.rend(), isSpace).base(), value.end());
    return value;
}

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

std::string readTextFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot open " + path.string());
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    std::string text = buffer.str();
    if (text.size() >= 3 &&
        static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text.erase(0, 3);
    }
    return text;
}

std::vector<std::string> parseCsvLine(const std::string& line) {
    std::vector<std::string> fields;
    std::string current;
    bool quoted = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quoted) {
            if (c == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') {
                    current.push_back('"');
                    ++i;
                } else {
                    quoted = false;
                }
            } else {
                current.push_back(c);
            }
        } else if (c == '"') {
            quoted = true;
        } else if (c == ',') {
            fields.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    fields.push_back(current);
    return fields;
}

std::map<std::string, std::size_t> headerIndex(const std::vector<std::string>& fields) {
    std::map<std::string, std::size_t> index;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        index[lower(trim(fields[i]))] = i;
    }
    return index;
}

std::string fieldAt(const std::vector<std::string>& fields,
                    const std::map<std::string, std::size_t>& index,
                    const std::string& name) {
    const auto it = index.find(name);
    if (it == index.end() || it->second >= fields.size()) {
        return {};
    }
    return trim(fields[it->second]);
}

int parseInt(const std::string& text, const std::string& context) {
    try {
        std::size_t used = 0;
        const int value = std::stoi(trim(text), &used);
        if (used != trim(text).size()) {
            throw std::invalid_argument("trailing");
        }
        return value;
    } catch (...) {
        throw std::runtime_error("invalid integer for " + context + ": " + text);
    }
}

std::int64_t parseInt64(const std::string& text, const std::string& context) {
    try {
        std::size_t used = 0;
        const long long value = std::stoll(trim(text), &used);
        if (used != trim(text).size()) {
            throw std::invalid_argument("trailing");
        }
        return static_cast<std::int64_t>(value);
    } catch (...) {
        throw std::runtime_error("invalid integer for " + context + ": " + text);
    }
}

double parseDouble(const std::string& text, const std::string& context) {
    try {
        std::size_t used = 0;
        const double value = std::stod(trim(text), &used);
        if (used != trim(text).size()) {
            throw std::invalid_argument("trailing");
        }
        return value;
    } catch (...) {
        throw std::runtime_error("invalid number for " + context + ": " + text);
    }
}

bool parseBool(const std::string& text, const std::string& context) {
    const std::string value = lower(trim(text));
    if (value == "1" || value == "true" || value == "yes") {
        return true;
    }
    if (value == "0" || value == "false" || value == "no" || value.empty()) {
        return false;
    }
    throw std::runtime_error("invalid boolean for " + context + ": " + text);
}

std::string requireString(const json::Value& object, const std::string& key,
                          const std::string& context) {
    const auto* value = object.find(key);
    if (value == nullptr || !value->isString()) {
        throw std::runtime_error(context + ": missing string field '" + key + "'");
    }
    return value->string;
}

std::string optionalString(const json::Value& object, const std::string& key,
                           const std::string& fallback) {
    const auto* value = object.find(key);
    if (value == nullptr || !value->isString()) {
        return fallback;
    }
    return value->string;
}

std::int64_t optionalInt(const json::Value& object, const std::string& key,
                         std::int64_t fallback) {
    const auto* value = object.find(key);
    if (value == nullptr || !value->isNumber()) {
        return fallback;
    }
    return static_cast<std::int64_t>(value->number);
}

std::map<std::string, std::string> stringMap(const json::Value& object) {
    std::map<std::string, std::string> result;
    for (const auto& [key, value] : object.object) {
        if (value.isString()) {
            result[lower(key)] = value.string;
        }
    }
    return result;
}

std::vector<PackageNote> loadChart(const std::filesystem::path& path, std::int64_t tickRate) {
    std::vector<PackageNote> notes;
    std::string text = readTextFile(path);
    std::istringstream stream(text);
    std::string line;
    std::map<std::string, std::size_t> header;
    bool sawHeader = false;

    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const auto fields = parseCsvLine(line);
        if (!sawHeader) {
            header = headerIndex(fields);
            if (header.find("tick") == header.end()) {
                throw std::runtime_error("chart: missing 'tick' header in " + path.string());
            }
            sawHeader = true;
            continue;
        }

        PackageNote note;
        note.tick = parseInt64(fieldAt(fields, header, "tick"), "tick");
        const std::string timeField = fieldAt(fields, header, "time");
        note.time = timeField.empty()
                        ? static_cast<double>(note.tick) / static_cast<double>(tickRate)
                        : parseDouble(timeField, "time");
        note.sample = fieldAt(fields, header, "sample");
        note.key = fieldAt(fields, header, "key");
        const std::string laneField = fieldAt(fields, header, "lane");
        if (!laneField.empty()) {
            note.lane = parseInt(laneField, "lane");
        }
        const std::string autoField = fieldAt(fields, header, "auto");
        if (!autoField.empty()) {
            note.hasAuto = true;
            note.autoPlay = parseBool(autoField, "auto");
        }
        notes.push_back(std::move(note));
    }

    if (!sawHeader) {
        throw std::runtime_error("chart: empty file " + path.string());
    }
    return notes;
}

std::vector<LyricLine> loadLyrics(const std::filesystem::path& path, std::int64_t tickRate) {
    std::vector<LyricLine> lines;
    std::string text = readTextFile(path);
    std::istringstream stream(text);
    std::string line;
    std::map<std::string, std::size_t> header;
    bool sawHeader = false;

    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const auto fields = parseCsvLine(line);
        if (!sawHeader) {
            header = headerIndex(fields);
            if (header.find("tick") == header.end() || header.find("text") == header.end()) {
                throw std::runtime_error("lyrics: missing tick/text header in " + path.string());
            }
            sawHeader = true;
            continue;
        }
        LyricLine lyric;
        lyric.tick = parseInt64(fieldAt(fields, header, "tick"), "lyric tick");
        const std::string timeField = fieldAt(fields, header, "time");
        lyric.time = timeField.empty()
                         ? static_cast<double>(lyric.tick) / static_cast<double>(tickRate)
                         : parseDouble(timeField, "lyric time");
        lyric.text = fieldAt(fields, header, "text");
        lines.push_back(std::move(lyric));
    }
    return lines;
}

void loadAnimeInto(const std::filesystem::path& path, SongPackage& package) {
    const json::Value root = json::Value::parse(readTextFile(path));
    const auto* events = root.find("events");
    if (events == nullptr || !events->isArray()) {
        throw std::runtime_error("anime: missing events array in " + path.string());
    }
    for (const auto& event : events->array) {
        if (!event.isObject()) {
            continue;
        }
        AnimeCue cue;
        if (const auto* time = event.find("time"); time != nullptr && time->isNumber()) {
            cue.time = time->number;
        }
        cue.image = optionalString(event, "image", "");
        cue.transition = static_cast<int>(optionalInt(event, "transition", 0));
        cue.group = static_cast<int>(optionalInt(event, "group", -1));
        if (!cue.image.empty() || cue.group >= 0) {
            package.anime.push_back(std::move(cue));
        }
    }

    if (const auto* groups = root.find("groups"); groups != nullptr && groups->isArray()) {
        for (const auto& groupValue : groups->array) {
            if (!groupValue.isObject()) {
                continue;
            }
            BackgroundFrameGroup group;
            group.id = static_cast<int>(optionalInt(groupValue, "id", 0));
            if (const auto* images = groupValue.find("images");
                images != nullptr && images->isArray()) {
                for (const auto& image : images->array) {
                    if (image.isString()) {
                        group.images.push_back(image.string);
                    }
                }
            }
            if (!group.images.empty()) {
                if (const auto* extra = groupValue.find("extra");
                    extra != nullptr && extra->isArray()) {
                    for (const auto& value : extra->array) {
                        if (value.isNumber()) {
                            group.extra.push_back(static_cast<int>(value.number));
                        }
                    }
                }
                package.backgroundGroups.push_back(std::move(group));
            }
        }
    }

    if (const auto* random = root.find("random_background");
        random != nullptr && random->isObject()) {
        RandomBackground rb;
        if (const auto* images = random->find("images");
            images != nullptr && images->isArray()) {
            for (const auto& image : images->array) {
                if (image.isString() && !image.string.empty()) {
                    rb.images.push_back(image.string);
                }
            }
        }
        if (const auto* value = random->find("interval_seconds");
            value != nullptr && value->isNumber()) {
            rb.intervalSeconds = std::max(0.0, value->number);
        }
        if (const auto* value = random->find("fade_seconds");
            value != nullptr && value->isNumber()) {
            rb.fadeSeconds = std::max(0.0, value->number);
        }
        if (const auto* value = random->find("alpha");
            value != nullptr && value->isNumber()) {
            rb.alpha = std::clamp(value->number, 0.0, 1.0);
        }
        if (const auto* value = random->find("blur");
            value != nullptr && value->isBool()) {
            rb.blur = value->boolean;
        }
        if (!rb.images.empty()) {
            package.randomBackground = std::move(rb);
        }
    }

    const auto* character = root.find("character");
    if (character == nullptr || !character->isObject()) {
        return;
    }
    if (const auto* position = character->find("position");
        position != nullptr && position->isObject()) {
        package.characterX = static_cast<int>(optionalInt(*position, "x", 0));
        package.characterY = static_cast<int>(optionalInt(*position, "y", 0));
    }
    if (const auto* mouths = character->find("mouths");
        mouths != nullptr && mouths->isArray()) {
        for (const auto& mouthValue : mouths->array) {
            if (!mouthValue.isObject()) {
                continue;
            }
            MouthAnimation mouth;
            mouth.id = static_cast<int>(optionalInt(mouthValue, "id", 0));
            mouth.file = optionalString(mouthValue, "file", "");
            if (const auto* cell = mouthValue.find("cell");
                cell != nullptr && cell->isArray() && cell->array.size() == 2) {
                mouth.cellW = static_cast<int>(cell->array[0].number);
                mouth.cellH = static_cast<int>(cell->array[1].number);
            }
            if (const auto* loop = mouthValue.find("loop"); loop != nullptr && loop->isBool()) {
                mouth.loop = loop->boolean;
            }
            if (const auto* frames = mouthValue.find("frames");
                frames != nullptr && frames->isArray()) {
                for (const auto& frameValue : frames->array) {
                    if (!frameValue.isObject()) {
                        continue;
                    }
                    MouthFrame frame;
                    frame.index = static_cast<int>(optionalInt(frameValue, "index", 0));
                    frame.duration = static_cast<double>(
                        optionalInt(frameValue, "duration_ms", 266)) / 1000.0;
                    mouth.frames.push_back(frame);
                }
            }
            if (!mouth.file.empty() && !mouth.frames.empty()) {
                package.mouths.push_back(std::move(mouth));
            }
        }
    }
    if (const auto* characterEvents = character->find("events");
        characterEvents != nullptr && characterEvents->isArray()) {
        for (const auto& event : characterEvents->array) {
            if (!event.isObject()) {
                continue;
            }
            CharacterCue cue;
            if (const auto* time = event.find("time"); time != nullptr && time->isNumber()) {
                cue.time = time->number;
            }
            cue.group = static_cast<int>(optionalInt(event, "group", 0));
            cue.transition = static_cast<int>(optionalInt(event, "transition", 0));
            package.characterCues.push_back(cue);
        }
    }
}

bool hasSampleFile(const std::filesystem::path& root, const std::string& samplesDir,
                   const std::string& sample) {
    if (sample.empty()) {
        return false;
    }
    const std::string base = samplesDir.empty() ? "samples" : samplesDir;
    for (const char* ext : {".ogg", ".wav", ".flac", ".mp3"}) {
        const auto path = resolveInside(root, base + "/" + sample + ext);
        if (std::filesystem::exists(path)) {
            return true;
        }
    }
    return false;
}

} // namespace

std::size_t ValidationReport::errorCount() const {
    return static_cast<std::size_t>(std::count_if(issues.begin(), issues.end(),
                                                  [](const Issue& issue) { return issue.error; }));
}

std::size_t ValidationReport::warningCount() const {
    return issues.size() - errorCount();
}

std::filesystem::path resolveInside(const std::filesystem::path& root, const std::string& relative) {
    if (relative.empty()) {
        throw std::runtime_error("empty package path");
    }
    const std::filesystem::path path(relative);
    if (path.is_absolute()) {
        throw std::runtime_error("absolute package path not allowed: " + relative);
    }
    for (const auto& part : path) {
        if (part == "..") {
            throw std::runtime_error("parent path not allowed: " + relative);
        }
    }
    return (root / path).lexically_normal();
}

std::string localizeImageName(const std::filesystem::path& root,
                              const std::string& image,
                              const std::string& language) {
    if (image.empty() || language.empty()) {
        return image;
    }
    const std::string want = lower(language);
    if (want != "en" && want != "ja" && want != "zh" && want != "cn") {
        return image;
    }
    const auto slash = image.find_last_of("/\\");
    const std::string dir = slash == std::string::npos ? std::string{}
                                                        : image.substr(0, slash + 1);
    const std::string file = slash == std::string::npos ? image
                                                         : image.substr(slash + 1);
    const auto dot = file.find_last_of('.');
    if (dot == std::string::npos) {
        return image;
    }
    const std::string stem = file.substr(0, dot);
    const std::string ext = file.substr(dot);
    const auto underscore = stem.find_last_of('_');
    if (underscore == std::string::npos) {
        return image;
    }
    const std::string suffix = lower(stem.substr(underscore + 1));
    if (suffix != "en" && suffix != "ja" && suffix != "zh" && suffix != "cn") {
        return image;
    }
    if (suffix == want) {
        return image;
    }
    const std::string localized = dir + stem.substr(0, underscore + 1) + want + ext;
    std::error_code ec;
    if (std::filesystem::exists(root / localized, ec) && !ec) {
        return localized;
    }
    return image;
}

SongPackage loadSongPackage(const std::filesystem::path& root, const std::string& language) {
    SongPackage package;
    package.root = root;
    const auto manifestPath = root / "song.json";
    package.manifest = json::Value::parse(readTextFile(manifestPath));

    if (requireString(package.manifest, "format", "song.json") != "sr-song/1") {
        throw std::runtime_error("song.json: unsupported format (expected sr-song/1)");
    }
    package.id = requireString(package.manifest, "id", "song.json");

    if (const auto* title = package.manifest.find("title"); title != nullptr && title->isObject()) {
        package.titles = stringMap(*title);
    }
    if (const auto* subtitle = package.manifest.find("subtitle"); subtitle != nullptr && subtitle->isObject()) {
        package.subtitles = stringMap(*subtitle);
    }
    if (const auto* artist = package.manifest.find("artist"); artist != nullptr && artist->isObject()) {
        package.artists = stringMap(*artist);
    }

    const auto* audio = package.manifest.find("audio");
    if (audio == nullptr || !audio->isObject()) {
        throw std::runtime_error("song.json: missing audio object");
    }
    package.audioFile = requireString(*audio, "file", "song.json/audio");
    package.tickRate = optionalInt(*audio, "tick_rate", kTickRate);
    package.offsetTicks = optionalInt(*audio, "offset_ticks", 0);
    package.samplesDir = optionalString(package.manifest, "samples", "samples");

    const auto* charts = package.manifest.find("charts");
    if (charts == nullptr || !charts->isObject()) {
        throw std::runtime_error("song.json: missing charts object");
    }
    for (const auto& [key, value] : charts->object) {
        if (value.isString() && !value.string.empty()) {
            package.charts[lower(key)] = value.string;
        }
    }
    const auto hard = package.charts.find("hard");
    if (hard == package.charts.end()) {
        throw std::runtime_error("song.json: charts.hard is required");
    }
    package.hardChart = hard->second;
    package.notes = loadChart(resolveInside(root, package.hardChart), package.tickRate);

    if (const auto* lyrics = package.manifest.find("lyrics"); lyrics != nullptr && lyrics->isObject()) {
        package.lyricsFiles = stringMap(*lyrics);
        for (const auto& [lang, file] : package.lyricsFiles) {
            if (!file.empty()) {
                package.lyrics[lang] = loadLyrics(resolveInside(root, file), package.tickRate);
            }
        }
    }

    if (const auto* background = package.manifest.find("background"); background != nullptr && background->isObject()) {
        package.backgroundBase = optionalString(*background, "base", "");
        package.animeFile = optionalString(*background, "anime", "");
        if (!package.animeFile.empty()) {
            loadAnimeInto(resolveInside(root, package.animeFile), package);
        }
        package.backgroundBase =
            localizeImageName(root, package.backgroundBase, language);
        for (auto& cue : package.anime) {
            cue.image = localizeImageName(root, cue.image, language);
        }
        for (auto& group : package.backgroundGroups) {
            for (auto& imageName : group.images) {
                const std::string localized =
                    localizeImageName(root, "bg/" + imageName, language);
                if (localized != "bg/" + imageName) {
                    imageName = localized.substr(3);
                }
            }
        }
        for (auto& imageName : package.randomBackground.images) {
            const std::string localized =
                localizeImageName(root, "bg/" + imageName, language);
            if (localized != "bg/" + imageName) {
                imageName = localized.substr(3);
            }
        }
    }

    package.uiPack = optionalString(package.manifest, "ui_pack", "default");

    (void)language;
    return package;
}

ValidationReport validateSongPackage(const SongPackage& package) {
    ValidationReport report;
    const auto add = [&](bool error, std::string message) {
        report.issues.push_back(Issue{error, std::move(message)});
    };

    if (package.tickRate != kTickRate) {
        add(true, "tick_rate must be 88200");
    }
    if (package.notes.empty()) {
        add(false, "chart has no notes");
    }

    std::int64_t previousTick = -1;
    for (std::size_t i = 0; i < package.notes.size(); ++i) {
        const auto& note = package.notes[i];
        const std::string where = "note[" + std::to_string(i) + "]";

        if (note.tick < 0) {
            add(true, where + ": negative tick");
        }
        if (note.tick < previousTick) {
            add(false, where + ": notes are not sorted by tick");
        }
        previousTick = note.tick;

        const auto expected = static_cast<std::int64_t>(
            std::llround(note.time * static_cast<double>(package.tickRate)));
        if (std::llabs(expected - note.tick) > 1) {
            add(true, where + ": time/tick mismatch (" + std::to_string(note.time) +
                           " s vs " + std::to_string(note.tick) + " ticks)");
        }

        if (note.lane < -1 || note.lane > 29) {
            add(true, where + ": lane out of range 0..29");
        }
        if (note.key.empty() && note.lane < 0) {
            add(true, where + ": both key and lane are missing");
        }

        if (!note.sample.empty() && !hasSampleFile(package.root, package.samplesDir, note.sample)) {
            add(true, where + ": missing sample '" + note.sample + "'");
        }
    }

    const auto audioPath = resolveInside(package.root, package.audioFile);
    if (!std::filesystem::exists(audioPath)) {
        add(true, "missing audio file: " + package.audioFile);
    }

    for (const auto& [difficulty, file] : package.charts) {
        if (file.empty()) {
            continue;
        }
        const auto path = resolveInside(package.root, file);
        if (!std::filesystem::exists(path)) {
            add(true, "missing chart file for " + difficulty + ": " + file);
        }
    }

    for (const auto& [lang, file] : package.lyricsFiles) {
        if (file.empty()) {
            continue;
        }
        const auto path = resolveInside(package.root, file);
        if (!std::filesystem::exists(path)) {
            add(false, "missing lyrics file for " + lang + ": " + file);
        }
    }

    if (!package.backgroundBase.empty() &&
        !std::filesystem::exists(resolveInside(package.root, package.backgroundBase))) {
        add(false, "missing background base: " + package.backgroundBase);
    }
    if (!package.animeFile.empty() &&
        !std::filesystem::exists(resolveInside(package.root, package.animeFile))) {
        add(false, "missing anime file: " + package.animeFile);
    }
    for (const auto& image : package.randomBackground.images) {
        if (!std::filesystem::exists(package.root / "bg" / image)) {
            add(true, "missing random background image: bg/" + image);
        }
    }

    return report;
}

ValidationReport validateSongDirectory(const std::filesystem::path& root, const std::string& language) {
    ValidationReport report;
    try {
        const SongPackage package = loadSongPackage(root, language);
        report = validateSongPackage(package);
    } catch (const std::exception& e) {
        report.issues.push_back(Issue{true, e.what()});
    }
    return report;
}

} // namespace sr::format
