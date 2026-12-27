#include "import/song_import.h"

#include "core/chart.h"
#include "core/hypack.h"
#include "core/json.h"
#include "core/songmeta.h"

#include "miniz.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sr::import {
namespace {

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

std::string trim(std::string value) {
    auto isSpace = [](unsigned char c) { return std::isspace(c) != 0; };
    value.erase(value.begin(), std::find_if_not(value.begin(), value.end(), isSpace));
    value.erase(std::find_if_not(value.rbegin(), value.rend(), isSpace).base(), value.end());
    return value;
}

std::string csvEscape(const std::string& value) {
    if (value.find_first_of(",\"\r\n") == std::string::npos) {
        return value;
    }
    std::string out = "\"";
    for (char c : value) {
        if (c == '"') {
            out.push_back('"');
        }
        out.push_back(c);
    }
    out.push_back('"');
    return out;
}

std::string formatSeconds(double seconds) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(6) << seconds;
    return out.str();
}

void writeText(const std::filesystem::path& path, const std::string& text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        throw std::runtime_error("cannot write " + path.string());
    }
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out) {
        throw std::runtime_error("cannot write " + path.string());
    }
}

void writeBinary(const std::filesystem::path& path, const std::vector<std::uint8_t>& data) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        throw std::runtime_error("cannot write " + path.string());
    }
    if (!data.empty()) {
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    if (!out) {
        throw std::runtime_error("cannot write " + path.string());
    }
}

void copyFile(const std::filesystem::path& from, const std::filesystem::path& to) {
    std::filesystem::create_directories(to.parent_path());
    std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing);
}

std::filesystem::path findSongDir(const std::filesystem::path& gameDir, const std::string& songId) {
    const std::filesystem::path asPath(songId);
    if (std::filesystem::exists(asPath / "Song.pak")) {
        return asPath;
    }
    if (!gameDir.empty()) {
        const auto direct = gameDir / songId;
        if (std::filesystem::exists(direct / "Song.pak")) {
            return direct;
        }
        const auto nested = gameDir / "Song" / songId;
        if (std::filesystem::exists(nested / "Song.pak")) {
            return nested;
        }
    }
    throw std::runtime_error("Song.pak not found for " + songId + " under " +
                             (gameDir.empty() ? std::string("<direct path>") : gameDir.string()));
}

std::string pickBackground(const HyPack& pack, const std::string& language) {
    // bg00/01 are the in-game BGANIM frames; songbg_* is the title card.
    // Prefer the first gameplay frame so a static preview is useful even
    // before the BGANIM timeline is imported.
    std::vector<std::string> candidates = {
        "bg00.png",
        "01.png",
        "bg01.png",
        "songbg_" + lower(language) + ".png",
        "songbg_en.png",
        "songbg_ja.png",
        "songbg_zh.png",
        "songbg_cn.png",
    };
    for (const auto& name : candidates) {
        if (pack.find(name) != nullptr) {
            return "bg/" + name;
        }
    }
    return {};
}

json::Value languageMap(const std::map<std::string, std::vector<std::string>>& sections,
                        std::size_t index) {
    json::Value result = json::Value::makeObject();
    for (const auto& [language, lines] : sections) {
        if (lines.size() > index && !lines[index].empty()) {
            result[lower(language)] = json::Value::makeString(lines[index]);
        }
    }
    return result;
}

const std::vector<std::string>* preferredSection(const SongId& id) {
    for (const char* language : {"EN", "JA", "ZH", "CN"}) {
        const auto it = id.sections.find(language);
        if (it != id.sections.end() && !it->second.empty()) {
            return &it->second;
        }
    }
    if (!id.sections.empty()) {
        return &id.sections.begin()->second;
    }
    return nullptr;
}

std::string readPackText(const HyPack& pack, const std::string& name) {
    for (const auto& entry : pack.entries()) {
        if (lower(entry.name) == lower(name)) {
            const auto bytes = pack.read(entry);
            return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        }
    }
    return {};
}

std::vector<std::string> expandFramePattern(const std::string& pattern) {
    std::vector<std::string> images;
    const auto open = pattern.find('[');
    const auto dash = pattern.find('-', open == std::string::npos ? 0 : open);
    const auto close = pattern.find(']', dash == std::string::npos ? 0 : dash);
    if (open == std::string::npos || dash == std::string::npos || close == std::string::npos) {
        images.push_back(pattern);
        return images;
    }
    const std::string prefix = pattern.substr(0, open);
    const std::string suffix = pattern.substr(close + 1);
    int first = 0;
    int last = 0;
    try {
        first = std::stoi(pattern.substr(open + 1, dash - open - 1));
        last = std::stoi(pattern.substr(dash + 1, close - dash - 1));
    } catch (...) {
        images.push_back(pattern);
        return images;
    }
    const int width = static_cast<int>(dash - open - 1);
    for (int i = first; i <= last; ++i) {
        std::ostringstream name;
        name << prefix << std::setw(width) << std::setfill('0') << i << suffix;
        images.push_back(name.str());
    }
    return images;
}

struct MouthSpec {
    std::string file;
    int cellW = 0;
    int cellH = 0;
    bool loop = true;
    std::vector<int> frames;
    std::vector<int> durationMs;
};

