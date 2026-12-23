// Keep the bundled cgltf implementation private to this translation unit so
// it can coexist with raylib's own glTF loader in desktop builds.
#define cgltf_parse gmc_cgltf_parse
#define cgltf_free gmc_cgltf_free
#define cgltf_load_buffers gmc_cgltf_load_buffers
#define cgltf_load_buffer_base64 gmc_cgltf_load_buffer_base64
#define cgltf_parse_file gmc_cgltf_parse_file
#define cgltf_validate gmc_cgltf_validate
#define cgltf_decode_string gmc_cgltf_decode_string
#define cgltf_decode_uri gmc_cgltf_decode_uri
#define cgltf_node_transform_local gmc_cgltf_node_transform_local
#define cgltf_node_transform_world gmc_cgltf_node_transform_world
#define cgltf_buffer_view_data gmc_cgltf_buffer_view_data
#define cgltf_find_accessor gmc_cgltf_find_accessor
#define cgltf_accessor_read_float gmc_cgltf_accessor_read_float
#define cgltf_accessor_read_uint gmc_cgltf_accessor_read_uint
#define cgltf_accessor_read_index gmc_cgltf_accessor_read_index
#define cgltf_num_components gmc_cgltf_num_components
#define cgltf_component_size gmc_cgltf_component_size
#define cgltf_calc_size gmc_cgltf_calc_size
#define cgltf_accessor_unpack_floats gmc_cgltf_accessor_unpack_floats
#define cgltf_accessor_unpack_indices gmc_cgltf_accessor_unpack_indices
#define cgltf_copy_extras_json gmc_cgltf_copy_extras_json
#define cgltf_mesh_index gmc_cgltf_mesh_index
#define cgltf_material_index gmc_cgltf_material_index
#define cgltf_accessor_index gmc_cgltf_accessor_index
#define cgltf_buffer_view_index gmc_cgltf_buffer_view_index
#define cgltf_buffer_index gmc_cgltf_buffer_index
#define cgltf_image_index gmc_cgltf_image_index
#define cgltf_texture_index gmc_cgltf_texture_index
#define cgltf_sampler_index gmc_cgltf_sampler_index
#define cgltf_skin_index gmc_cgltf_skin_index
#define cgltf_camera_index gmc_cgltf_camera_index
#define cgltf_light_index gmc_cgltf_light_index
#define cgltf_node_index gmc_cgltf_node_index
#define cgltf_scene_index gmc_cgltf_scene_index
#define cgltf_animation_index gmc_cgltf_animation_index
#define cgltf_animation_sampler_index gmc_cgltf_animation_sampler_index
#define cgltf_animation_channel_index gmc_cgltf_animation_channel_index
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

// Keep stb symbols local as raylib also embeds stb_image in its desktop library.
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#include <ktx.h>
#include <webp/decode.h>

#include "gmc/assets/GltfImporter.hpp"

#include <cmath>
#include <algorithm>
#include <array>
#include <string_view>
#include <cstdint>
#include <climits>
#include <limits>
#include <new>
#include <unordered_set>
#include <unordered_map>
#include <functional>
#include <utility>
#include <vector>
#include <fstream>

namespace gmc::assets {
namespace {

using gmc::graphics::MeshData;
using gmc::graphics::Vertex;
using gmc::math::Vec3;
using gmc::math::Vec2;

Vec3 TransformPosition(const cgltf_float* m, Vec3 p) {
    return {
        m[0]*p.x + m[4]*p.y + m[8]*p.z + m[12],
        m[1]*p.x + m[5]*p.y + m[9]*p.z + m[13],
        m[2]*p.x + m[6]*p.y + m[10]*p.z + m[14]
    };
}

Vec3 TransformNormal(const cgltf_float* m, Vec3 n) {
    // Normals use the inverse-transpose of the world matrix's upper 3x3.
    // This keeps lighting correct when a node has non-uniform scale.
    const float a00=m[0],a01=m[4],a02=m[8];
    const float a10=m[1],a11=m[5],a12=m[9];
    const float a20=m[2],a21=m[6],a22=m[10];
    const float c00=a11*a22-a12*a21;
    const float c01=a12*a20-a10*a22;
    const float c02=a10*a21-a11*a20;
    const float c10=a02*a21-a01*a22;
    const float c11=a00*a22-a02*a20;
    const float c12=a01*a20-a00*a21;
    const float c20=a01*a12-a02*a11;
    const float c21=a02*a10-a00*a12;
    const float c22=a00*a11-a01*a10;
    const float determinant=a00*c00+a01*c01+a02*c02;
    if (std::fabs(determinant) <= 1.0e-8f) {
        return Vec3{a00*n.x+a01*n.y+a02*n.z,
                    a10*n.x+a11*n.y+a12*n.z,
                    a20*n.x+a21*n.y+a22*n.z}.normalized();
    }
    const float invDet=1.0f/determinant;
    return Vec3{(c00*n.x+c01*n.y+c02*n.z)*invDet,
                (c10*n.x+c11*n.y+c12*n.z)*invDet,
                (c20*n.x+c21*n.y+c22*n.z)*invDet}.normalized();
}

bool DecodeUriComponent(std::string_view encoded, std::string& output) {
    output.clear();
    output.reserve(encoded.size());
    auto hex=[](char c)->int {
        if(c>='0'&&c<='9')return c-'0';
        if(c>='a'&&c<='f')return c-'a'+10;
        if(c>='A'&&c<='F')return c-'A'+10;
        return -1;
    };
    for(std::size_t i=0;i<encoded.size();++i) {
        if(encoded[i]!='%') { output.push_back(encoded[i]); continue; }
        if(i+2>=encoded.size()) return false;
        const int high=hex(encoded[i+1]),low=hex(encoded[i+2]);
        if(high<0||low<0)return false;
        output.push_back(static_cast<char>((high<<4)|low));
        i+=2;
    }
    return true;
}

bool DecodeBase64(const std::string& encoded, std::vector<stbi_uc>& output) {
    static constexpr signed char invalid=-1;
    static const auto table=[] {
        std::array<signed char,256> values{};
        values.fill(invalid);
        const char* alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i=0;i<64;++i) values[static_cast<unsigned char>(alphabet[i])]=static_cast<signed char>(i);
        return values;
    }();

