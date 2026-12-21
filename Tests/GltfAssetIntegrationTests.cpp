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
    // Exercise the engine's maximum eight-influence vertex layout independently
    // of the external fixtures, which may only contain four influences.
    gmc::graphics::MeshData eightInfluenceMesh;
    eightInfluenceMesh.skeleton.joints.resize(8);
    gmc::graphics::Vertex weightedVertex;
    for(std::size_t i=0;i<8;++i) {
        weightedVertex.joints[i]=static_cast<std::uint16_t>(i);
        weightedVertex.weights[i]=0.125f;
    }
    eightInfluenceMesh.vertices={weightedVertex,weightedVertex,weightedVertex};
    eightInfluenceMesh.indices={0,1,2};
    if(!eightInfluenceMesh.IsValid()) {
        std::cerr<<"Eight-influence skin vertex failed mesh validation\\n";
        return 1;
    }
    eightInfluenceMesh.vertices[0].joints[7]=8;
    if(eightInfluenceMesh.IsValid()) {
        std::cerr<<"Out-of-range eighth joint index was accepted\\n";
        return 1;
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
    if(!player.Play(character,0,true)) {
        std::cerr<<"Character animation clip could not start\n";
        return 1;
    }
    const auto bindPalette=player.JointMatrices();
    if(!player.Update(0.1f)||player.JointMatrices().size()!=character.skeleton.joints.size()) {
        std::cerr<<"Character animation playback did not produce a joint palette\n";
        return 1;
    }
    bool animatedPoseChanged=false;
    for(std::size_t i=0;i<player.JointMatrices().size();++i) {
        for(std::size_t k=0;k<16;++k) {
            const float value=player.JointMatrices()[i].data[k];
            if(!std::isfinite(value)) {
                std::cerr<<"Character animation produced a non-finite joint matrix\n";
                return 1;
            }
            if(std::abs(value-bindPalette[i].data[k])>1.0e-5f)animatedPoseChanged=true;
        }
    }
    if(!animatedPoseChanged) {
        std::cerr<<"Character animation did not change the sampled joint pose\n";
        return 1;
    }

    if(!player.SetSpeed(2.0f)||std::abs(player.Speed()-2.0f)>1.0e-6f) {
        std::cerr<<"Skeletal animation speed control failed\n";
        return 1;
    }
    player.Pause();
    if(player.IsPlaying()||player.Update(0.1f)) {
        std::cerr<<"Skeletal animation pause control failed\n";
        return 1;
    }
    player.Resume();
    if(!player.IsPlaying()||!player.Seek(player.Duration()*0.5f)||
       std::abs(player.Time()-player.Duration()*0.5f)>1.0e-4f) {
        std::cerr<<"Skeletal animation resume or seek control failed\n";
        return 1;
    }
    player.SetLooping(false);
    if(!player.Update(player.Duration())) {
        std::cerr<<"Skeletal animation non-looping playback update failed\n";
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
    std::size_t importedTextureCount=0;
    auto countTextures=[&](const gmc::graphics::MeshData& mesh) {
        for(const auto& material:mesh.materials) {
            importedTextureCount+=material.albedoTexture?1u:0u;
            importedTextureCount+=material.metallicRoughnessTexture?1u:0u;
            importedTextureCount+=material.normalTexture?1u:0u;
            importedTextureCount+=material.occlusionTexture?1u:0u;
            importedTextureCount+=material.emissiveTexture?1u:0u;
        }
    };
    countTextures(character);countTextures(vehicle);
    if(importedTextureCount==0) {
        std::cerr<<"Neither real model produced a decoded material texture\n";
        return 1;
    }
    std::cout<<"PASS character: "<<character.vertices.size()<<" vertices, "
             <<character.skeleton.joints.size()<<" joints, "<<character.animations.size()
             <<" animation clips; vehicle: "<<vehicle.vertices.size()<<" vertices, "
             <<vehicle.submeshes.size()<<" submeshes, "<<vehicle.materials.size()
             <<" materials; decoded textures: "<<importedTextureCount<<"\n";
    return 0;
}