MouthSpec parseKuchi(const std::string& text) {
    MouthSpec spec;
    std::istringstream stream(text);
    std::string line;
    bool sawHeader = false;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const auto comment = line.find("//");
        if (comment != std::string::npos) {
            line.erase(comment);
        }
        line.erase(line.begin(), std::find_if_not(line.begin(), line.end(), [](unsigned char c) {
            return std::isspace(c) != 0;
        }));
        line.erase(std::find_if_not(line.rbegin(), line.rend(), [](unsigned char c) {
            return std::isspace(c) != 0;
        }).base(), line.end());
        if (line.empty()) {
            continue;
        }
        std::vector<std::string> fields;
        std::string field;
        std::istringstream row(line);
        while (std::getline(row, field, ',')) {
            field.erase(field.begin(), std::find_if_not(field.begin(), field.end(), [](unsigned char c) {
                return std::isspace(c) != 0;
            }));
            field.erase(std::find_if_not(field.rbegin(), field.rend(), [](unsigned char c) {
                return std::isspace(c) != 0;
            }).base(), field.end());
            fields.push_back(field);
        }
        if (!sawHeader) {
            if (fields.size() >= 3) {
                spec.file = fields[0];
                spec.cellW = std::stoi(fields[1]);
                spec.cellH = std::stoi(fields[2]);
                spec.loop = fields.size() < 4 || lower(fields[3]) != "off";
                sawHeader = true;
            }
            continue;
        }
        if (fields.size() < 2) {
            continue;
        }
        try {
            spec.frames.push_back(std::stoi(fields[0]));
        } catch (...) {
            continue;
        }
        int duration = 266;
        if (fields[1].size() > 1 && (fields[1][0] == 'S' || fields[1][0] == 's')) {
            try {
                duration = std::stoi(fields[1].substr(1));
            } catch (...) {
                duration = 266;
            }
        }
        spec.durationMs.push_back(duration);
    }
    return spec;
}

json::Value buildAnime(const std::vector<AnimeEvent>& events,
                       const std::function<std::string(const std::string&)>& readText) {
    std::map<std::string, std::string> images;
    struct GroupSpec {
        std::vector<std::string> images;
        std::vector<int> extra;
    };
    std::map<int, GroupSpec> groups;
    std::map<int, MouthSpec> mouths;
    int characterX = 0;
    int characterY = 0;

    for (const auto& event : events) {
        if (event.section != "Load" || event.args.empty()) {
            continue;
        }
        if (event.command == "BGPIC" && event.args.size() >= 2) {
            const std::string image = lower(trim(event.args[1]));
            // LinOuyang editor random-background marker: BGPIC, 0, random[, sec]
            // is handled separately as random_background, not a real image.
            if (image == "random" || image == "rand") {
                continue;
            }
            images[event.args[0]] = event.args[1];
        } else if (event.command == "BGANIM" && event.args.size() >= 2) {
            GroupSpec& spec = groups[std::stoi(event.args[0])];
            spec.images = expandFramePattern(event.args[1]);
            spec.extra.clear();
            for (std::size_t i = 2; i < event.args.size(); ++i) {
                try {
                    spec.extra.push_back(std::stoi(event.args[i]));
                } catch (const std::exception&) {
                }
            }
        } else if (event.command == "ECHAR00" && event.args.size() >= 2) {
            const std::string text = readText ? readText(event.args[1]) : std::string{};
            MouthSpec spec = parseKuchi(text);
            if (!spec.file.empty()) {
                mouths[std::stoi(event.args[0])] = std::move(spec);
            }
        }
    }
    for (const auto& event : events) {
        if (event.command == "POS00" && event.args.size() >= 2) {
            characterX = std::stoi(event.args[0]);
            characterY = std::stoi(event.args[1]);
        }
    }

    json::Value array = json::Value::makeArray();
    json::Value characterEvents = json::Value::makeArray();
    // The retail script consumes timed commands as a single cursor in file
    // order. An out-of-order line (e.g. SR09 `T98.000 BGANIM,3,0` after
    // `T98.300 CHAR00,0`) therefore cannot fire until the cursor passes the
    // later preceding line. Normalize exported trigger times accordingly.
    double orderedTime = 0.0;
    for (const auto& event : events) {
        if (!event.hasTime) {
            continue;
        }
        orderedTime = std::max(orderedTime, event.time);
        const double effectiveTime = orderedTime;
        if (event.command == "BGPIC" && event.args.size() >= 2) {
            const auto image = images.find(event.args[0]);
            if (image == images.end()) {
                continue;
            }
            json::Value cue = json::Value::makeObject();
            cue["time"] = json::Value::makeNumber(effectiveTime);
            cue["type"] = json::Value::makeString("bgpic");
            cue["image"] = json::Value::makeString("bg/" + image->second);
            cue["transition"] = json::Value::makeNumber(std::stoi(event.args[1]));
            array.array.push_back(std::move(cue));
        } else if (event.command == "BGANIM" && event.args.size() >= 2) {
            json::Value cue = json::Value::makeObject();
            cue["time"] = json::Value::makeNumber(effectiveTime);
            cue["type"] = json::Value::makeString("bganim");
            cue["group"] = json::Value::makeNumber(std::stoi(event.args[0]));
            cue["transition"] = json::Value::makeNumber(std::stoi(event.args[1]));
            array.array.push_back(std::move(cue));
        } else if (event.command == "CHAR00" && !event.args.empty()) {
            json::Value cue = json::Value::makeObject();
            cue["time"] = json::Value::makeNumber(effectiveTime);
            cue["group"] = json::Value::makeNumber(std::stoi(event.args[0]));
            cue["transition"] = json::Value::makeNumber(
                event.args.size() >= 2 ? std::stoi(event.args[1]) : 0);
            characterEvents.array.push_back(std::move(cue));
        }
    }

    json::Value groupArray = json::Value::makeArray();
    for (const auto& [id, spec] : groups) {
        json::Value group = json::Value::makeObject();
        group["id"] = json::Value::makeNumber(id);
        json::Value imagesArray = json::Value::makeArray();
        for (const auto& image : spec.images) {
            imagesArray.array.push_back(json::Value::makeString(image));
        }
        group["images"] = std::move(imagesArray);
        if (!spec.extra.empty()) {
            json::Value extraArray = json::Value::makeArray();
            for (int value : spec.extra) {
                extraArray.array.push_back(json::Value::makeNumber(value));
            }
            group["extra"] = std::move(extraArray);
        }
        groupArray.array.push_back(std::move(group));
    }

    json::Value mouthArray = json::Value::makeArray();
    for (const auto& [id, spec] : mouths) {
        json::Value mouth = json::Value::makeObject();
        mouth["id"] = json::Value::makeNumber(id);
        mouth["file"] = json::Value::makeString("bg/" + spec.file);
        json::Value cell = json::Value::makeArray();
        cell.array.push_back(json::Value::makeNumber(spec.cellW));
        cell.array.push_back(json::Value::makeNumber(spec.cellH));
        mouth["cell"] = std::move(cell);
        mouth["loop"] = json::Value::makeBool(spec.loop);
        json::Value frames = json::Value::makeArray();
        for (std::size_t i = 0; i < spec.frames.size(); ++i) {
            json::Value frame = json::Value::makeObject();
            frame["index"] = json::Value::makeNumber(spec.frames[i]);
            frame["duration_ms"] = json::Value::makeNumber(
                i < spec.durationMs.size() ? spec.durationMs[i] : 266);
            frames.array.push_back(std::move(frame));
        }
        mouth["frames"] = std::move(frames);
        mouthArray.array.push_back(std::move(mouth));
    }

    json::Value character = json::Value::makeObject();
    json::Value position = json::Value::makeObject();
    position["x"] = json::Value::makeNumber(characterX);
    position["y"] = json::Value::makeNumber(characterY);
    character["position"] = std::move(position);
    character["mouths"] = std::move(mouthArray);
    character["events"] = std::move(characterEvents);

    json::Value root = json::Value::makeObject();
    root["format"] = json::Value::makeString("sr-anime/1");
    root["groups"] = std::move(groupArray);
    root["events"] = std::move(array);
    root["character"] = std::move(character);
    return root;
}