    // Reject oversized input before reserving memory. The decoded texture is
    // independently capped when it is copied into TextureData below.
    constexpr std::size_t maxEncodedBytes = ((64u * 1024u * 1024u + 2u) / 3u) * 4u + 4u;
    if (encoded.size() > maxEncodedBytes) return false;

    std::string compact;
    compact.reserve(encoded.size());
    for (unsigned char ch : encoded) {
        if (ch==' ' || ch=='\r' || ch=='\n' || ch=='\t') continue;
        compact.push_back(static_cast<char>(ch));
    }
    output.clear();
    if (compact.empty() || compact.size() % 4u != 0u) return false;

    std::size_t padding = 0;
    if (compact.back() == '=') {
        padding = 1;
        if (compact.size() >= 2 && compact[compact.size()-2] == '=') padding = 2;
    }
    const std::size_t dataEnd = compact.size() - padding;
    for (std::size_t i=0; i<dataEnd; ++i) {
        if (table[static_cast<unsigned char>(compact[i])] < 0) return false;
    }
    for (std::size_t i=dataEnd; i<compact.size(); ++i) {
        if (compact[i] != '=') return false;
    }
    if (padding == 1 && (table[static_cast<unsigned char>(compact[dataEnd-1])] & 0x03) != 0)
        return false;
    if (padding == 2 && (table[static_cast<unsigned char>(compact[dataEnd-1])] & 0x0f) != 0)
        return false;

