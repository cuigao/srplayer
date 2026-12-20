#include "core/chart.h"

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

std::vector<std::uint8_t> bytes(const std::string& text) {
    return std::vector<std::uint8_t>(text.begin(), text.end());
}

} // namespace

int main() {
    const std::string songText =
        "\xEF\xBB\xBF"
        "# header\n"
        "100,0.001133,@EN,I want to know your heart, if it can be stolen,\r\n"
        "200,0.002267,pian1001,p,\r\n"
        "300,0.003401,@EN,,\r\n"
        "400,0.004535,@JA,\xE3\x81\x82\xE3\x81\x84,\r\n"
        "500,0.005669,@EN,hello,,\r\n"
        "600,0.006803,pian1002,q,\r\n";
    const sr::Chart chart = sr::parseChart(bytes(songText), sr::Difficulty::Hard);
    expect(chart.events.size() == 6, "all six events parsed");
    if (chart.events.size() == 6) {
        expect(chart.events[0].isLyric, "event 0 is lyric");
        expect(chart.events[0].lyric ==
                   "I want to know your heart, if it can be stolen",
               "lyric keeps embedded commas and drops only trailing delimiter");
        expect(chart.events[0].lyricIndex == 0, "lyric index 0");
        expect(!chart.events[1].isLyric && chart.events[1].lane == 17 &&
                   chart.events[1].sample == "pian1001",
               "regular note still parsed");
        expect(chart.events[2].isLyric && chart.events[2].lyric.empty(),
               "empty lyric event remains empty");
        expect(chart.events[3].isLyric &&
                   chart.events[3].lyric == "\xE3\x81\x82\xE3\x81\x84",
               "UTF-8 lyric preserved");
        expect(chart.events[4].isLyric && chart.events[4].lyric == "hello,",
               "lyric ending in a comma keeps its own comma");
        expect(chart.events[5].isLyric == false && chart.events[5].lane == 10,
               "second note parsed");
    }
    if (failures == 0) {
        std::cout << "chart_parse_test: ok\n";
    }
    return failures == 0 ? 0 : 1;
}