bool isImageName(const std::string& name) {
    const std::string ext = lower(std::filesystem::path(name).extension().string());
    return ext == ".png" || ext == ".bmp" || ext == ".jpg" || ext == ".jpeg" ||
           ext == ".webp" || ext == ".gif" || ext == ".tga" || ext == ".pcx";
}

json::Value buildMenuArt(const HyPack& pack) {
    struct Category {
        const char* key;
        const char* prefix;
    };
    const Category categories[] = {
        {"title", "songtitle"},
        {"data", "songdata"},
        {"name", "songname"},
        {"background", "songbg"},
    };
    const char* languages[] = {"cn", "en", "ja", "zh"};
    const char* extensions[] = {".png", ".bmp", ".jpg", ".jpeg"};
    json::Value result = json::Value::makeObject();
    for (const auto& category : categories) {
        json::Value entries = json::Value::makeObject();
        for (const char* language : languages) {
            const std::string wantedPrefix =
                std::string(category.prefix) + "_" + language;
            for (const auto& entry : pack.entries()) {
                const std::string entryLower = lower(entry.name);
                const std::string entryExt =
                    lower(std::filesystem::path(entryLower).extension().string());
                bool extOk = false;
                for (const char* ext : extensions) {
                    if (entryExt == ext) {
                        extOk = true;
                        break;
                    }
                }
                if (!extOk || entryLower.rfind(wantedPrefix, 0) != 0 ||
                    entryLower.size() != wantedPrefix.size() + entryExt.size()) {
                    continue;
                }
                entries[language] = json::Value::makeString("bg/" + entry.name);
                break;
            }
        }
        result[category.key] = std::move(entries);
    }
    return result;
}

} // namespace