    output.reserve((compact.size()/4u)*3u-padding);
    for (std::size_t i=0; i<compact.size(); i+=4u) {
        const unsigned int a=static_cast<unsigned int>(table[static_cast<unsigned char>(compact[i])]);
        const unsigned int b=static_cast<unsigned int>(table[static_cast<unsigned char>(compact[i+1])]);
        const unsigned int c=compact[i+2]=='=' ? 0u :
            static_cast<unsigned int>(table[static_cast<unsigned char>(compact[i+2])]);
        const unsigned int d=compact[i+3]=='=' ? 0u :
            static_cast<unsigned int>(table[static_cast<unsigned char>(compact[i+3])]);
        const unsigned int value=(a<<18u)|(b<<12u)|(c<<6u)|d;
        output.push_back(static_cast<stbi_uc>((value>>16u)&0xffu));
        if (compact[i+2]!='=') output.push_back(static_cast<stbi_uc>((value>>8u)&0xffu));
        if (compact[i+3]!='=') output.push_back(static_cast<stbi_uc>(value&0xffu));
    }
    return !output.empty();
}

graphics::TextureWrap ConvertWrap(cgltf_wrap_mode mode) {
    switch(mode) {
        case cgltf_wrap_mode_clamp_to_edge:return graphics::TextureWrap::ClampToEdge;
        case cgltf_wrap_mode_mirrored_repeat:return graphics::TextureWrap::MirroredRepeat;
        case cgltf_wrap_mode_repeat:
        default:return graphics::TextureWrap::Repeat;
    }
}
graphics::TextureFilter ConvertFilter(cgltf_filter_type mode) {
    switch(mode) {
        case cgltf_filter_type_nearest:return graphics::TextureFilter::Nearest;
        case cgltf_filter_type_nearest_mipmap_nearest:return graphics::TextureFilter::NearestMipmapNearest;
        case cgltf_filter_type_linear_mipmap_nearest:return graphics::TextureFilter::LinearMipmapNearest;
        case cgltf_filter_type_nearest_mipmap_linear:return graphics::TextureFilter::NearestMipmapLinear;
        case cgltf_filter_type_linear_mipmap_linear:return graphics::TextureFilter::LinearMipmapLinear;
        case cgltf_filter_type_linear:
        case cgltf_filter_type_undefined:
        default:return graphics::TextureFilter::Linear;
    }
}
struct TextureCacheKey {
    const cgltf_image* image{};
    const cgltf_sampler* sampler{};
    graphics::TextureColorSpace colorSpace{};
    bool operator==(const TextureCacheKey& other) const noexcept {
        return image == other.image && sampler == other.sampler &&
               colorSpace == other.colorSpace;
    }
};
struct TextureCacheKeyHash {
    std::size_t operator()(const TextureCacheKey& key) const noexcept {
        const auto a = std::hash<const void*>{}(key.image);
        const auto b = std::hash<const void*>{}(key.sampler);
        const auto c = std::hash<unsigned>{}(static_cast<unsigned>(key.colorSpace));
        return a ^ (b << 1u) ^ (c << 2u);
    }
};
struct CachedTexture {
    std::shared_ptr<graphics::TextureData> texture;
    std::string path;
};
using TextureCache = std::unordered_map<TextureCacheKey, CachedTexture, TextureCacheKeyHash>;

std::shared_ptr<graphics::TextureData> LoadBaseColorTexture(
    const cgltf_image* image, const cgltf_sampler* sampler,
    graphics::TextureColorSpace colorSpace,
    const std::filesystem::path& modelPath, std::string& resolvedPath,
    std::size_t& decodedTextureBytes) {
    if (!image) return {};

    constexpr std::size_t kMaxEncodedBytes = 64u * 1024u * 1024u;
    constexpr std::size_t kMaxDecodedImageBytes = 128u * 1024u * 1024u;
    constexpr std::size_t kMaxDecodedTextureBytes = 96u * 1024u * 1024u;
    constexpr int kMaxMobileTextureDimension = 640;
    std::vector<std::uint8_t> encoded;
    if (image->buffer_view) {
        const auto* bytes = static_cast<const std::uint8_t*>(
            cgltf_buffer_view_data(image->buffer_view));
        const auto byteCount = image->buffer_view->size;
        if (!bytes || byteCount == 0 || byteCount > kMaxEncodedBytes) return {};
        encoded.assign(bytes, bytes + byteCount);
    } else if (image->uri) {
        const std::string uri = image->uri;
        if (uri.starts_with("data:")) {
            const auto comma = uri.find(',');
            if (comma == std::string::npos) return {};
            const auto metadata = uri.substr(0, comma);
            if (metadata.find(";base64") != std::string::npos) {
                std::vector<stbi_uc> decoded;
                if (!DecodeBase64(uri.substr(comma + 1), decoded) ||
                    decoded.size() > kMaxEncodedBytes) return {};
                encoded.assign(decoded.begin(), decoded.end());
            } else {
                std::string raw;
                if (!DecodeUriComponent(std::string_view(uri).substr(comma + 1), raw) ||
                    raw.empty() || raw.size() > kMaxEncodedBytes) return {};
                encoded.assign(raw.begin(), raw.end());
            }
        } else if (!uri.empty()) {
            std::string decodedPath;
            if (!DecodeUriComponent(uri, decodedPath)) return {};
            resolvedPath = (modelPath.parent_path() / std::filesystem::path(decodedPath))
                               .lexically_normal().string();
            std::ifstream stream(resolvedPath, std::ios::binary);
            if (!stream) return {};
            stream.seekg(0, std::ios::end);
            const auto length = stream.tellg();
            if (length <= 0 || static_cast<std::uint64_t>(length) > kMaxEncodedBytes) return {};
            encoded.resize(static_cast<std::size_t>(length));
            stream.seekg(0, std::ios::beg);
            stream.read(reinterpret_cast<char*>(encoded.data()),
                        static_cast<std::streamsize>(encoded.size()));
            if (!stream) return {};
        }
    }
    if (encoded.empty()) return {};

    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;
    // WebP images are decoded through libwebp, including images embedded in
    // GLB bufferViews and data URIs.
    const bool isWebP = encoded.size() >= 12 &&
        encoded[0] == 'R' && encoded[1] == 'I' && encoded[2] == 'F' &&
        encoded[3] == 'F' && encoded[8] == 'W' && encoded[9] == 'E' &&
        encoded[10] == 'B' && encoded[11] == 'P';
    if (isWebP) {
        std::uint8_t* pixels = WebPDecodeRGBA(encoded.data(), encoded.size(), &width, &height);
        if (!pixels) return {};
        const std::uint64_t byteCount = static_cast<std::uint64_t>(width) *
                                        static_cast<std::uint64_t>(height) * 4u;
        if (width > 0 && height > 0 && byteCount <= kMaxDecodedImageBytes)
            rgba.assign(pixels, pixels + static_cast<std::size_t>(byteCount));
        WebPFree(pixels);
    } else {
        // KTX2 supports both ordinary KTX2 payloads and Basis Universal
        // ETC1S/UASTC payloads. Basis data is transcoded to portable RGBA8
        // because the current runtime texture object stores RGBA pixels.
        static constexpr std::array<std::uint8_t, 12> kKtx2Identifier = {
            0xAB, 0x4B, 0x54, 0x58, 0x20, 0x32, 0x30, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A
        };
        const bool isKtx2 = encoded.size() >= kKtx2Identifier.size() &&
            std::equal(kKtx2Identifier.begin(), kKtx2Identifier.end(), encoded.begin());
        if (isKtx2) {
            ktxTexture2* ktx = nullptr;
            const auto createResult = ktxTexture2_CreateFromMemory(
                encoded.data(), encoded.size(), KTX_TEXTURE_CREATE_LOAD_IMAGE_DATA_BIT, &ktx);
            if (createResult != KTX_SUCCESS || !ktx) return {};
            auto* base = ktxTexture(ktx);
            bool decodedKtx = false;
            if (base->baseWidth > 0 && base->baseHeight > 0 &&
                base->baseDepth <= 1 && base->numDimensions == 2 &&
                base->numLayers == 1 && base->numFaces == 1 &&
                base->baseWidth <= 8192 && base->baseHeight <= 8192) {
                KTX_error_code transcodeResult = KTX_SUCCESS;
                if (ktxTexture_NeedsTranscoding(base))
                    transcodeResult = ktxTexture2_TranscodeBasis(ktx, KTX_TTF_RGBA32, 0);
                if (transcodeResult == KTX_SUCCESS) {
                    ktx_size_t imageOffset = 0;
                    if (ktxTexture_GetImageOffset(base, 0, 0, 0, &imageOffset) == KTX_SUCCESS &&
                        base->pData && imageOffset < base->dataSize) {
                        const std::uint64_t byteCount =
                            static_cast<std::uint64_t>(base->baseWidth) * base->baseHeight * 4u;
                        // RGBA8 UNORM/SRGB and BGRA8 UNORM/SRGB are directly
                        // representable by TextureData. Other native GPU block
                        // formats are rejected instead of being misread as RGBA.
                        const bool rgbaFormat = ktx->vkFormat == 37u || ktx->vkFormat == 43u;
                        const bool bgraFormat = ktx->vkFormat == 44u || ktx->vkFormat == 50u;
                        if ((rgbaFormat || bgraFormat) && byteCount <= kMaxDecodedImageBytes &&
                            imageOffset + byteCount <= base->dataSize) {
                            const auto* pixels = base->pData + imageOffset;
                            rgba.assign(pixels, pixels + static_cast<std::size_t>(byteCount));
                            if (bgraFormat) {
                                for (std::size_t i = 0; i < rgba.size(); i += 4)
                                    std::swap(rgba[i], rgba[i + 2]);
                            }
                            width = static_cast<int>(base->baseWidth);
                            height = static_cast<int>(base->baseHeight);
                            decodedKtx = true;
                        }
                    }
                }
            }
            ktxTexture_Destroy(base);
            if (!decodedKtx) return {};
        } else if (encoded.size() <= static_cast<std::size_t>(INT_MAX)) {
            int channels = 0;
            stbi_uc* pixels = stbi_load_from_memory(
                encoded.data(), static_cast<int>(encoded.size()),
                &width, &height, &channels, STBI_rgb_alpha);
            if (!pixels) return {};
            const std::uint64_t byteCount = static_cast<std::uint64_t>(width) *
                                            static_cast<std::uint64_t>(height) * 4u;
            if (width > 0 && height > 0 && byteCount <= kMaxDecodedImageBytes)
                rgba.assign(pixels, pixels + static_cast<std::size_t>(byteCount));
            stbi_image_free(pixels);
        }
    }

    if (width <= 0 || height <= 0 || rgba.empty()) return {};

    // Downsample large textures for phones before retaining them in CPU/GPU memory.
    const int largestDimension = std::max(width, height);
    if (largestDimension > kMaxMobileTextureDimension) {
        const float scale = static_cast<float>(kMaxMobileTextureDimension) /
                            static_cast<float>(largestDimension);
        const int targetWidth = std::max(1, static_cast<int>(std::lround(width * scale)));
        const int targetHeight = std::max(1, static_cast<int>(std::lround(height * scale)));
        std::vector<std::uint8_t> reduced(
            static_cast<std::size_t>(targetWidth) * static_cast<std::size_t>(targetHeight) * 4u);
        for (int y = 0; y < targetHeight; ++y) {
            const float sy = std::clamp((static_cast<float>(y) + 0.5f) *
                static_cast<float>(height) / static_cast<float>(targetHeight) - 0.5f,
                0.0f, static_cast<float>(height - 1));
            const int y0 = static_cast<int>(sy), y1 = std::min(static_cast<int>(sy) + 1, height - 1);
            const float fy = sy - static_cast<float>(y0);
            for (int x = 0; x < targetWidth; ++x) {
                const float sx = std::clamp((static_cast<float>(x) + 0.5f) *
                    static_cast<float>(width) / static_cast<float>(targetWidth) - 0.5f,
                    0.0f, static_cast<float>(width - 1));
                const int x0 = static_cast<int>(sx), x1 = std::min(static_cast<int>(sx) + 1, width - 1);
                const float fx = sx - static_cast<float>(x0);
                for (int channel = 0; channel < 4; ++channel) {
                    const auto sample = [&](int px, int py) {
                        return static_cast<float>(rgba[
                            (static_cast<std::size_t>(py) * width + px) * 4u + channel]);
                    };
                    const float top = sample(x0, y0) * (1.0f - fx) + sample(x1, y0) * fx;
                    const float bottom = sample(x0, y1) * (1.0f - fx) + sample(x1, y1) * fx;
                    reduced[(static_cast<std::size_t>(y) * targetWidth + x) * 4u + channel] =
                        static_cast<std::uint8_t>(std::clamp(
                            std::lround(top * (1.0f - fy) + bottom * fy), 0l, 255l));
                }
            }
        }
        rgba.swap(reduced);
        width = targetWidth;
        height = targetHeight;
    }
    if (rgba.size() > kMaxDecodedTextureBytes - decodedTextureBytes) return {};
    decodedTextureBytes += rgba.size();

    auto texture = std::make_shared<graphics::TextureData>();
    texture->width = static_cast<std::uint32_t>(width);
    texture->height = static_cast<std::uint32_t>(height);
    texture->colorSpace = colorSpace;
    if (sampler) {
        texture->wrapS = ConvertWrap(sampler->wrap_s);
        texture->wrapT = ConvertWrap(sampler->wrap_t);
        texture->minFilter = ConvertFilter(sampler->min_filter);
        texture->magFilter = ConvertFilter(sampler->mag_filter);
    }
    texture->rgba = std::move(rgba);
    return texture->IsValid() ? texture : std::shared_ptr<graphics::TextureData>{};
}

bool AppendMesh(const cgltf_mesh& source, const cgltf_float* transform,
                MeshData& destination, std::size_t& triangleCount,
                std::string& error, const std::filesystem::path& modelPath, const cgltf_skin* skin,
                TextureCache& textureCache, std::size_t& decodedTextureBytes) {
    for (cgltf_size p = 0; p < source.primitives_count; ++p) {
        const auto& primitive = source.primitives[p];
        if (primitive.type != cgltf_primitive_type_triangles) {
            error = "Only triangle-list glTF primitives are currently supported";
            return false;
        }

        const cgltf_accessor* positions = nullptr;
        const cgltf_accessor* normals = nullptr;
        const cgltf_accessor* texcoords = nullptr;
        const cgltf_accessor* texcoords1 = nullptr;
        const cgltf_accessor* joints = nullptr;
        const cgltf_accessor* weights = nullptr;
        const cgltf_accessor* joints1 = nullptr;
        const cgltf_accessor* weights1 = nullptr;
        for (cgltf_size a = 0; a < primitive.attributes_count; ++a) {
            const auto& attribute = primitive.attributes[a];
            if (attribute.type == cgltf_attribute_type_position && attribute.index == 0)
                positions = attribute.data;
            else if (attribute.type == cgltf_attribute_type_normal && attribute.index == 0)
                normals = attribute.data;
            else if (attribute.type == cgltf_attribute_type_texcoord && attribute.index == 0)
                texcoords = attribute.data;
            else if (attribute.type == cgltf_attribute_type_texcoord && attribute.index == 1)
                texcoords1 = attribute.data;
            else if (attribute.type == cgltf_attribute_type_joints && attribute.index == 0)
                joints = attribute.data;
            else if (attribute.type == cgltf_attribute_type_weights && attribute.index == 0)
                weights = attribute.data;
            else if (attribute.type == cgltf_attribute_type_joints && attribute.index == 1)
                joints1 = attribute.data;
            else if (attribute.type == cgltf_attribute_type_weights && attribute.index == 1)
                weights1 = attribute.data;
        }
        if (!positions || positions->count == 0) {
            error = "glTF primitive has no position accessor";
            return false;
        }
        const bool hasSet0 = joints != nullptr || weights != nullptr;
        const bool hasSet1 = joints1 != nullptr || weights1 != nullptr;
        if ((skin && !hasSet0) || (hasSet0 && (!joints || !weights)) ||
            (hasSet1 && (!joints1 || !weights1)) || (!hasSet0 && hasSet1) ||
            (hasSet0 && (!skin || joints->count != positions->count ||
                         weights->count != positions->count ||
                         joints->type != cgltf_type_vec4 || weights->type != cgltf_type_vec4)) ||
            (hasSet1 && (joints1->count != positions->count ||
                         weights1->count != positions->count ||
                         joints1->type != cgltf_type_vec4 || weights1->type != cgltf_type_vec4))) {
            error = "Skinned glTF primitives require matching VEC4 joint/weight sets and a node skin";
            return false;
        }
        if ((normals && normals->count != positions->count) ||
            (texcoords && texcoords->count != positions->count) ||
            (texcoords1 && texcoords1->count != positions->count)) {
            error = "glTF normal and texture-coordinate counts must match the position count";
            return false;
        }
        if (positions->count > static_cast<cgltf_size>(std::numeric_limits<std::uint32_t>::max() -
                                                       destination.vertices.size())) {
            error = "glTF model exceeds the 32-bit vertex limit";
            return false;
        }
        if (primitive.indices && primitive.indices->count % 3 != 0) {
            error = "glTF index accessor is not a triangle list";
            return false;
        }
        const cgltf_size indexCount = primitive.indices ? primitive.indices->count : positions->count;
        if (indexCount < 3 || indexCount % 3 != 0) {
            error = "glTF primitive contains no complete triangles";
            return false;
        }
        constexpr std::size_t kMaxVertices = 750000;
        constexpr std::size_t kMaxIndices = 2500000;
        if (static_cast<std::uintmax_t>(positions->count) > kMaxVertices - destination.vertices.size() ||
            static_cast<std::uintmax_t>(indexCount) > kMaxIndices - destination.indices.size()) {
            error = "Model exceeds GMC Android limits (750,000 vertices / 2,500,000 indices)";
            return false;
        }

        if (skin) {
            if (skin->joints_count == 0 || skin->joints_count > 128) {
                error = "glTF skin joint count must be between 1 and 128";
                return false;
            }
            if (!destination.skeleton.joints.empty() &&
                destination.skeleton.joints.size() != skin->joints_count) {
                error = "A merged mesh cannot currently combine different glTF skeletons";
                return false;
            }
            if (destination.skeleton.joints.empty()) {
                destination.skeleton.joints.resize(skin->joints_count);
                for (cgltf_size j=0;j<skin->joints_count;++j) {
                    const auto* joint=skin->joints[j];
                    auto& out=destination.skeleton.joints[j];
                    out.name=joint && joint->name ? joint->name : ("Joint_"+std::to_string(j));
                    out.parent=-1;
                    if (joint) {
                        if (joint->has_translation)
                            out.bindLocal.position={joint->translation[0],joint->translation[1],joint->translation[2]};
                        if (joint->has_rotation)
                            out.bindLocal.rotation={joint->rotation[0],joint->rotation[1],joint->rotation[2],joint->rotation[3]};
                        if (joint->has_scale)
                            out.bindLocal.scale={joint->scale[0],joint->scale[1],joint->scale[2]};
                    }
                    if (joint && joint->parent) {
                        for (cgltf_size p=0;p<skin->joints_count;++p)
                            if (skin->joints[p]==joint->parent) { out.parent=static_cast<std::int32_t>(p); break; }
                    }
                    if (skin->inverse_bind_matrices) {
                        cgltf_float matrix[16]{};
                        if (!cgltf_accessor_read_float(skin->inverse_bind_matrices,j,matrix,16)) {
                            error = "Could not read glTF inverse bind matrix";
                            return false;
                        }
                        for (std::size_t k=0;k<16;++k) out.inverseBindMatrix.data[k]=matrix[k];
                    }
                }
                if (!destination.skeleton.IsValid()) {
                    error = "glTF skin contains invalid inverse bind or joint hierarchy data";
                    return false;
                }
            }
        }
        const auto base = static_cast<std::uint32_t>(destination.vertices.size());
        const auto oldSize = destination.vertices.size();
        const auto firstIndex = static_cast<std::uint32_t>(destination.indices.size());
        graphics::MeshMaterial importedMaterial;
        if (primitive.material) {
            importedMaterial.name = primitive.material->name ? primitive.material->name : "Material";
            const auto& pbr = primitive.material->pbr_metallic_roughness;
            importedMaterial.baseColor = {pbr.base_color_factor[0],
                                          pbr.base_color_factor[1],
                                          pbr.base_color_factor[2]};
            importedMaterial.roughness = std::clamp(pbr.roughness_factor, 0.045f, 1.0f);
            importedMaterial.metallic = std::clamp(pbr.metallic_factor, 0.0f, 1.0f);
            auto loadView = [&](const cgltf_texture_view& view,
                                std::shared_ptr<graphics::TextureData>& target,
                                std::string& targetPath,
                                graphics::TextureUvTransform& uvTransform,
                                graphics::TextureColorSpace colorSpace,
                                const char* slot) {
                if (!view.texture) return true;
                const cgltf_int texCoord=(view.has_transform&&view.transform.has_texcoord)
                    ?view.transform.texcoord:view.texcoord;
                if(texCoord<0||texCoord>1) {
                    error=std::string("glTF material uses unsupported texture coordinate set: ")+slot;
                    return false;
                }
                uvTransform.texCoord=static_cast<std::uint8_t>(texCoord);
                if(view.has_transform) {
                    uvTransform.offset={view.transform.offset[0],view.transform.offset[1]};
                    uvTransform.scale={view.transform.scale[0],view.transform.scale[1]};
                    uvTransform.rotation=view.transform.rotation;
                }
                if (!view.texture->image) {
                    error = std::string("glTF material texture has no image source: ") + slot;
                    return false;
                }
                const TextureCacheKey cacheKey{
                    view.texture->image, view.texture->sampler, colorSpace};
                const auto cached = textureCache.find(cacheKey);
                if (cached != textureCache.end()) {
                    target = cached->second.texture;
                    targetPath = cached->second.path;
                } else {
                    target = LoadBaseColorTexture(view.texture->image, view.texture->sampler,
                        colorSpace, modelPath, targetPath, decodedTextureBytes);
                    if (target) textureCache.emplace(cacheKey, CachedTexture{target, targetPath});
                }
                if (!target) {
                    error = std::string("Could not decode or fit glTF texture in the 96 MiB mobile budget: ") + slot;
                    return false;
                }
                return true;
            };
            if (!loadView(pbr.base_color_texture, importedMaterial.albedoTexture,
                          importedMaterial.albedoTexturePath, importedMaterial.albedoUvTransform,
                          graphics::TextureColorSpace::Srgb,"baseColorTexture") ||
                !loadView(pbr.metallic_roughness_texture, importedMaterial.metallicRoughnessTexture,
                          importedMaterial.metallicRoughnessTexturePath, importedMaterial.metallicRoughnessUvTransform,
                          graphics::TextureColorSpace::Linear,"metallicRoughnessTexture") ||
                !loadView(primitive.material->normal_texture, importedMaterial.normalTexture,
                          importedMaterial.normalTexturePath, importedMaterial.normalUvTransform,
                          graphics::TextureColorSpace::Linear,"normalTexture") ||
                !loadView(primitive.material->occlusion_texture, importedMaterial.occlusionTexture,
                          importedMaterial.occlusionTexturePath, importedMaterial.occlusionUvTransform,
                          graphics::TextureColorSpace::Linear,"occlusionTexture") ||
                !loadView(primitive.material->emissive_texture, importedMaterial.emissiveTexture,
                          importedMaterial.emissiveTexturePath, importedMaterial.emissiveUvTransform,
                          graphics::TextureColorSpace::Srgb,"emissiveTexture")) return false;
            importedMaterial.emissiveFactor = {
                primitive.material->emissive_factor[0],
                primitive.material->emissive_factor[1],
                primitive.material->emissive_factor[2]};
            importedMaterial.normalScale=primitive.material->normal_texture.scale;
            importedMaterial.occlusionStrength=std::clamp(primitive.material->occlusion_texture.scale,0.0f,1.0f);
        } else {
            importedMaterial.name = "Default";
        }
        const auto materialIndex = static_cast<std::uint32_t>(destination.materials.size());
        destination.materials.push_back(std::move(importedMaterial));
        destination.vertices.reserve(oldSize + static_cast<std::size_t>(positions->count));
        for (cgltf_size i = 0; i < positions->count; ++i) {
            cgltf_float position[4]{};
            if (!cgltf_accessor_read_float(positions, i, position, 3)) {
                error = "Could not read glTF position data";
                return false;
            }
            Vertex vertex;
            if (!std::isfinite(position[0]) || !std::isfinite(position[1]) ||
                !std::isfinite(position[2])) {
                error = "glTF position contains a non-finite value";
                return false;
            }
            vertex.position = TransformPosition(transform, {position[0], position[1], position[2]});
            if (!std::isfinite(vertex.position.x) || !std::isfinite(vertex.position.y) ||
                !std::isfinite(vertex.position.z)) {
                error = "glTF node transform produced a non-finite position";
                return false;
            }
            if (normals && i < normals->count) {
                cgltf_float normal[4]{};
                if (!cgltf_accessor_read_float(normals, i, normal, 3)) {
                    error = "Could not read glTF normal data";
                    return false;
                }
                if (!std::isfinite(normal[0]) || !std::isfinite(normal[1]) ||
                    !std::isfinite(normal[2])) {
                    error = "glTF normal contains a non-finite value";
                    return false;
                }
                vertex.normal = TransformNormal(transform, {normal[0], normal[1], normal[2]});
            } else {
                vertex.normal = {};
            }
            if (joints && weights) {
                cgltf_float jointValues[4]{}, weightValues[4]{};
                if (!cgltf_accessor_read_float(joints,i,jointValues,4) ||
                    !cgltf_accessor_read_float(weights,i,weightValues,4)) {
                    error = "Could not read glTF joint indices or weights";
                    return false;
                }
                float total=0.0f;
                for (std::size_t influence=0;influence<4;++influence) {
                    const float ji=jointValues[influence], wi=weightValues[influence];
                    if (!std::isfinite(ji)||ji<0.0f||ji>=static_cast<float>(skin->joints_count)||
                        !std::isfinite(wi)||wi<0.0f) {
                        error = "glTF skin contains an invalid joint index or weight";
                        return false;
                    }
                    vertex.joints[influence]=static_cast<std::uint16_t>(ji);
                    vertex.weights[influence]=wi;
                    total+=wi;
                }
                if (joints1 && weights1) {
                    cgltf_float jointValues1[4]{}, weightValues1[4]{};
                    if (!cgltf_accessor_read_float(joints1,i,jointValues1,4) ||
                        !cgltf_accessor_read_float(weights1,i,weightValues1,4)) {
                        error = "Could not read glTF secondary joint indices or weights";
                        return false;
                    }
                    for (std::size_t influence=0;influence<4;++influence) {
                        const float ji=jointValues1[influence], wi=weightValues1[influence];
                        if (!std::isfinite(ji)||ji<0.0f||ji>=static_cast<float>(skin->joints_count)||
                            !std::isfinite(wi)||wi<0.0f) {
                            error = "glTF skin contains an invalid secondary joint index or weight";
                            return false;
                        }
                        vertex.joints[influence+4]=static_cast<std::uint16_t>(ji);
                        vertex.weights[influence+4]=wi;
                        total+=wi;
                    }
                }
                if (total<=gmc::math::epsilon) {
                    error = "Skinned glTF vertex has no positive joint weights";
                    return false;
                }
                for (float& weight:vertex.weights) weight/=total;
            }
            if (texcoords && i < texcoords->count) {
                cgltf_float uv[2]{};
                if (!cgltf_accessor_read_float(texcoords, i, uv, 2)) {
                    error = "Could not read glTF texture coordinates";
                    return false;
                }
                if (!std::isfinite(uv[0]) || !std::isfinite(uv[1])) {
                    error = "glTF texture coordinates contain a non-finite value";
                    return false;
                }
                vertex.uv = {uv[0], uv[1]};
            }
            if (texcoords1 && i < texcoords1->count) {
                cgltf_float uv[2]{};
                if (!cgltf_accessor_read_float(texcoords1, i, uv, 2)) {
                    error = "Could not read glTF secondary texture coordinates";
                    return false;
                }
                if (!std::isfinite(uv[0]) || !std::isfinite(uv[1])) {
                    error = "glTF secondary texture coordinates contain a non-finite value";
                    return false;
                }
                vertex.uv1 = {uv[0], uv[1]};
            }
            destination.vertices.push_back(vertex);
        }

        destination.indices.reserve(destination.indices.size() + static_cast<std::size_t>(indexCount));
        for (cgltf_size i = 0; i < indexCount; ++i) {
            const cgltf_size index = primitive.indices
                ? cgltf_accessor_read_index(primitive.indices, i) : i;
            if (index >= positions->count) {
                error = "glTF primitive index is outside its position accessor";
                return false;
            }
            destination.indices.push_back(base + static_cast<std::uint32_t>(index));
        }

        if (!normals) {
            const auto end = destination.indices.size();
            for (std::size_t i = end - static_cast<std::size_t>(indexCount);
                 i + 2 < end; i += 3) {
                const auto ia = destination.indices[i];
                const auto ib = destination.indices[i + 1];
                const auto ic = destination.indices[i + 2];
                const auto& a = destination.vertices[ia].position;
                const auto& b = destination.vertices[ib].position;
                const auto& c = destination.vertices[ic].position;
                const Vec3 n = Vec3::cross(b - a, c - a);
                destination.vertices[ia].normal += n;
                destination.vertices[ib].normal += n;
                destination.vertices[ic].normal += n;
            }
            for (std::size_t i = oldSize; i < destination.vertices.size(); ++i) {
                const Vec3 n = destination.vertices[i].normal.normalized();
                destination.vertices[i].normal =
                    n.lengthSquared() > gmc::math::epsilon ? n : Vec3{0, 1, 0};
            }
        }
        destination.submeshes.push_back({firstIndex, static_cast<std::uint32_t>(indexCount), materialIndex});
        triangleCount += static_cast<std::size_t>(indexCount / 3);
    }
    return true;
}

} // namespace

