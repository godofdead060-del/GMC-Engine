#pragma once
#include <cstdint>
#include <vector>
namespace gmc::graphics {
struct TextureData {
    std::uint32_t width{0},height{0};
    std::vector<std::uint8_t> rgba;
    [[nodiscard]] bool IsValid() const noexcept {
        if(width==0||height==0||width>8192||height>8192)return false;
        const auto expected=static_cast<std::uint64_t>(width)*height*4u;
        return expected==rgba.size();
    }
};
}