ImportResult importSong(const ImportOptions& options) {
    ImportResult result;
    const auto songDir = findSongDir(options.gameDir, options.songId);
    const auto songPakPath = songDir / "Song.pak";
    const auto keyPakPath = songDir / "Key.pak";
    const auto audioPath = songDir / "song.ogg";
    if (!std::filesystem::exists(keyPakPath)) {
        throw std::runtime_error("Key.pak not found: " + keyPakPath.string());
    }
    if (!std::filesystem::exists(audioPath)) {
        throw std::runtime_error("song.ogg not found: " + audioPath.string());
    }

    const HyPack songPak = HyPack::open(songPakPath);
    const HyPack keyPak = HyPack::open(keyPakPath);
    const auto chartBytes = songPak.read("song.txt");
    const Chart chart = parseChart(chartBytes, Difficulty::Hard);

    std::string animeName = "Anime_" + lower(options.language) + ".txt";
    if (songPak.find(animeName) == nullptr) {
        animeName = "Anime_en.txt";
    }
    if (songPak.find(animeName) == nullptr) {
        animeName = "Anime_ja.txt";
    }
    const bool hasAnime = songPak.find(animeName) != nullptr;

    SongId songId;
    if (songPak.find("Song.ID") != nullptr) {
        songId = parseSongId(songPak.read("Song.ID"));
    }

    const auto out = options.outDir;
    std::filesystem::create_directories(out);
    result.songDir = out;

    std::map<std::string, std::ostringstream> lyricStreams;
    // `@` with empty language and text (`@,,`) is the retail global lyric
    // clear event: 0x451A8B calls 0x450B00 with the default empty entry,
    // which hides WordP for every language. Collect the languages first so
    // the clear row is emitted into each stream in chronological order.
    std::set<std::string> lyricLanguages;
    for (const auto& event : chart.events) {
        if (!event.isLyric) {
            continue;
        }
        std::string language = event.sample;
        if (!language.empty() && language.front() == '@') {
            language.erase(language.begin());
        }
        language = lower(language);
        if (!language.empty()) {
            lyricLanguages.insert(language);
        }
    }
    for (const auto& event : chart.events) {
        if (!event.isLyric) {
            continue;
        }
        std::string language = event.sample;
        if (!language.empty() && language.front() == '@') {
            language.erase(language.begin());
        }
        language = lower(language);
        const std::string row =
            std::to_string(event.timeWords) + "," +
            formatSeconds(static_cast<double>(event.timeWords) / 88200.0) + ",";
        if (language.empty()) {
            if (!event.lyric.empty()) {
                continue;
            }
            for (const auto& lang : lyricLanguages) {
                lyricStreams[lang] << row << csvEscape(event.lyric) << '\n';
                ++result.lyrics;
            }
            continue;
        }
        // Keep empty per-language lyric events too (e.g. @CN,,).
        lyricStreams[language] << row << csvEscape(event.lyric) << '\n';
        ++result.lyrics;
    }

    std::ostringstream chartOut;
    chartOut << "tick,time,sample,key,lane,auto\n";
    for (const auto& event : chart.events) {
        if (event.isLyric) {
            continue;
        }
        if (event.lane < 0 || event.sample.empty()) {
            ++result.skipped;
            continue;
        }
        chartOut << event.timeWords << ','
                 << formatSeconds(static_cast<double>(event.timeWords) / 88200.0) << ','
                 << csvEscape(event.sample) << ','
                 << csvEscape(event.key) << ",,\n";
        ++result.notes;
    }

    writeText(out / "chart" / "hard.csv", chartOut.str());

    json::Value lyricsMap = json::Value::makeObject();
    for (auto& [language, stream] : lyricStreams) {
        const std::string relative = "lyrics/" + language + ".csv";
        writeText(out / relative, "tick,time,text\n" + stream.str());
        lyricsMap[language] = json::Value::makeString(relative);
    }

    json::Value manifest = json::Value::makeObject();
    manifest["format"] = json::Value::makeString("sr-song/1");
    manifest["id"] = json::Value::makeString(songId.code.empty() ? options.songId : songId.code);
    manifest["title"] = languageMap(songId.sections, 0);
    manifest["subtitle"] = languageMap(songId.sections, 1);

    json::Value artist = json::Value::makeObject();
    if (const auto* section = preferredSection(songId)) {
        const char* keys[] = {"vocal", "lyricist", "composer", "arranger"};
        for (std::size_t i = 0; i < 4; ++i) {
            if (section->size() > i + 2 && !(*section)[i + 2].empty()) {
                artist[keys[i]] = json::Value::makeString((*section)[i + 2]);
            }
        }
    }
    manifest["artist"] = std::move(artist);

    json::Value audio = json::Value::makeObject();
    audio["file"] = json::Value::makeString("audio/song.ogg");
    audio["tick_rate"] = json::Value::makeNumber(88200);
    audio["offset_ticks"] = json::Value::makeNumber(0);
    manifest["audio"] = std::move(audio);

    json::Value charts = json::Value::makeObject();
    charts["hard"] = json::Value::makeString("chart/hard.csv");
    charts["normal"] = json::Value::makeNull();
    charts["easy"] = json::Value::makeNull();
    manifest["charts"] = std::move(charts);

    json::Value derive = json::Value::makeObject();
    derive["normal"] = json::Value::makeString("original");
    derive["easy"] = json::Value::makeString("original");
    manifest["derive"] = std::move(derive);

    manifest["samples"] = json::Value::makeString("samples");
    manifest["lyrics"] = std::move(lyricsMap);
    manifest["ui_pack"] = json::Value::makeString("default");

    json::Value background = json::Value::makeObject();
    background["base"] = json::Value::makeString(pickBackground(songPak, options.language));
    background["anime"] = json::Value::makeString(hasAnime ? "bg/anime.json" : "");
    manifest["background"] = std::move(background);
    manifest["menu_art"] = buildMenuArt(songPak);

    writeText(out / "song.json", manifest.dump(2) + "\n");

    copyFile(audioPath, out / "audio" / "song.ogg");

    for (const auto& entry : keyPak.entries()) {
        writeBinary(out / "samples" / entry.name, keyPak.read(entry));
        ++result.samples;
    }

    for (const auto& entry : songPak.entries()) {
        if (isImageName(entry.name)) {
            writeBinary(out / "bg" / entry.name, songPak.read(entry));
            ++result.images;
        } else {
            // Keep the complete raw source entries (song.txt, Song.ID,
            // Anime_*.txt, etc.) beside the neutral derived files. Runtime
            // never reads this directory or any .pak.
            writeBinary(out / "source" / entry.name, songPak.read(entry));
            ++result.sourceFiles;
        }
    }

    if (hasAnime) {
        const auto events = parseAnime(songPak.read(animeName));
        const auto anime = buildAnime(events, [&](const std::string& name) {
            return readPackText(songPak, name);
        });
        writeText(out / "bg" / "anime.json", anime.dump(2) + "\n");
    }

    return result;
}

