#include "gmc/assets/GltfImporter.hpp"
#include "gmc/animation/AnimationSystem.hpp"
#include <ktx.h>
#include <webp/encode.h>

#include <cassert>
#include <cmath>
#include <array>
#include <cstdint>
#include <fstream>
#include <vector>
#include <utility>
#include <iterator>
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
        std::cerr<<"Eight-influence skin vertex failed mesh validation\n";
        return 1;
    }
    eightInfluenceMesh.vertices[0].joints[7]=8;
    if(eightInfluenceMesh.IsValid()) {
        std::cerr<<"Out-of-range eighth joint index was accepted\n";
        return 1;
    }

    gmc::graphics::Skeleton cyclicSkeleton;
    cyclicSkeleton.joints.resize(2);
    cyclicSkeleton.joints[0].parent=1;
    cyclicSkeleton.joints[1].parent=0;
    if(cyclicSkeleton.IsValid()) {
        std::cerr<<"Cyclic skeletal hierarchy was accepted\n";
        return 1;
    }

    // Build a tiny glTF fixture with both JOINTS_0/WEIGHTS_0 and
    // JOINTS_1/WEIGHTS_1 so the importer is tested beyond the four-weight case.
    const auto fixtureDir=std::filesystem::temp_directory_path()/"gmc_eight_influence_fixture";
    std::error_code fixtureError;
    std::filesystem::remove_all(fixtureDir,fixtureError);
    std::filesystem::create_directories(fixtureDir,fixtureError);
    if(fixtureError) {
        std::cerr<<"Could not create eight-influence glTF fixture directory\n";
        return 1;
    }
    std::vector<std::uint8_t> binary;
    auto appendView=[&](const auto& values) {
        while(binary.size()%4u)binary.push_back(0);
        const std::size_t offset=binary.size();
        const auto* bytes=reinterpret_cast<const std::uint8_t*>(values.data());
        binary.insert(binary.end(),bytes,bytes+values.size()*sizeof(values[0]));
        return std::pair<std::size_t,std::size_t>{offset,binary.size()-offset};
    };
    const std::array<float,9> positions={0,0,0, 1,0,0, 0,1,0};
    const std::array<float,6> texcoords1={0.25f,0.5f, 0.75f,0.5f, 0.25f,0.75f};
    const std::array<std::uint16_t,12> joints0={0,1,2,3, 0,1,2,3, 0,1,2,3};
    const std::array<float,12> weights0={.125f,.125f,.125f,.125f, .125f,.125f,.125f,.125f, .125f,.125f,.125f,.125f};
    const std::array<std::uint16_t,12> joints1={4,5,6,7, 4,5,6,7, 4,5,6,7};
    const std::array<float,12> weights1={.125f,.125f,.125f,.125f, .125f,.125f,.125f,.125f, .125f,.125f,.125f,.125f};
    const std::array<std::uint16_t,3> indices={0,1,2};
    std::array<float,128> inverseBind{};
    for(std::size_t joint=0;joint<8;++joint)
        for(std::size_t axis=0;axis<4;++axis)inverseBind[joint*16+axis*5]=1.0f;
    const auto v0=appendView(positions),v1=appendView(joints0),v2=appendView(weights0);
    const auto v3=appendView(joints1),v4=appendView(weights1),v5=appendView(indices),v6=appendView(inverseBind),v7=appendView(texcoords1);
    const auto binaryPath=fixtureDir/"skin.bin";
    {
        std::ofstream stream(binaryPath,std::ios::binary);
        stream.write(reinterpret_cast<const char*>(binary.data()),static_cast<std::streamsize>(binary.size()));
        if(!stream) {
            std::cerr<<"Could not write eight-influence glTF binary fixture\n";
            return 1;
        }
    }
    auto viewJson=[](const auto& view) {
        return "{\"buffer\":0,\"byteOffset\":"+std::to_string(view.first)+
            ",\"byteLength\":"+std::to_string(view.second)+"}";
    };
    const auto texturePath=fixtureDir/"tex test.ppm";
    {
        std::ofstream texture(texturePath,std::ios::binary);
        texture<<"P3\n1 1\n255\n255 0 0\n";
        if(!texture) {
            std::cerr<<"Could not write glTF texture fixture\n";
            return 1;
        }
    }
    const auto gltfPath=fixtureDir/"skin.gltf";
    {
        std::ofstream stream(gltfPath);
        stream<<"{\"asset\":{\"version\":\"2.0\"},"
              <<"\"buffers\":[{\"uri\":\"skin.bin\",\"byteLength\":"<<binary.size()<<"}],"
              <<"\"bufferViews\":["<<viewJson(v0)<<","<<viewJson(v1)<<","<<viewJson(v2)<<","
              <<viewJson(v3)<<","<<viewJson(v4)<<","<<viewJson(v5)<<","<<viewJson(v6)<<","<<viewJson(v7)<<"],"
              <<"\"accessors\":["
              <<"{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
              <<"{\"bufferView\":1,\"componentType\":5123,\"count\":3,\"type\":\"VEC4\"},"
              <<"{\"bufferView\":2,\"componentType\":5126,\"count\":3,\"type\":\"VEC4\"},"
              <<"{\"bufferView\":3,\"componentType\":5123,\"count\":3,\"type\":\"VEC4\"},"
              <<"{\"bufferView\":4,\"componentType\":5126,\"count\":3,\"type\":\"VEC4\"},"
              <<"{\"bufferView\":5,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"},"
              <<"{\"bufferView\":6,\"componentType\":5126,\"count\":8,\"type\":\"MAT4\"},"
              <<"{\"bufferView\":7,\"componentType\":5126,\"count\":3,\"type\":\"VEC2\"}],"
              <<"\"images\":[{\"uri\":\"tex%20test.ppm\"}],"
              <<"\"samplers\":[{\"magFilter\":9728,\"minFilter\":9987,\"wrapS\":33071,\"wrapT\":33648}],"
              <<"\"textures\":[{\"source\":0,\"sampler\":0}],"
              <<"\"extensionsUsed\":[\"KHR_texture_transform\"],"
              <<"\"materials\":[{\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0,"
              <<"\"extensions\":{\"KHR_texture_transform\":{\"offset\":[0.25,0.5],"
              <<"\"rotation\":0.5,\"scale\":[2.0,3.0],\"texCoord\":1}}},"
              <<"\"metallicRoughnessTexture\":{\"index\":0}},"
              <<"\"normalTexture\":{\"index\":0,\"scale\":0.7},"
              <<"\"occlusionTexture\":{\"index\":0,\"strength\":0.4},"
              <<"\"emissiveTexture\":{\"index\":0},"
              <<"\"emissiveFactor\":[0.1,0.2,0.3]}],"
              <<"\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,"
              <<"\"JOINTS_0\":1,\"WEIGHTS_0\":2,\"JOINTS_1\":3,\"WEIGHTS_1\":4,\"TEXCOORD_1\":7},"
              <<"\"indices\":5,\"material\":0}]}],"
              <<"\"nodes\":[{\"name\":\"J0\"},{\"name\":\"J1\"},"
              <<"{\"name\":\"J2\"},{\"name\":\"J3\"},"
              <<"{\"name\":\"J4\"},{\"name\":\"J5\"},"
              <<"{\"name\":\"J6\"},{\"name\":\"J7\"},"
              <<"{\"mesh\":0,\"skin\":0}],"
              <<"\"skins\":[{\"inverseBindMatrices\":6,\"joints\":[0,1,2,3,4,5,6,7]}],"
              <<"\"scenes\":[{\"nodes\":[0,1,2,3,4,5,6,7,8]}],\"scene\":0}";
        if(!stream) {
            std::cerr<<"Could not write eight-influence glTF JSON fixture\n";
            return 1;
        }
    }
    gmc::graphics::MeshData eightInfluenceImported;
    const auto eightResult=gmc::assets::GltfImporter::Load(gltfPath,eightInfluenceImported);
    if(!eightResult.success||!eightInfluenceImported.IsValid()||
       eightInfluenceImported.skeleton.joints.size()!=8||eightInfluenceImported.vertices.empty()) {
        std::cerr<<"glTF importer failed eight-influence fixture: "<<eightResult.error<<"\n";
        return 1;
    }
    for(const auto& vertex:eightInfluenceImported.vertices) {
        float sum=0.0f;
        for(std::size_t i=0;i<8;++i) {
            if(vertex.joints[i]!=i||std::abs(vertex.weights[i]-0.125f)>1.0e-5f) {
                std::cerr<<"glTF importer lost a secondary skin influence\n";
                return 1;
            }
            sum+=vertex.weights[i];
        }
        if(std::abs(sum-1.0f)>1.0e-5f) {
            std::cerr<<"glTF importer did not normalize eight skin weights\n";
            return 1;
        }
    }
    if(eightInfluenceImported.materials.empty()) {
        std::cerr<<"glTF material was not imported\\n";
        return 1;
    }
    const auto& importedMaterial=eightInfluenceImported.materials[0];
    if(!importedMaterial.albedoTexture||!importedMaterial.metallicRoughnessTexture||
       !importedMaterial.normalTexture||!importedMaterial.occlusionTexture||
       !importedMaterial.emissiveTexture||importedMaterial.albedoTexture->width!=1||
       importedMaterial.albedoTexture->colorSpace!=gmc::graphics::TextureColorSpace::Srgb||
       importedMaterial.emissiveTexture->colorSpace!=gmc::graphics::TextureColorSpace::Srgb||
       importedMaterial.metallicRoughnessTexture->colorSpace!=gmc::graphics::TextureColorSpace::Linear||
       importedMaterial.normalTexture->colorSpace!=gmc::graphics::TextureColorSpace::Linear||
       importedMaterial.occlusionTexture->colorSpace!=gmc::graphics::TextureColorSpace::Linear||
       importedMaterial.albedoTexturePath.find("tex test.ppm")==std::string::npos||
       importedMaterial.albedoTexture->wrapS!=gmc::graphics::TextureWrap::ClampToEdge||
       importedMaterial.albedoTexture->wrapT!=gmc::graphics::TextureWrap::MirroredRepeat||
       importedMaterial.albedoTexture->magFilter!=gmc::graphics::TextureFilter::Nearest||
       importedMaterial.albedoTexture->minFilter!=gmc::graphics::TextureFilter::LinearMipmapLinear||
       std::abs(importedMaterial.normalScale-0.7f)>1.0e-5f||
       std::abs(importedMaterial.occlusionStrength-0.4f)>1.0e-5f||
       std::abs(importedMaterial.albedoUvTransform.offset.x-0.25f)>1.0e-5f||
       std::abs(importedMaterial.albedoUvTransform.offset.y-0.5f)>1.0e-5f||
       std::abs(importedMaterial.albedoUvTransform.scale.x-2.0f)>1.0e-5f||
       std::abs(importedMaterial.albedoUvTransform.scale.y-3.0f)>1.0e-5f||
       std::abs(importedMaterial.albedoUvTransform.rotation-0.5f)>1.0e-5f||
       importedMaterial.albedoUvTransform.texCoord!=1||
       std::abs(eightInfluenceImported.vertices[0].uv1.x-0.25f)>1.0e-5f||
       std::abs(eightInfluenceImported.vertices[0].uv1.y-0.5f)>1.0e-5f||
       std::abs(importedMaterial.emissiveFactor.x-0.1f)>1.0e-5f) {
        std::cerr<<"One or more glTF material texture slots or factors were not imported\\n";
        return 1;
    }
    std::ifstream jsonInput(gltfPath);
    std::string dataUriJson((std::istreambuf_iterator<char>(jsonInput)),std::istreambuf_iterator<char>());
    const std::string externalUri="tex%20test.ppm";
    const std::string embeddedUri="data:image/x-portable-pixmap,P3%0A1%201%0A255%0A255%200%200%0A";
    const auto uriPosition=dataUriJson.find(externalUri);
    if(uriPosition==std::string::npos) {
        std::cerr<<"Could not prepare embedded glTF texture test\n";
        return 1;
    }
    dataUriJson.replace(uriPosition,externalUri.size(),embeddedUri);
    const auto dataUriPath=fixtureDir/"skin_data_uri.gltf";
    { std::ofstream output(dataUriPath);output<<dataUriJson; }
    gmc::graphics::MeshData dataUriImported;
    const auto dataUriResult=gmc::assets::GltfImporter::Load(dataUriPath,dataUriImported);
    if(!dataUriResult.success||dataUriImported.materials.empty()||
       !dataUriImported.materials[0].albedoTexture) {
        std::cerr<<"Percent-encoded non-base64 glTF data URI was not imported: "
                 <<dataUriResult.error<<"\n";
        return 1;
    }
    // Exercise WebP decoding through an external glTF image URI.
    const std::array<std::uint8_t,4> codecPixel={32,128,224,255};
    std::uint8_t* webpBytes=nullptr;
    const std::size_t webpSize=WebPEncodeLosslessRGBA(
        codecPixel.data(),1,1,4,&webpBytes);
    if(webpSize==0||!webpBytes) {
        std::cerr<<"Could not encode WebP integration fixture\n";
        return 1;
    }
    const auto webpPath=fixtureDir/"texture.webp";
    {
        std::ofstream output(webpPath,std::ios::binary);
        output.write(reinterpret_cast<const char*>(webpBytes),static_cast<std::streamsize>(webpSize));
    }
    WebPFree(webpBytes);
    auto importTextureUri=[&](const std::string& uri,const std::string& fileName) {
        std::ifstream input(gltfPath);
        std::string json((std::istreambuf_iterator<char>(input)),std::istreambuf_iterator<char>());
        const auto at=json.find(externalUri);
        if(at==std::string::npos)return false;
        json.replace(at,externalUri.size(),uri);
        const auto path=fixtureDir/fileName;
        {std::ofstream output(path);output<<json;}
        gmc::graphics::MeshData imported;
        const auto result=gmc::assets::GltfImporter::Load(path,imported);
        return result.success&&!imported.materials.empty()&&
               imported.materials[0].albedoTexture&&
               imported.materials[0].albedoTexture->width==1&&
               imported.materials[0].albedoTexture->height==1;
    };
    if(!importTextureUri("texture.webp","skin_webp.gltf")) {
        std::cerr<<"WebP image was not decoded from a glTF external URI\n";
        return 1;
    }

    // Generate a real KTX2 BasisLZ fixture with libktx, then verify the
    // importer transcodes it to the engine's RGBA8 texture representation.
    ktxTextureCreateInfo ktxInfo{};
    ktxInfo.vkFormat=37; // VK_FORMAT_R8G8B8A8_UNORM
    ktxInfo.baseWidth=1;
    ktxInfo.baseHeight=1;
    ktxInfo.baseDepth=1;
    ktxInfo.numDimensions=2;
    ktxInfo.numLevels=1;
    ktxInfo.numLayers=1;
    ktxInfo.numFaces=1;
    ktxTexture2* basisTexture=nullptr;
    if(ktxTexture2_Create(&ktxInfo,KTX_TEXTURE_CREATE_ALLOC_STORAGE,&basisTexture)!=KTX_SUCCESS||
       !basisTexture) {
        std::cerr<<"Could not create KTX2 integration fixture\n";
        return 1;
    }
    const auto setKtxPixels=ktxTexture_SetImageFromMemory(
        ktxTexture(basisTexture),0,0,0,codecPixel.data(),codecPixel.size());
    const auto compressKtx= setKtxPixels==KTX_SUCCESS
        ?ktxTexture2_CompressBasis(basisTexture,128):setKtxPixels;
    const auto ktxPath=fixtureDir/"texture_basis.ktx2";
    const auto writeKtx=compressKtx==KTX_SUCCESS
        ?ktxTexture_WriteToNamedFile(ktxTexture(basisTexture),ktxPath.string().c_str())
        :compressKtx;
    ktxTexture_Destroy(ktxTexture(basisTexture));
    if(writeKtx!=KTX_SUCCESS||!importTextureUri("texture_basis.ktx2","skin_ktx2.gltf")) {
        std::cerr<<"KTX2 BasisLZ image was not transcoded from a glTF external URI\n";
        return 1;
    }

    std::filesystem::remove_all(fixtureDir,fixtureError);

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
