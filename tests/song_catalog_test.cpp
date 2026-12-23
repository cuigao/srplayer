#include "app/song_catalog.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

int failures = 0;

void expect(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

void writeFile(const std::filesystem::path& path, const std::string& text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << text;
}

} // namespace

int main() {
    const auto root = std::filesystem::temp_directory_path() / "srsongs_test";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);

    writeFile(root / "SR01" / "song.json",
              R"({"format":"sr-song/1","id":"SR01","title":{"en":"Alpha","ja":"AlphaJa"},)"
              R"("artist":{"composer":"Composer A","vocal":"Singer A"},)"
              R"("charts":{"hard":"chart/hard.csv","normal":null,"easy":null}})");
    writeFile(root / "SR02" / "song.json",
              R"({"format":"sr-song/1","id":"SR02","title":{"ja":"BetaJa"},)"
              R"("artist":{"arranger":"Arranger B"},)"
              R"("charts":{"hard":null,"normal":"chart/normal.csv","easy":"chart/easy.csv"}})");
    writeFile(root / "BAD" / "song.json", "{not json");

    const auto songs = sr::app::scanSongCatalog(root, "en");
    expect(songs.size() == 2, "two valid packages");
    if (songs.size() == 2) {
        expect(songs[0].id == "SR01", "sorted by id SR01");
        expect(songs[0].title == "Alpha", "en title");
        expect(songs[0].artist == "Composer A", "composer preferred");
        expect(songs[0].hard && songs[0].normal && songs[0].easy,
               "SR01 hard-only package derives normal/easy availability");
        expect(songs[1].id == "SR02", "sorted by id SR02");
        expect(songs[1].title == "BetaJa", "fallback to ja title");
        expect(songs[1].artist == "Arranger B", "arranger fallback");
        expect(!songs[1].hard && songs[1].normal && songs[1].easy, "SR02 charts");
    }

    std::filesystem::remove_all(root, ec);
    if (failures == 0) {
        std::cout << "song_catalog_test: ok\n";
        return 0;
    }
    std::cerr << "song_catalog_test: " << failures << " failure(s)\n";
    return 1;
}
