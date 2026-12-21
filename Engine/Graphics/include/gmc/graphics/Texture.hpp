#pragma once
#include <cstdint>
#include <vector>
namespace gmc::graphics {
enum class TextureWrap : std::uint8_t { Repeat, ClampToEdge, MirroredRepeat };
enum class TextureColorSpace : std::uint8_t { Linear, Srgb };
enum class TextureFilter : std::uint8_t {
    Nearest, Linear, NearestMipmapNearest, LinearMipmapNearest,
    NearestMipmapLinear, LinearMipmapLinear
};
struct TextureData {
    std::uint32_t width{0},height{0};
    std::vector<std::uint8_t> rgba;
    TextureColorSpace colorSpace{TextureColorSpace::Linear};
    TextureWrap wrapS{TextureWrap::Repeat},wrapT{TextureWrap::Repeat};
    TextureFilter minFilter{TextureFilter::Linear},magFilter{TextureFilter::Linear};
    [[nodiscard]] bool IsValid() const noexcept {
        if(width==0||height==0||width>8192||height>8192)return false;
        const auto expected=static_cast<std::uint64_t>(width)*height*4u;
        return expected==rgba.size();
    }
};
}