namespace {

std::vector<std::uint8_t> readFileBytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        throw std::runtime_error("cannot open " + path.string());
    }
    const auto size = static_cast<std::size_t>(in.tellg());
    in.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> data(size);
    if (size != 0 &&
        !in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size))) {
        throw std::runtime_error("cannot read " + path.string());
    }
    return data;
}

std::string bytesToText(const std::vector<std::uint8_t>& bytes) {
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

class TempDir {
public:
    TempDir() = default;
    explicit TempDir(std::filesystem::path path) : path_(std::move(path)) {}
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    TempDir(TempDir&& other) noexcept : path_(std::move(other.path_)) {}
    TempDir& operator=(TempDir&& other) noexcept {
        if (this != &other) {
            reset();
            path_ = std::move(other.path_);
        }
        return *this;
    }
    ~TempDir() { reset(); }
    const std::filesystem::path& path() const { return path_; }
    void reset() {
        if (!path_.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(path_, ec);
            path_.clear();
        }
    }
private:
    std::filesystem::path path_;
};

std::filesystem::path extractEditorZip(const std::filesystem::path& zipPath) {
    const auto bytes = readFileBytes(zipPath);
    if (bytes.size() < 4) {
        throw std::runtime_error("zip is too small: " + zipPath.string());
    }
    mz_zip_archive zip{};
    if (!mz_zip_reader_init_mem(&zip, bytes.data(), bytes.size(), 0)) {
        throw std::runtime_error("invalid zip: " + zipPath.string());
    }
    struct ZipGuard {
        mz_zip_archive* zip;
        ~ZipGuard() { mz_zip_reader_end(zip); }
    } guard{&zip};

    const auto stamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    std::random_device rd;
    std::filesystem::path temp;
    std::error_code ec;
    for (int attempt = 0; attempt < 100; ++attempt) {
        temp = std::filesystem::temp_directory_path() /
               ("srimport-" + std::to_string(stamp) + "-" + std::to_string(rd()));
        if (!std::filesystem::exists(temp, ec)) {
            break;
        }
    }
    if (!std::filesystem::create_directories(temp, ec) && ec) {
        throw std::runtime_error("cannot create temp dir: " + temp.string());
    }

    try {
        const mz_uint count = mz_zip_reader_get_num_files(&zip);
        for (mz_uint i = 0; i < count; ++i) {
            mz_zip_archive_file_stat stat{};
            if (!mz_zip_reader_file_stat(&zip, i, &stat)) {
                continue;
            }
            std::string name(stat.m_filename != nullptr ? stat.m_filename : "");
            std::replace(name.begin(), name.end(), '\\', '/');
            if (name.empty() || stat.m_is_directory || name.back() == '/') {
                continue;
            }
            if (name.rfind("./", 0) == 0) {
                name.erase(0, 2);
            }
            std::vector<std::string> parts;
            bool safe = true;
            std::size_t start = 0;
            while (start <= name.size()) {
                const auto slash = name.find('/', start);
                std::string part = name.substr(
                    start, slash == std::string::npos ? std::string::npos : slash - start);
                if (slash == std::string::npos) {
                    start = name.size() + 1;
                } else {
                    start = slash + 1;
                }
                if (part.empty() || part == ".") {
                    continue;
                }
                if (part == ".." || part.find(':') != std::string::npos ||
                    part == "__MACOSX" || part == ".DS_Store") {
                    safe = false;
                    break;
                }
                parts.push_back(std::move(part));
            }
            if (!safe || parts.empty()) {
                continue;
            }
            std::filesystem::path relative;
            for (const auto& part : parts) {
                relative /= part;
            }
            std::size_t size = 0;
            void* ptr = mz_zip_reader_extract_to_heap(&zip, i, &size, 0);
            if (ptr == nullptr) {
                throw std::runtime_error("zip extract failed: " + name);
            }
            std::vector<std::uint8_t> data(
                static_cast<const std::uint8_t*>(ptr),
                static_cast<const std::uint8_t*>(ptr) + size);
            mz_free(ptr);
            writeBinary(temp / relative, data);
        }
    } catch (...) {
        std::error_code removeEc;
        std::filesystem::remove_all(temp, removeEc);
        throw;
    }
    return temp;
}

std::filesystem::path findEditorSongRoot(const std::filesystem::path& start) {
    if (std::filesystem::exists(start / "song.txt")) {
        return start;
    }
    std::vector<std::filesystem::path> candidates;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(start, ec)) {
        if (entry.is_directory() &&
            std::filesystem::exists(entry.path() / "song.txt")) {
            candidates.push_back(entry.path());
        }
    }
    std::sort(candidates.begin(), candidates.end());
    if (candidates.size() == 1) {
        return candidates[0];
    }
    if (candidates.empty()) {
        throw std::runtime_error("song.txt not found under " + start.string());
    }
    throw std::runtime_error("multiple candidate song directories under " + start.string());
}

