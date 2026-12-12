#pragma once
#include "gmc/assets/AssetCatalog.hpp"
#include <filesystem>
#include <string>
namespace gmc::assets {
struct ScanResult { std::size_t discovered{};std::size_t failed{}; };
class AssetScanner {
public:
    static ScanResult Scan(const std::filesystem::path& root,AssetCatalog& catalog){
        ScanResult result;std::error_code ec;
        if(!std::filesystem::exists(root,ec)||ec)return result;
        for(std::filesystem::recursive_directory_iterator it(root,std::filesystem::directory_options::skip_permission_denied,ec),end;it!=end;it.increment(ec)){
            if(ec){++result.failed;ec.clear();continue;}if(!it->is_regular_file(ec)){if(ec){++result.failed;ec.clear();}continue;}
            const auto ext=it->path().extension().string();std::string type="unknown";
            if(ext==".obj"||ext==".gltf"||ext==".glb"||ext==".fbx")type="model";
            else if(ext==".png"||ext==".jpg"||ext==".jpeg"||ext==".ktx")type="texture";
            else if(ext==".wav"||ext==".ogg"||ext==".mp3")type="audio";
            else if(ext==".vert"||ext==".frag"||ext==".glsl")type="shader";
            const auto id=catalog.Register(it->path().generic_string(),type);(void)id;++result.discovered;
        }return result;
    }
};
}
