#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
namespace gmc::assets {
using AssetId=std::uint64_t;
struct AssetRecord { AssetId id{};std::string path;std::string type; };
class AssetCatalog {
public:
    [[nodiscard]] AssetId Register(std::string path,std::string type) {
        auto it=byPath_.find(path);if(it!=byPath_.end())return it->second;
        const AssetId id=next_++;byPath_.emplace(path,id);records_.emplace(id,AssetRecord{id,std::move(path),std::move(type)});return id;
    }
    [[nodiscard]] const AssetRecord* Find(AssetId id) const noexcept {
        auto it=records_.find(id);return it==records_.end()?nullptr:&it->second;
    }
    [[nodiscard]] const AssetRecord* Find(const std::string& path) const noexcept {
        auto it=byPath_.find(path);return it==byPath_.end()?nullptr:Find(it->second);
    }
    bool Remove(AssetId id) {
        auto it=records_.find(id);if(it==records_.end())return false;
        byPath_.erase(it->second.path);records_.erase(it);return true;
    }
    [[nodiscard]] std::size_t Size() const noexcept{return records_.size();}
private:
    AssetId next_{1};
    std::unordered_map<AssetId,AssetRecord> records_;
    std::unordered_map<std::string,AssetId> byPath_;
};
} // namespace gmc::assets
