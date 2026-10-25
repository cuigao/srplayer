#include "render/canvas.h"

#include "render/texture.h"

namespace sr::render {

void SdlCanvas::fillRect(const SDL_Rect& rect, SDL_Color color) {
    if (renderer_ == nullptr) {
        return;
    }
    SDL_SetRenderDrawColor(renderer_, color.r, color.g, color.b, color.a);
    SDL_RenderFillRect(renderer_, &rect);
}

void SdlCanvas::copy(const Texture& texture, const SDL_Rect* src, const SDL_Rect& dst,
                     SDL_Color color) {
    if (renderer_ == nullptr || texture.get() == nullptr) {
        return;
    }
    SDL_SetTextureColorMod(texture.get(), color.r, color.g, color.b);
    SDL_SetTextureAlphaMod(texture.get(), color.a);
    SDL_RenderCopy(renderer_, texture.get(), src, &dst);
    SDL_SetTextureColorMod(texture.get(), 255, 255, 255);
    SDL_SetTextureAlphaMod(texture.get(), 255);
}

void SdlCanvas::setClipRect(const SDL_Rect* rect) {
    if (renderer_ != nullptr) {
        SDL_RenderSetClipRect(renderer_, rect);
    }
}

} // namespace sr::render