std::vector<std::filesystem::path> filesInDir(const std::filesystem::path& dir,
                                              bool recursive) {
    std::vector<std::filesystem::path> files;
    if (!std::filesystem::is_directory(dir)) {
        return files;
    }
    std::error_code ec;
    if (recursive) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(dir, ec)) {
            if (entry.is_regular_file()) {
                files.push_back(entry.path());
            }
        }
    } else {
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (entry.is_regular_file()) {
                files.push_back(entry.path());
            }
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

std::vector<std::filesystem::path> editorStageDirs(const std::filesystem::path& root) {
    std::vector<std::filesystem::path> dirs;
    for (const char* name : {"Song", "Event", "Event2", "Event3", "Event4"}) {
        const auto dir = root / name;
        if (std::filesystem::is_directory(dir)) {
            dirs.push_back(dir);
        }
    }
    return dirs;
}

std::string uniqueSourceName(const std::filesystem::path& source,
                             std::set<std::string>& used) {
    std::string name = source.filename().string();
    const auto dot = name.find_last_of('.');
    const std::string stem = dot == std::string::npos ? name : name.substr(0, dot);
    const std::string ext = dot == std::string::npos ? std::string{} : name.substr(dot);
    std::string candidate = name;
    int index = 2;
    while (!used.insert(lower(candidate)).second) {
        candidate = stem + "_" + std::to_string(index++) + ext;
    }
    return candidate;
}

json::Value buildMenuArtFromNames(const std::map<std::string, std::string>& imagesLower) {
    struct Category {
        const char* key;
        const char* prefix;
    };
    const Category categories[] = {
        {"title", "songtitle"},
        {"data", "songdata"},
        {"name", "songname"},
        {"background", "songbg"},
    };
    const char* languages[] = {"cn", "en", "ja", "zh"};
    const char* extensions[] = {".png", ".bmp", ".jpg", ".jpeg", ".webp"};
    json::Value result = json::Value::makeObject();
    for (const auto& category : categories) {
        json::Value entries = json::Value::makeObject();
        for (const char* language : languages) {
            const std::string wanted =
                std::string(category.prefix) + "_" + language;
            for (const char* ext : extensions) {
                const auto it = imagesLower.find(wanted + ext);
                if (it != imagesLower.end()) {
                    entries[language] = json::Value::makeString("bg/" + it->second);
                    break;
                }
            }
        }
        result[category.key] = std::move(entries);
    }
    return result;
}

} // namespace

