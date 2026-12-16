#define SDL_MAIN_HANDLED

#include "render/canvas.h"
#include "render/texture.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {

int failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

void writeTestBmp(const std::filesystem::path& path) {
    const std::uint32_t width = 4;
    const std::uint32_t height = 3;
    const std::uint32_t imageSize = width * height * 3;
    const std::uint32_t fileSize = 54 + imageSize;
    unsigned char header[54] = {};
    header[0] = 'B';
    header[1] = 'M';
    header[2] = static_cast<unsigned char>(fileSize);
    header[3] = static_cast<unsigned char>(fileSize >> 8);
    header[4] = static_cast<unsigned char>(fileSize >> 16);
    header[5] = static_cast<unsigned char>(fileSize >> 24);
    header[10] = 54;
    header[14] = 40;
    header[18] = static_cast<unsigned char>(width);
    header[22] = static_cast<unsigned char>(height);
    header[26] = 1;
    header[28] = 24;
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(header), sizeof(header));
    const unsigned char pixel[3] = {10, 20, 30};
    for (std::uint32_t i = 0; i < width * height; ++i) {
        out.write(reinterpret_cast<const char*>(pixel), sizeof(pixel));
    }
}

} // namespace

int main() {
    const auto path = std::filesystem::temp_directory_path() / "sr_headless_canvas_test.bmp";
    writeTestBmp(path);
    {
        const auto texture =
            sr::render::Texture::load(sr::render::Backend::Headless, nullptr, path);
        expect(static_cast<bool>(texture), "headless texture is valid");
        expect(texture.isHeadless(), "headless texture flag");
        expect(texture.width() == 4 && texture.height() == 3, "headless texture size");
        expect(texture.source() == path.generic_string(), "texture keeps source path");

        sr::render::HeadlessCanvas canvas;
        const SDL_Rect clip{1, 2, 100, 80};
        const SDL_Rect src{0, 0, 2, 2};
        const SDL_Rect dst{10, 20, 40, 60};
        canvas.setClipRect(&clip);
        canvas.copy(texture, &src, dst, SDL_Color{200, 100, 50, 128});
        const SDL_Rect fill{5, 6, 7, 8};
        canvas.fillRect(fill, SDL_Color{1, 2, 3, 4});
        expect(canvas.ops().size() == 2, "two draw ops recorded");
        const auto& copy = canvas.ops()[0];
        expect(copy.sequence == 0 && copy.kind == sr::render::DrawOpKind::Copy,
               "copy op kind/sequence");
        expect(copy.texture == texture.source(), "copy op texture source");
        expect(copy.hasSrc && copy.src.x == 0 && copy.src.w == 2, "copy src rect");
        expect(copy.dst.x == 10 && copy.dst.y == 20 && copy.dst.w == 40 &&
                   copy.dst.h == 60,
               "copy dst rect");
        expect(copy.color.r == 200 && copy.color.g == 100 && copy.color.b == 50 &&
                   copy.color.a == 128,
               "copy color");
        expect(copy.hasClip && copy.clip.x == 1 && copy.clip.h == 80, "copy clip");
        const auto& fillOp = canvas.ops()[1];
        expect(fillOp.sequence == 1 && fillOp.kind == sr::render::DrawOpKind::FillRect,
               "fill op kind/sequence");
        expect(fillOp.texture.empty() && !fillOp.hasSrc, "fill has no texture/src");
        expect(fillOp.dst.x == 5 && fillOp.dst.w == 7, "fill dst rect");
        expect(fillOp.color.r == 1 && fillOp.color.a == 4, "fill color");
        expect(fillOp.hasClip && fillOp.clip.w == 100, "fill inherits clip");

        canvas.setClipRect(nullptr);
        canvas.fillRect(fill, SDL_Color{9, 9, 9, 255});
        expect(canvas.ops().size() == 3 && !canvas.ops()[2].hasClip,
               "clip cleared");
        canvas.clear();
        expect(canvas.ops().empty(), "clear drops ops");
        canvas.fillRect(fill, SDL_Color{9, 9, 9, 255});
        expect(canvas.ops()[0].sequence == 0, "sequence resets after clear");
    }
    std::error_code ec;
    std::filesystem::remove(path, ec);
    if (failures == 0) {
        std::cout << "headless canvas test ok\n";
        return 0;
    }
    std::cerr << failures << " failure(s)\n";
    return 1;
}
