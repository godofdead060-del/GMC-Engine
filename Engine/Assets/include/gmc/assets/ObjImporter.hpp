#pragma once

#include "gmc/graphics/Mesh.hpp"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <utility>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace gmc::assets {

// Small, dependency-free Wavefront OBJ importer. It supports positions, UVs,
// normals, positive/negative indices, polygon fan triangulation and generated
// normals when the source file does not provide them.
class ObjImporter {
public:
    struct Result {
        bool success{false};
        std::string error;
        std::size_t sourcePositions{};
        std::size_t outputVertices{};
        std::size_t triangles{};
    };

    [[nodiscard]] static Result Load(const std::filesystem::path& path,
                                     graphics::MeshData& output) {
        std::ifstream file(path);
        if (!file) return {false, "Could not open OBJ file: " + path.string()};
        return Parse(file, output);
    }

    [[nodiscard]] static Result Parse(std::istream& input,
                                      graphics::MeshData& output) {
        std::vector<math::Vec3> positions;
        std::vector<math::Vec2> texcoords;
        std::vector<math::Vec3> normals;
        graphics::MeshData candidate;
        std::vector<bool> hasNormal;
        std::unordered_map<Key, std::uint32_t, KeyHash> vertices;
        std::string line;
        std::size_t lineNumber = 0;

        while (std::getline(input, line)) {
            ++lineNumber;
            // Bound untrusted model complexity before it can exhaust mobile memory.
            if (line.size() > 1024u * 1024u)
                return Failure(lineNumber, "line exceeds 1 MiB safety limit");
            if (lineNumber > 5000000u)
                return Failure(lineNumber, "OBJ exceeds 5 million line safety limit");
            std::istringstream row(line);
            std::string kind;
            if (!(row >> kind) || kind.starts_with('#')) continue;

            if (kind == "v") {
                math::Vec3 value;
                if (!(row >> value.x >> value.y >> value.z) || !Finite(value))
                    return Failure(lineNumber, "invalid position");
                if (positions.size() >= 1500000u)
                    return Failure(lineNumber, "OBJ exceeds 1.5 million position limit");
                positions.push_back(value);
            } else if (kind == "vt") {
                math::Vec2 value;
                if (!(row >> value.x >> value.y) ||
                    !std::isfinite(value.x) || !std::isfinite(value.y))
                    return Failure(lineNumber, "invalid texture coordinate");
                if (texcoords.size() >= 2000000u)
                    return Failure(lineNumber, "OBJ exceeds 2 million texture-coordinate limit");
                texcoords.push_back(value);
            } else if (kind == "vn") {
                math::Vec3 value;
                if (!(row >> value.x >> value.y >> value.z) || !Finite(value))
                    return Failure(lineNumber, "invalid normal");
                if (normals.size() >= 2000000u)
                    return Failure(lineNumber, "OBJ exceeds 2 million normal limit");
                normals.push_back(value.normalized());
            } else if (kind == "f") {
                std::vector<std::uint32_t> face;
                std::string token;
                while (row >> token) {
                    if (!token.empty() && token.front() == '#') break;
                    Key key;
                    if (!ParseFaceToken(token, positions.size(), texcoords.size(),
                                        normals.size(), key))
                        return Failure(lineNumber, "invalid or out-of-range face index");
                    auto found = vertices.find(key);
                    if (found == vertices.end()) {
                        if (candidate.vertices.size() >=
                            static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()))
                            return Failure(lineNumber, "OBJ has too many vertices");
                        graphics::Vertex vertex;
                        vertex.position = positions[static_cast<std::size_t>(key.position)];
                        if (key.texcoord >= 0)
                            vertex.uv = texcoords[static_cast<std::size_t>(key.texcoord)];
                        const bool suppliedNormal = key.normal >= 0;
                        if (suppliedNormal)
                            vertex.normal = normals[static_cast<std::size_t>(key.normal)];
                        else
                            vertex.normal = {};
                        const auto index = static_cast<std::uint32_t>(candidate.vertices.size());
                        candidate.vertices.push_back(vertex);
                        hasNormal.push_back(suppliedNormal);
                        vertices.emplace(key, index);
                        face.push_back(index);
                    } else {
                        face.push_back(found->second);
                    }
                }
                if (face.size() < 3)
                    return Failure(lineNumber, "face must contain at least three vertices");
                for (std::size_t i = 1; i + 1 < face.size(); ++i) {
                    if (candidate.indices.size() > 6000000u - 3u)
                        return Failure(lineNumber, "OBJ exceeds 2 million triangle safety limit");
                    candidate.indices.push_back(face[0]);
                    candidate.indices.push_back(face[i]);
                    candidate.indices.push_back(face[i + 1]);
                    const auto& a = candidate.vertices[face[0]].position;
                    const auto& b = candidate.vertices[face[i]].position;
                    const auto& c = candidate.vertices[face[i + 1]].position;
                    const auto faceNormal = math::Vec3::cross(b - a, c - a).normalized();
                    for (const auto index : {face[0], face[i], face[i + 1]}) {
                        if (!hasNormal[index]) candidate.vertices[index].normal += faceNormal;
                    }
                }
            }
        }

