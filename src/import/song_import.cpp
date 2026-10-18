#include "import/song_import.h"

#include "core/chart.h"
#include "core/hypack.h"
#include "core/json.h"
#include "core/songmeta.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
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
    const auto direct = gameDir / songId;
    if (std::filesystem::exists(direct / "Song.pak")) {
        return direct;
    }
    const auto nested = gameDir / "Song" / songId;
    if (std::filesystem::exists(nested / "Song.pak")) {
        return nested;
    }
    throw std::runtime_error("Song.pak not found for " + songId + " under " + gameDir.string());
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

json::Value buildAnime(const std::vector<AnimeEvent>& events) {
    std::map<std::string, std::string> images;
    for (const auto& event : events) {
        if (event.section == "Load" && event.command == "BGPIC" && event.args.size() >= 2) {
            images[event.args[0]] = event.args[1];
        }
    }

    json::Value array = json::Value::makeArray();
    for (const auto& event : events) {
        if (!event.hasTime || event.command != "BGPIC" || event.args.size() < 2) {
            continue;
        }
        const auto image = images.find(event.args[0]);
        if (image == images.end()) {
            continue;
        }
        json::Value cue = json::Value::makeObject();
        cue["time"] = json::Value::makeNumber(event.time);
        cue["image"] = json::Value::makeString(image->second);
        int transition = 0;
        try {
            transition = std::stoi(event.args[1]);
        } catch (...) {
            transition = 0;
        }
        cue["transition"] = json::Value::makeNumber(transition);
        array.array.push_back(std::move(cue));
    }

    json::Value root = json::Value::makeObject();
    root["events"] = std::move(array);
    return root;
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
    for (const auto& event : chart.events) {
        if (event.isLyric) {
            std::string language = event.sample;
            if (!language.empty() && language.front() == '@') {
                language.erase(language.begin());
            }
            language = lower(language);
            if (language.empty() || event.lyric.empty()) {
                continue;
            }
            lyricStreams[language] << event.timeWords << ','
                                   << formatSeconds(static_cast<double>(event.timeWords) / 88200.0) << ','
                                   << csvEscape(event.lyric) << '\n';
            ++result.lyrics;
        }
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

    writeText(out / "song.json", manifest.dump(2) + "\n");

    copyFile(audioPath, out / "audio" / "song.ogg");

    for (const auto& entry : keyPak.entries()) {
        writeBinary(out / "samples" / entry.name, keyPak.read(entry));
        ++result.samples;
    }

    for (const auto& entry : songPak.entries()) {
        const std::string ext = lower(std::filesystem::path(entry.name).extension().string());
        if (ext == ".png" || ext == ".bmp" || ext == ".jpg" || ext == ".jpeg") {
            writeBinary(out / "bg" / entry.name, songPak.read(entry));
            ++result.images;
        }
    }

    if (hasAnime) {
        const auto events = parseAnime(songPak.read(animeName));
        const auto anime = buildAnime(events);
        writeText(out / "bg" / "anime.json", anime.dump(2) + "\n");
    }

    return result;
}

} // namespace sr::import