ImportResult importEditorSong(const ImportOptions& options) {
    ImportResult result;
    const std::filesystem::path input = options.editorSongPath;
    if (input.empty()) {
        throw std::runtime_error("editor song path is empty");
    }

    TempDir temp;
    std::filesystem::path sourceRoot;
    if (std::filesystem::is_directory(input)) {
        sourceRoot = findEditorSongRoot(input);
    } else if (std::filesystem::is_regular_file(input)) {
        if (lower(input.extension().string()) != ".zip") {
            throw std::runtime_error("editor song input must be a directory or .zip: " +
                                     input.string());
        }
        temp = TempDir(extractEditorZip(input));
        sourceRoot = findEditorSongRoot(temp.path());
    } else {
        throw std::runtime_error("editor song not found: " + input.string());
    }

    const auto chartPath = sourceRoot / "song.txt";
    if (!std::filesystem::is_regular_file(chartPath)) {
        throw std::runtime_error("song.txt not found under " + sourceRoot.string());
    }
    const auto audioPath = sourceRoot / "song.ogg";
    if (!std::filesystem::is_regular_file(audioPath)) {
        throw std::runtime_error("song.ogg not found under " + sourceRoot.string() +
                                 " (editor export must contain song.ogg)");
    }

    std::string id = options.editorId;
    if (id.empty()) {
        if (std::filesystem::is_regular_file(input) &&
            lower(input.extension().string()) == ".zip") {
            id = input.stem().string();
        } else {
            id = sourceRoot.filename().string();
        }
    }
    if (id.empty()) {
        id = "EDITOR";
    }

    const auto out = options.outDir;
    std::filesystem::create_directories(out);
    result.songDir = out;

    // Chart + lyrics (same song.txt parser as the retail importer).
    const auto chartBytes = readFileBytes(chartPath);
    const Chart chart = parseChart(chartBytes, Difficulty::Hard);
    std::map<std::string, std::ostringstream> lyricStreams;
    std::set<std::string> lyricLanguages;
    for (const auto& event : chart.events) {
        if (!event.isLyric) {
            continue;
        }
        std::string language = event.sample;
        if (!language.empty() && language.front() == '@') {
            language.erase(language.begin());
        }
        language = lower(language);
        if (!language.empty()) {
            lyricLanguages.insert(language);
        }
    }
    for (const auto& event : chart.events) {
        if (!event.isLyric) {
            continue;
        }
        std::string language = event.sample;
        if (!language.empty() && language.front() == '@') {
            language.erase(language.begin());
        }
        language = lower(language);
        const std::string row =
            std::to_string(event.timeWords) + "," +
            formatSeconds(static_cast<double>(event.timeWords) / 88200.0) + ",";
        if (language.empty()) {
            if (!event.lyric.empty()) {
                continue;
            }
            for (const auto& lang : lyricLanguages) {
                lyricStreams[lang] << row << csvEscape(event.lyric) << '\n';
                ++result.lyrics;
            }
            continue;
        }
        lyricStreams[language] << row << csvEscape(event.lyric) << '\n';
        ++result.lyrics;
    }
    std::ostringstream chartOut;
    chartOut << "tick,time,sample,key,lane,auto\n";
    for (const auto& event : chart.events) {
        if (event.isLyric) {
            continue;
        }
        if (event.lane < 0 || event.sample.empty()) {
            ++result.skipped;
            continue;
        }
        chartOut << event.timeWords << ','
                 << formatSeconds(static_cast<double>(event.timeWords) / 88200.0) << ','
                 << csvEscape(event.sample) << ','
                 << csvEscape(event.key) << ",,\n";
        ++result.notes;
    }
    writeText(out / "chart" / "hard.csv", chartOut.str());

    json::Value lyricsMap = json::Value::makeObject();
    for (auto& [language, stream] : lyricStreams) {
        const std::string relative = "lyrics/" + language + ".csv";
        writeText(out / relative, "tick,time,text\n" + stream.str());
        lyricsMap[language] = json::Value::makeString(relative);
    }

    // Song.ID (minimal editor-generated Song.ID is accepted; missing fields stay empty).
    SongId songId;
    const auto songIdPath = sourceRoot / "Song.ID";
    if (std::filesystem::is_regular_file(songIdPath)) {
        songId = parseSongId(readFileBytes(songIdPath));
    }
    json::Value titles = languageMap(songId.sections, 0);
    if (titles.object.empty()) {
        titles[lower(options.language.empty() ? "en" : options.language)] =
            json::Value::makeString(id);
    }
    json::Value subtitles = languageMap(songId.sections, 1);
    json::Value artist = json::Value::makeObject();
    if (const auto* section = preferredSection(songId)) {
        const char* keys[] = {"vocal", "lyricist", "composer", "arranger"};
        for (std::size_t i = 0; i < 4; ++i) {
            if (section->size() > i + 2 && !(*section)[i + 2].empty()) {
                artist[keys[i]] = json::Value::makeString((*section)[i + 2]);
            }
        }
    }

    // Samples: Key/*.ogg
    for (const auto& file : filesInDir(sourceRoot / "Key", false)) {
        const std::string ext = lower(file.extension().string());
        if (ext != ".ogg" && ext != ".wav" && ext != ".flac" && ext != ".mp3") {
            continue;
        }
        copyFile(file, out / "samples" / file.filename());
        ++result.samples;
    }

    // Copy audio.
    copyFile(audioPath, out / "audio" / "song.ogg");

    // Copy original performance images (Song/ + Event*/) and optional Bg/ pool.
    const auto stageDirs = editorStageDirs(sourceRoot);
    std::map<std::string, std::string> imagesLower; // lower target name -> target name
    std::vector<std::string> songImages;
    std::vector<std::string> bgPool;
    auto addImage = [&](const std::filesystem::path& file) -> std::string {
        std::string base = file.filename().string();
        std::string key = lower(base);
        const auto existing = imagesLower.find(key);
        if (existing != imagesLower.end()) {
            const auto existingPath = out / "bg" / existing->second;
            if (std::filesystem::is_regular_file(existingPath)) {
                try {
                    if (readFileBytes(existingPath) == readFileBytes(file)) {
                        return existing->second;
                    }
                } catch (const std::exception&) {
                }
            }
            const auto dot = base.find_last_of('.');
            const std::string stem = dot == std::string::npos ? base : base.substr(0, dot);
            const std::string ext = dot == std::string::npos ? std::string{} : base.substr(dot);
            std::string candidate;
            int index = 2;
            do {
                candidate = stem + "_" + std::to_string(index++) + ext;
                key = lower(candidate);
            } while (imagesLower.find(key) != imagesLower.end());
            base = std::move(candidate);
        }
        writeBinary(out / "bg" / base, readFileBytes(file));
        imagesLower[key] = base;
        ++result.images;
        return base;
    };

    std::set<std::string> seenSongImage;
    for (const auto& dir : stageDirs) {
        for (const auto& file : filesInDir(dir, true)) {
            if (!isImageName(file.filename().string())) {
                continue;
            }
            const std::string lowerBase = lower(file.filename().string());
            if (!seenSongImage.insert(lowerBase).second) {
                continue;
            }
            const std::string target = addImage(file);
            if (std::find(songImages.begin(), songImages.end(), target) == songImages.end()) {
                songImages.push_back(target);
            }
        }
    }
    for (const auto& file : filesInDir(sourceRoot / "Bg", true)) {
        if (!isImageName(file.filename().string())) {
            continue;
        }
        const std::string target = addImage(file);
        bgPool.push_back(target);
    }

    // Copy loose raw text files into source/.
    std::set<std::string> sourceNames;
    auto addSourceText = [&](const std::filesystem::path& file) {
        if (!std::filesystem::is_regular_file(file)) {
            return;
        }
        const std::string name = uniqueSourceName(file, sourceNames);
        writeBinary(out / "source" / name, readFileBytes(file));
        ++result.sourceFiles;
    };
    addSourceText(chartPath);
    addSourceText(songIdPath);
    for (const auto& dir : stageDirs) {
        for (const auto& file : filesInDir(dir, true)) {
            if (!isImageName(file.filename().string())) {
                addSourceText(file);
            }
        }
    }

    // Locate Anime script (Song/ first, then Event*).
    const std::string language = lower(options.language.empty() ? "en" : options.language);
    std::vector<std::string> animeNames = {
        "Anime_" + language + ".txt",
        "Anime_en.txt",
        "Anime_ja.txt",
        "Anime_zh.txt",
        "Anime_cn.txt",
        "Anime.txt",
    };
    std::filesystem::path animePath;
    for (const auto& dir : stageDirs) {
        for (const auto& name : animeNames) {
            if (std::filesystem::is_regular_file(dir / name)) {
                animePath = dir / name;
                break;
            }
        }
        if (!animePath.empty()) {
            break;
        }
    }

    std::string backgroundBase;
    const std::vector<std::string> baseCandidates = {
        "bg00.png", "01.png", "bg01.png",
        "songbg_" + language + ".png",
        "songbg_en.png", "songbg_ja.png", "songbg_zh.png", "songbg_cn.png",
    };
    for (const auto& candidate : baseCandidates) {
        const auto it = imagesLower.find(lower(candidate));
        if (it != imagesLower.end()) {
            backgroundBase = "bg/" + it->second;
            break;
        }
    }
    if (backgroundBase.empty() && !songImages.empty()) {
        backgroundBase = "bg/" + songImages.front();
    } else if (backgroundBase.empty() && !bgPool.empty()) {
        backgroundBase = "bg/" + bgPool.front();
    }

    bool hasAnime = false;
    bool randomBackground = false;
    if (!animePath.empty()) {
        hasAnime = true;
        const auto animeBytes = readFileBytes(animePath);
        const auto events = parseAnime(animeBytes);
        bool randomMarker = false;
        double intervalSeconds = 20.0;
        for (const auto& event : events) {
            if (event.section == "Load" && event.command == "BGPIC" &&
                event.args.size() >= 2 && trim(event.args[0]) == "0") {
                const std::string value = lower(trim(event.args[1]));
                if (value == "random" || value == "rand") {
                    randomMarker = true;
                    if (event.args.size() >= 3) {
                        try {
                            intervalSeconds = std::stod(trim(event.args[2]));
                        } catch (const std::exception&) {
                            intervalSeconds = 20.0;
                        }
                    }
                    break;
                }
            }
        }
        // Map of loose files by basename for ECHAR00 Kuchi reads.
        std::map<std::string, std::filesystem::path> looseTextFiles;
        for (const auto& dir : stageDirs) {
            for (const auto& file : filesInDir(dir, true)) {
                looseTextFiles.emplace(lower(file.filename().string()), file);
            }
        }
        const auto animate = buildAnime(events, [&](const std::string& name) {
            const auto it = looseTextFiles.find(lower(name));
            if (it == looseTextFiles.end()) {
                return std::string{};
            }
            return bytesToText(readFileBytes(it->second));
        });
        json::Value anime = animate;
        const auto& pool = !bgPool.empty() ? bgPool : songImages;
        if (randomMarker && !pool.empty()) {
            randomBackground = true;
            json::Value images = json::Value::makeArray();
            for (const auto& name : pool) {
                images.array.push_back(json::Value::makeString(name));
            }
            json::Value rb = json::Value::makeObject();
            rb["images"] = std::move(images);
            rb["interval_seconds"] = json::Value::makeNumber(intervalSeconds);
            rb["fade_seconds"] = json::Value::makeNumber(0.7);
            rb["alpha"] = json::Value::makeNumber(0.8);
            rb["blur"] = json::Value::makeBool(true);
            anime["random_background"] = std::move(rb);
            result.randomBackgroundImages = pool.size();
        }
        writeText(out / "bg" / "anime.json", anime.dump(2) + "\n");
    }

    json::Value manifest = json::Value::makeObject();
    manifest["format"] = json::Value::makeString("sr-song/1");
    manifest["id"] = json::Value::makeString(id);
    manifest["title"] = std::move(titles);
    manifest["subtitle"] = std::move(subtitles);
    manifest["artist"] = std::move(artist);

    json::Value audio = json::Value::makeObject();
    audio["file"] = json::Value::makeString("audio/song.ogg");
    audio["tick_rate"] = json::Value::makeNumber(88200);
    audio["offset_ticks"] = json::Value::makeNumber(0);
    manifest["audio"] = std::move(audio);

    json::Value charts = json::Value::makeObject();
    charts["hard"] = json::Value::makeString("chart/hard.csv");
    charts["normal"] = json::Value::makeNull();
    charts["easy"] = json::Value::makeNull();
    manifest["charts"] = std::move(charts);

    json::Value derive = json::Value::makeObject();
    derive["normal"] = json::Value::makeString("original");
    derive["easy"] = json::Value::makeString("original");
    manifest["derive"] = std::move(derive);

    manifest["samples"] = json::Value::makeString("samples");
    manifest["lyrics"] = std::move(lyricsMap);
    manifest["ui_pack"] = json::Value::makeString("default");

    json::Value background = json::Value::makeObject();
    background["base"] = json::Value::makeString(backgroundBase);
    background["anime"] =
        json::Value::makeString(hasAnime ? "bg/anime.json" : "");
    manifest["background"] = std::move(background);
    manifest["menu_art"] = buildMenuArtFromNames(imagesLower);

    writeText(out / "song.json", manifest.dump(2) + "\n");
    (void)randomBackground;
    return result;
}

} // namespace sr::import
