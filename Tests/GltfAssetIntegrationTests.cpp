#include "gmc/assets/GltfImporter.hpp"
#include "gmc/animation/AnimationSystem.hpp"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>

int main(int argc,char** argv) {
    if(argc!=3) {
        std::cerr<<"Usage: gmc_gltf_asset_tests <character.glb> <vehicle.glb>\n";
        return 2;
    }
    if(!std::filesystem::exists(argv[1])||!std::filesystem::exists(argv[2])) {
        std::cout<<"SKIP: external glTF fixtures are not present\n";
        return 77;
    }
    gmc::graphics::MeshData character;
    const auto characterResult=gmc::assets::GltfImporter::Load(argv[1],character);
    if(!characterResult.success) {
        std::cerr<<"Character import failed: "<<characterResult.error<<"\n";
        return 1;
    }
    if(!character.IsValid()||character.skeleton.joints.empty()||character.animations.empty()) {
        std::cerr<<"Character did not produce valid skinned geometry and animation clips\n";
        return 1;
    }
    bool hasWeightedVertex=false;
    for(const auto& vertex:character.vertices) {
        float total=0.0f;
        for(float weight:vertex.weights)total+=weight;
        if(total>0.0f)hasWeightedVertex=true;
        if(total>0.0f&&std::abs(total-1.0f)>0.02f) {
            std::cerr<<"Character has unnormalised skin weights\n";
            return 1;
        }
    }
    if(!hasWeightedVertex) {
        std::cerr<<"Character has no non-zero skin weights\n";
        return 1;
    }
    gmc::animation::SkeletalAnimationPlayer player;
    if(!player.Play(character,0,true)||!player.Update(0.1f)||
       player.JointMatrices().size()!=character.skeleton.joints.size()) {
        std::cerr<<"Character animation playback did not produce a joint palette\n";
        return 1;
    }

    gmc::graphics::MeshData vehicle;
    const auto vehicleResult=gmc::assets::GltfImporter::Load(argv[2],vehicle);
    if(!vehicleResult.success) {
        std::cerr<<"Vehicle import failed: "<<vehicleResult.error<<"\n";
        return 1;
    }
    if(!vehicle.IsValid()||vehicle.vertices.empty()||vehicle.indices.empty()||
       vehicle.materials.empty()||vehicle.submeshes.empty()) {
        std::cerr<<"Vehicle did not produce valid multi-part mesh/material data\n";
        return 1;
    }
    std::cout<<"PASS character: "<<character.vertices.size()<<" vertices, "
             <<character.skeleton.joints.size()<<" joints, "<<character.animations.size()
             <<" animation clips; vehicle: "<<vehicle.vertices.size()<<" vertices, "
             <<vehicle.submeshes.size()<<" submeshes, "<<vehicle.materials.size()<<" materials\n";
    return 0;
}