        if (input.bad()) return {false, "I/O error while reading OBJ file"};
        if (positions.empty()) return {false, "OBJ contains no positions"};
        if (!candidate.IsValid()) return {false, "OBJ contains no valid triangle faces"};

        for (std::size_t i = 0; i < candidate.vertices.size(); ++i) {
            if (!hasNormal[i]) {
                auto normal = candidate.vertices[i].normal.normalized();
                candidate.vertices[i].normal =
                    normal.lengthSquared() > math::epsilon ? normal : math::Vec3{0, 1, 0};
            }
        }

        Result result;
        result.success = true;
        result.sourcePositions = positions.size();
        result.outputVertices = candidate.vertices.size();
        result.triangles = candidate.indices.size() / 3;
        output = std::move(candidate);
        return result;
    }

private:
    struct Key {
        int position{-1};
        int texcoord{-1};
        int normal{-1};
        bool operator==(const Key&) const = default;
    };
    struct KeyHash {
        std::size_t operator()(const Key& key) const noexcept {
            std::size_t h = static_cast<std::size_t>(key.position + 1);
            h = h * 16777619u ^ static_cast<std::size_t>(key.texcoord + 1);
            h = h * 16777619u ^ static_cast<std::size_t>(key.normal + 1);
            return h;
        }
    };

    static bool Finite(math::Vec3 value) noexcept {
        return std::isfinite(value.x) && std::isfinite(value.y) &&
               std::isfinite(value.z);
    }

    static bool ResolveIndex(int source, std::size_t count, int& result) noexcept {
        if (source == 0 || count > static_cast<std::size_t>(std::numeric_limits<int>::max())) return false;
        const auto resolved = source > 0
            ? static_cast<long long>(source - 1)
            : static_cast<long long>(count) + source;
        if (resolved < 0 || resolved >= static_cast<long long>(count)) return false;
        result = static_cast<int>(resolved);
        return true;
    }

    static bool ParseFaceToken(const std::string& token, std::size_t pCount,
                               std::size_t tCount, std::size_t nCount, Key& key) {
        std::istringstream parts(token);
        std::string p, t, n;
        if (!std::getline(parts, p, '/') || p.empty()) return false;
        std::getline(parts, t, '/');
        std::getline(parts, n, '/');
        try {
            std::size_t used = 0;
            const int rawPosition = std::stoi(p, &used);
            if (used != p.size() || !ResolveIndex(rawPosition, pCount, key.position))
                return false;
            if (!t.empty()) {
                const int rawTexcoord = std::stoi(t, &used);
                if (used != t.size() || !ResolveIndex(rawTexcoord, tCount, key.texcoord))
                    return false;
            }
            if (!n.empty()) {
                const int rawNormal = std::stoi(n, &used);
                if (used != n.size() || !ResolveIndex(rawNormal, nCount, key.normal))
                    return false;
            }
        } catch (...) {
            return false;
        }
        return true;
    }

    static Result Failure(std::size_t line, const char* message) {
        return {false, "OBJ line " + std::to_string(line) + ": " + message};
    }
};

} // namespace gmc::assets