GltfImporter::Result GltfImporter::Load(const std::filesystem::path& path,
                                        graphics::MeshData& output) {
    try {
    constexpr std::uintmax_t kMaxModelFileBytes = 128u * 1024u * 1024u;
    constexpr std::uintmax_t kMaxReferencedBufferBytes = 192u * 1024u * 1024u;
    std::error_code fileError;
    const auto fileBytes = std::filesystem::file_size(path, fileError);
    if (fileError || fileBytes == 0 || fileBytes > kMaxModelFileBytes)
        return {false, fileError ? "Cannot read model file size" : "Model file is empty or exceeds the 128 MiB mobile import limit"};

    cgltf_options options{};
    cgltf_data* data = nullptr;
    const std::string filename = path.string();
    if (cgltf_parse_file(&options, filename.c_str(), &data) != cgltf_result_success || !data)
        return {false, "Could not parse glTF/GLB file"};

    struct DataGuard {
        cgltf_data* value;
        ~DataGuard() { if (value) cgltf_free(value); }
    } guard{data};

    std::uintmax_t referencedBufferBytes = 0;
    for (cgltf_size i = 0; i < data->buffers_count; ++i) {
        const auto bufferBytes = static_cast<std::uintmax_t>(data->buffers[i].size);
        if (bufferBytes > kMaxReferencedBufferBytes - referencedBufferBytes)
            return {false, "glTF buffers exceed the 192 MiB mobile import memory limit"};
        referencedBufferBytes += bufferBytes;
    }
    if (cgltf_load_buffers(&options, data, filename.c_str()) != cgltf_result_success)
        return {false, "Could not load glTF buffers; check external .bin files"};

    // Validate resource relationships before reading untrusted model data.
    // The caller's output remains untouched when validation fails.
    const cgltf_result validation = cgltf_validate(data);
    if (validation != cgltf_result_success)
        return {false, "glTF validation failed; the file contains invalid or inconsistent data"};

    MeshData candidate;
    const cgltf_skin* importedSkin=nullptr;
    std::size_t triangles = 0;
    std::unordered_set<const cgltf_mesh*> referenced;
    TextureCache textureCache;
    std::size_t decodedTextureBytes = 0;
    std::string error;
    const cgltf_float identity[16] = {
        1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1
    };

    for (cgltf_size i = 0; i < data->nodes_count; ++i) {
        const auto* node = &data->nodes[i];
        if (!node->mesh) continue;
        if (node->skin) {
            if (importedSkin && importedSkin!=node->skin)
                return {false, "Combining multiple distinct skins into one mesh is not supported yet"};
            importedSkin=node->skin;
        }
        cgltf_float transform[16];
        cgltf_node_transform_world(node, transform);
        referenced.insert(node->mesh);
        if (!AppendMesh(*node->mesh, transform, candidate, triangles, error, path, node->skin,
                        textureCache, decodedTextureBytes))
            return {false, error};
    }
    for (cgltf_size i = 0; i < data->meshes_count; ++i) {
        const auto* mesh = &data->meshes[i];
        if (referenced.contains(mesh)) continue;
        if (!AppendMesh(*mesh, identity, candidate, triangles, error, path, nullptr,
                        textureCache, decodedTextureBytes))
            return {false, error};
    }

    if (!candidate.IsValid())
        return {false, "glTF file contains no supported triangle mesh data"};
    Result result;
    result.success = true;
    result.meshes = data->meshes_count;
    result.vertices = candidate.vertices.size();
    result.triangles = triangles;
    if (!candidate.skeleton.joints.empty()) {
        for (cgltf_size animationIndex=0; animationIndex<data->animations_count; ++animationIndex) {
            const auto& sourceAnimation=data->animations[animationIndex];
            graphics::SkeletalAnimationClip clip;
            clip.name=sourceAnimation.name?sourceAnimation.name:
                ("Animation_"+std::to_string(animationIndex));
            for (cgltf_size channelIndex=0;channelIndex<sourceAnimation.channels_count;++channelIndex) {
                const auto& channel=sourceAnimation.channels[channelIndex];
                if (!channel.target_node || !channel.sampler || !channel.sampler->input ||
                    !channel.sampler->output) continue;
                std::size_t jointIndex=candidate.skeleton.joints.size();
                // Resolve animation channels against the exact skin attached to this mesh.
                if (importedSkin) {
                    for (cgltf_size k=0;k<importedSkin->joints_count;++k)
                        if (importedSkin->joints[k]==channel.target_node) { jointIndex=k; break; }
                }
                if (jointIndex>=candidate.skeleton.joints.size()) continue;
                auto trackIt=std::find_if(clip.tracks.begin(),clip.tracks.end(),
                    [&](const auto& track){return track.jointIndex==jointIndex;});
                if (trackIt==clip.tracks.end()) {
                    clip.tracks.push_back({});
                    clip.tracks.back().jointIndex=static_cast<std::uint16_t>(jointIndex);
                    trackIt=std::prev(clip.tracks.end());
                }
                auto& track=*trackIt;
                const auto interpolation=channel.sampler->interpolation==cgltf_interpolation_type_step
                    ?graphics::AnimationInterpolation::Step:
                    channel.sampler->interpolation==cgltf_interpolation_type_cubic_spline
                    ?graphics::AnimationInterpolation::CubicSpline:
                    graphics::AnimationInterpolation::Linear;
                const bool cubic=interpolation==graphics::AnimationInterpolation::CubicSpline;
                const auto* times=channel.sampler->input;
                const auto* values=channel.sampler->output;
                if (times->type!=cgltf_type_scalar || times->count==0 ||
                    values->count!=(cubic?times->count*3:times->count)) {
                    error="glTF animation sampler has incompatible input/output counts";
                    return {false,error};
                }
                for(cgltf_size key=0;key<times->count;++key) {
                    cgltf_float timeValue[1]{};
                    if(!cgltf_accessor_read_float(times,key,timeValue,1)||
                       !std::isfinite(timeValue[0])||timeValue[0]<0.0f) {
                        error="glTF animation contains an invalid key time";
                        return {false,error};
                    }
                    clip.duration=std::max(clip.duration,timeValue[0]);
                    const cgltf_size valueIndex=cubic?key*3+1:key;
                    if(channel.target_path==cgltf_animation_path_type_translation ||
                       channel.target_path==cgltf_animation_path_type_scale) {
                        cgltf_float value[3]{},inTangent[3]{},outTangent[3]{};
                        if(!cgltf_accessor_read_float(values,valueIndex,value,3)) {
                            error="Could not read glTF animation vector key";
                            return {false,error};
                        }
                        if(cubic && (!cgltf_accessor_read_float(values,key*3,inTangent,3)||
                                     !cgltf_accessor_read_float(values,key*3+2,outTangent,3))) {
                            error="Could not read glTF cubic spline tangents";
                            return {false,error};
                        }
                        graphics::Vec3AnimationKey out;
                        out.time=timeValue[0];out.value={value[0],value[1],value[2]};
                        out.inTangent={inTangent[0],inTangent[1],inTangent[2]};
                        out.outTangent={outTangent[0],outTangent[1],outTangent[2]};
                        auto& keys=channel.target_path==cgltf_animation_path_type_translation
                            ?track.translations:track.scales;
                        auto& mode=channel.target_path==cgltf_animation_path_type_translation
                            ?track.translationInterpolation:track.scaleInterpolation;
                        mode=interpolation;keys.push_back(out);
                    } else if(channel.target_path==cgltf_animation_path_type_rotation) {
                        cgltf_float value[4]{},inTangent[4]{},outTangent[4]{};
                        if(!cgltf_accessor_read_float(values,valueIndex,value,4)) {
                            error="Could not read glTF animation rotation key";
                            return {false,error};
                        }
                        if(cubic && (!cgltf_accessor_read_float(values,key*3,inTangent,4)||
                                     !cgltf_accessor_read_float(values,key*3+2,outTangent,4))) {
                            error="Could not read glTF rotation spline tangents";
                            return {false,error};
                        }
                        graphics::QuaternionAnimationKey out;
                        out.time=timeValue[0];out.value={value[0],value[1],value[2],value[3]};
                        out.inTangent={inTangent[0],inTangent[1],inTangent[2],inTangent[3]};
                        out.outTangent={outTangent[0],outTangent[1],outTangent[2],outTangent[3]};
                        track.rotationInterpolation=interpolation;track.rotations.push_back(out);
                    }
                }
            }
            if (clip.duration>gmc::math::epsilon && !clip.tracks.empty())
                candidate.animations.push_back(std::move(clip));
        }
    }
    if (!candidate.materials.empty()) {
        const auto& first = candidate.materials.front();
        result.hasMaterial = true;
        result.baseColor = first.baseColor;
        result.roughness = first.roughness;
        result.metallic = first.metallic;
        result.albedoTexturePath = first.albedoTexturePath;
        result.albedoTexture = first.albedoTexture;
    }
    output = std::move(candidate);
    return result;
    } catch (const std::bad_alloc&) {
        return {false, "Not enough memory to import this model. Try a smaller or lower-poly GLB."};
    } catch (...) {
        return {false, "Unexpected error while importing the glTF/GLB model."};
    }
}

} // namespace gmc::assets
