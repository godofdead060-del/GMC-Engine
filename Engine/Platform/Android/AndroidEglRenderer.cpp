#include "AndroidEglRenderer.hpp"
#include "gmc/core/Log.hpp"
#include "gmc/core/Profiler.hpp"
#include "gmc/math/Math.hpp"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <android/native_window.h>
#include <cstdio>
#include <cstddef>
#include <array>
#include <limits>

namespace gmc::platform::android {
namespace {
void LogEglError(const char* stage) {
    char message[160]{};
    std::snprintf(message, sizeof(message), "%s failed. EGL error: 0x%04X",
                  stage, static_cast<unsigned int>(eglGetError()));
    Log::Write(LogLevel::Error, message);
}

GLuint CompileShader(GLenum type, const char* source) {
    const GLuint shader = glCreateShader(type);
    if (!shader) {
        Log::Write(LogLevel::Error, "glCreateShader failed.");
        return 0;
    }
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != GL_TRUE) {
        char message[1024]{};
        glGetShaderInfoLog(shader, sizeof(message), nullptr, message);
        Log::Write(LogLevel::Error, message);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}
}

bool AndroidEglRenderer::CreateSkyPipeline() {
    static constexpr char vertex[] =
        "#version 300 es\n"
        "out vec2 vUv;"
        "void main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);vUv=p*0.5;gl_Position=vec4(p*2.0-1.0,1.0,1.0);}";
    static constexpr char fragment[] =
        "#version 300 es\n"
        "precision mediump float;"
        "in vec2 vUv;uniform vec3 uSunDirection;out vec4 outColor;"
        "void main(){float h=clamp(vUv.y,0.0,1.0);"
        "vec3 horizon=vec3(0.78,0.84,0.91);vec3 zenith=vec3(0.12,0.32,0.62);"
        "vec3 sky=mix(horizon,zenith,smoothstep(0.02,0.96,h));"
        "vec2 sunUv=normalize(uSunDirection.xz)*0.22+vec2(0.72,0.70);"
        "float d=distance(vUv,sunUv);float glow=exp(-d*18.0)*0.24;"
        "float disc=1.0-smoothstep(0.018,0.024,d);"
        "sky+=vec3(1.0,0.72,0.36)*glow+vec3(1.0,0.94,0.78)*disc*0.8;"
        "outColor=vec4(sky,1.0);}";
    const GLuint vs=CompileShader(GL_VERTEX_SHADER,vertex);
    const GLuint fs=CompileShader(GL_FRAGMENT_SHADER,fragment);
    if(!vs||!fs){if(vs)glDeleteShader(vs);if(fs)glDeleteShader(fs);return false;}
    skyProgram_=glCreateProgram();
    if(!skyProgram_){glDeleteShader(vs);glDeleteShader(fs);return false;}
    glAttachShader(skyProgram_,vs);glAttachShader(skyProgram_,fs);glLinkProgram(skyProgram_);
    glDeleteShader(vs);glDeleteShader(fs);
    GLint linked=GL_FALSE;glGetProgramiv(skyProgram_,GL_LINK_STATUS,&linked);
    if(linked!=GL_TRUE){char message[1024]{};glGetProgramInfoLog(skyProgram_,sizeof(message),nullptr,message);Log::Write(LogLevel::Error,message);glDeleteProgram(skyProgram_);skyProgram_=0;return false;}
    skySunDirectionLocation_=glGetUniformLocation(skyProgram_,"uSunDirection");
    glGenVertexArrays(1,&skyVao_);
    return skyVao_!=0;
}

void AndroidEglRenderer::DrawSky() {
    if(!skyProgram_||!skyVao_)return;
    glViewport(viewportX_,viewportY_,viewportWidth_,viewportHeight_);
    glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glUseProgram(skyProgram_);
    if(skySunDirectionLocation_>=0)glUniform3f(skySunDirectionLocation_,-lightDirection_.x,-lightDirection_.y,-lightDirection_.z);
    glBindVertexArray(skyVao_);glDrawArrays(GL_TRIANGLES,0,3);
    glBindVertexArray(0);glUseProgram(0);glEnable(GL_CULL_FACE);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);
}
bool AndroidEglRenderer::CreateScenePipeline() {
    static constexpr char vertexShader[] =
        "#version 300 es\n"
        "layout(location=0) in vec3 aPosition; layout(location=1) in vec3 aNormal; layout(location=2) in vec2 aUv; layout(location=3) in vec3 aColor;\n"
        "layout(location=8) in vec2 aUv1;\n"
        "layout(location=4) in uvec4 aJoints; layout(location=5) in vec4 aWeights;\n"
        "layout(location=6) in uvec4 aJoints1; layout(location=7) in vec4 aWeights1;\n"
        "layout(std140) uniform SkinPalette { mat4 uJointMatrices[128]; }; uniform int uSkinningEnabled;\n"
        "uniform mat4 uMvp; uniform mat4 uModel; uniform mat4 uLightSpace; uniform vec3 uCameraPosition;\n"
        "out vec3 vNormal; out vec2 vUv; out vec2 vUv1; out vec3 vColor; out vec4 vShadowCoord; out vec3 vWorldPosition;\n"
        "void main(){mat4 skin=mat4(1.0);if(uSkinningEnabled==1&&(dot(aWeights,vec4(1.0))+dot(aWeights1,vec4(1.0)))>0.00001){skin=uJointMatrices[aJoints.x]*aWeights.x+uJointMatrices[aJoints.y]*aWeights.y+uJointMatrices[aJoints.z]*aWeights.z+uJointMatrices[aJoints.w]*aWeights.w;skin+=uJointMatrices[aJoints1.x]*aWeights1.x+uJointMatrices[aJoints1.y]*aWeights1.y+uJointMatrices[aJoints1.z]*aWeights1.z+uJointMatrices[aJoints1.w]*aWeights1.w;}vec4 local=skin*vec4(aPosition,1.0);vec4 world=uModel*local;vWorldPosition=world.xyz;vNormal=normalize(transpose(inverse(mat3(uModel*skin)))*aNormal);vUv=aUv;vUv1=aUv1;vColor=aColor;vShadowCoord=uLightSpace*world;gl_Position=uMvp*local;}\n";
    static constexpr char fragmentShader[] =
        "#version 300 es\nprecision mediump float;\n"
        "in vec3 vNormal;in vec2 vUv;in vec2 vUv1;in vec3 vColor;in vec4 vShadowCoord;in vec3 vWorldPosition;\n"
        "uniform vec3 uLightDirection;uniform vec3 uBaseColor;uniform vec3 uEnvironmentColor;uniform vec3 uEnvironmentGroundColor;uniform float uEnvironmentIntensity;uniform float uAmbient;uniform float uLightIntensity;\n"
        "uniform float uRoughness;uniform float uMetallic;uniform sampler2D uAlbedoTexture;uniform int uHasTexture;\n"
        "uniform sampler2D uMetallicRoughnessTexture;uniform sampler2D uNormalTexture;uniform sampler2D uOcclusionTexture;uniform sampler2D uEmissiveTexture;\n"
        "uniform int uHasMetallicRoughness;uniform int uHasNormal;uniform int uHasOcclusion;uniform int uHasEmissive;\n"
        "uniform float uNormalScale;uniform float uOcclusionStrength;uniform vec3 uEmissiveFactor;\n"
        "uniform vec2 uAlbedoUvOffset,uAlbedoUvScale,uMrUvOffset,uMrUvScale,uNormalUvOffset,uNormalUvScale,uAoUvOffset,uAoUvScale,uEmissiveUvOffset,uEmissiveUvScale;uniform float uAlbedoUvRotation,uMrUvRotation,uNormalUvRotation,uAoUvRotation,uEmissiveUvRotation;\n"
        "uniform int uAlbedoUvSet,uMrUvSet,uNormalUvSet,uAoUvSet,uEmissiveUvSet;\n"
        "uniform sampler2D uShadowMap;uniform int uShadowsEnabled;uniform vec3 uCameraPosition;\n"
        "struct SpotLight{vec3 position;vec3 direction;vec3 color;float intensity;float range;float innerCos;float outerCos;};uniform SpotLight uSpotLights[4];uniform int uSpotLightCount;out vec4 outColor;\n"
        "float DistributionGGX(vec3 N,vec3 H,float roughness){float a=roughness*roughness;float a2=a*a;float NdotH=max(dot(N,H),0.0);float NdotH2=NdotH*NdotH;float d=NdotH2*(a2-1.0)+1.0;return a2/max(3.14159265*d*d,0.000001);}"
        "float GeometrySchlickGGX(float NdotV,float roughness){float r=roughness+1.0;float k=(r*r)/8.0;return NdotV/max(NdotV*(1.0-k)+k,0.000001);}"
        "float GeometrySmith(vec3 N,vec3 V,vec3 L,float roughness){return GeometrySchlickGGX(max(dot(N,V),0.0),roughness)*GeometrySchlickGGX(max(dot(N,L),0.0),roughness);}"
        "vec3 FresnelSchlick(float cosTheta,vec3 F0){return F0+(1.0-F0)*pow(clamp(1.0-cosTheta,0.0,1.0),5.0);}"
        "vec2 ApplyUv(int set,vec2 offset,vec2 scale,float rotation){vec2 uv=set==1?vUv1:vUv;vec2 p=uv*scale;float c=cos(rotation),s=sin(rotation);return offset+vec2(c*p.x-s*p.y,s*p.x+c*p.y);}"
        "void main(){vec3 n=normalize(vNormal);vec3 l=normalize(-uLightDirection);vec3 v=normalize(uCameraPosition-vWorldPosition);vec3 h=normalize(v+l);"
        "float NdotL=max(dot(n,l),0.0);float NdotV=max(dot(n,v),0.0);float roughness=clamp(uRoughness,0.045,1.0);float metallic=clamp(uMetallic,0.0,1.0);"
        "vec2 albedoUv=ApplyUv(uAlbedoUvSet,uAlbedoUvOffset,uAlbedoUvScale,uAlbedoUvRotation);vec3 base=uBaseColor*vColor;if(uHasTexture==1)base*=texture(uAlbedoTexture,albedoUv).rgb;"
        "if(uHasMetallicRoughness==1){vec2 mrUv=ApplyUv(uMrUvSet,uMrUvOffset,uMrUvScale,uMrUvRotation);vec4 mr=texture(uMetallicRoughnessTexture,mrUv);roughness=clamp(roughness*mr.g,0.045,1.0);metallic=clamp(metallic*mr.b,0.0,1.0);}"
        "if(uHasNormal==1){vec2 normalUv=ApplyUv(uNormalUvSet,uNormalUvOffset,uNormalUvScale,uNormalUvRotation);vec3 mapN=texture(uNormalTexture,normalUv).xyz*2.0-1.0;mapN.xy*=uNormalScale;vec3 dp1=dFdx(vWorldPosition),dp2=dFdy(vWorldPosition);vec2 duv1=dFdx(normalUv),duv2=dFdy(normalUv);vec3 t=normalize(dp1*duv2.y-dp2*duv1.y);vec3 b=normalize(-dp1*duv2.x+dp2*duv1.x);n=normalize(mat3(t,b,n)*mapN);}"
        "vec3 F0=mix(vec3(0.04),base,metallic);"
        "float D=DistributionGGX(n,h,roughness);float G=GeometrySmith(n,v,l,roughness);vec3 F=FresnelSchlick(max(dot(h,v),0.0),F0);"
        "vec3 numerator=D*G*F;float denominator=max(4.0*NdotV*NdotL,0.001);vec3 specular=numerator/denominator;"
        "vec3 kS=F;vec3 kD=(vec3(1.0)-kS)*(1.0-metallic);float visibility=1.0;"
        "if(uShadowsEnabled==1){vec3 p=vShadowCoord.xyz/vShadowCoord.w;p=p*0.5+0.5;"
        "if(p.x>=0.0&&p.x<=1.0&&p.y>=0.0&&p.y<=1.0&&p.z>=0.0&&p.z<=1.0){"
        "float bias=max(0.0018*(1.0-dot(n,l)),0.00035);vec2 texel=1.0/vec2(textureSize(uShadowMap,0));float shadow=0.0;for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){float closest=texture(uShadowMap,p.xy+vec2(x,y)*texel).r;shadow+=(p.z-bias>closest)?1.0:0.0;}visibility=1.0-(shadow/9.0)*0.58;}}"
        "vec3 direct=(kD*base/3.14159265+specular)*uLightIntensity*NdotL*visibility;vec3 spotContribution=vec3(0.0);for(int i=0;i<4;++i){if(i<uSpotLightCount){vec3 toSurface=vWorldPosition-uSpotLights[i].position;float distanceToLight=length(toSurface);vec3 fromLight=toSurface/max(distanceToLight,0.0001);float cone=smoothstep(uSpotLights[i].outerCos,uSpotLights[i].innerCos,dot(fromLight,normalize(uSpotLights[i].direction)));float attenuation=pow(clamp(1.0-distanceToLight/max(uSpotLights[i].range,0.001),0.0,1.0),2.0);float diffuse=max(dot(n,-fromLight),0.0);spotContribution+=base*uSpotLights[i].color*uSpotLights[i].intensity*diffuse*cone*attenuation;}}"
        "vec3 envDiffuse=mix(uEnvironmentGroundColor,uEnvironmentColor,clamp(n.y*0.5+0.5,0.0,1.0));vec3 reflected=reflect(-v,n);vec3 envReflection=mix((uEnvironmentColor+uEnvironmentGroundColor)*0.5,mix(uEnvironmentGroundColor,uEnvironmentColor,clamp(reflected.y*0.5+0.5,0.0,1.0)),1.0-roughness*0.85);float ao=1.0;if(uHasOcclusion==1)ao=mix(1.0,texture(uOcclusionTexture,ApplyUv(uAoUvSet,uAoUvOffset,uAoUvScale,uAoUvRotation)).r,uOcclusionStrength);vec3 emissive=uHasEmissive==1?texture(uEmissiveTexture,ApplyUv(uEmissiveUvSet,uEmissiveUvOffset,uEmissiveUvScale,uEmissiveUvRotation)).rgb*uEmissiveFactor:vec3(0.0);vec3 ambient=(base*envDiffuse*uAmbient*(1.0-metallic)+F*envReflection*uEnvironmentIntensity*(1.0-roughness*0.65))*ao;vec3 fillDirection=normalize(vec3(-l.x*0.65,0.72,-l.z*0.65));float fillNdotL=max(dot(n,fillDirection),0.0);vec3 fillContribution=base*vec3(0.58,0.68,0.82)*fillNdotL*0.28*(1.0-metallic);vec3 mapped=direct+spotContribution+ambient+fillContribution+emissive;mapped=mapped/(mapped+vec3(1.0));"
        "mapped=pow(max(mapped,vec3(0.0)),vec3(1.0/2.2));outColor=vec4(mapped,1.0);}\n";

    const GLuint vs = CompileShader(GL_VERTEX_SHADER, vertexShader);
    const GLuint fs = CompileShader(GL_FRAGMENT_SHADER, fragmentShader);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return false;
    }

    program_ = glCreateProgram();
    if (!program_) {
        glDeleteShader(vs);
        glDeleteShader(fs);
        Log::Write(LogLevel::Error, "glCreateProgram failed.");
        return false;
    }
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = GL_FALSE;
    glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        char message[1024]{};
        glGetProgramInfoLog(program_, sizeof(message), nullptr, message);
        Log::Write(LogLevel::Error, message);
        DestroyScenePipeline();
        return false;
    }

    mvpLocation_ = glGetUniformLocation(program_, "uMvp");
    modelLocation_ = glGetUniformLocation(program_, "uModel");
    lightLocation_ = glGetUniformLocation(program_, "uLightDirection");
    colorLocation_ = glGetUniformLocation(program_, "uBaseColor");
    ambientLocation_ = glGetUniformLocation(program_, "uAmbient");
    environmentColorLocation_=glGetUniformLocation(program_,"uEnvironmentColor");
    environmentGroundColorLocation_=glGetUniformLocation(program_,"uEnvironmentGroundColor");
    environmentIntensityLocation_=glGetUniformLocation(program_,"uEnvironmentIntensity");
    intensityLocation_ = glGetUniformLocation(program_, "uLightIntensity");
    roughnessLocation_ = glGetUniformLocation(program_, "uRoughness");
    metallicLocation_ = glGetUniformLocation(program_, "uMetallic");
    textureLocation_ = glGetUniformLocation(program_, "uAlbedoTexture");
    hasTextureLocation_ = glGetUniformLocation(program_, "uHasTexture");
    metallicRoughnessTextureLocation_=glGetUniformLocation(program_,"uMetallicRoughnessTexture");
    normalTextureLocation_=glGetUniformLocation(program_,"uNormalTexture");
    occlusionTextureLocation_=glGetUniformLocation(program_,"uOcclusionTexture");
    emissiveTextureLocation_=glGetUniformLocation(program_,"uEmissiveTexture");
    hasMetallicRoughnessLocation_=glGetUniformLocation(program_,"uHasMetallicRoughness");
    hasNormalLocation_=glGetUniformLocation(program_,"uHasNormal");
    hasOcclusionLocation_=glGetUniformLocation(program_,"uHasOcclusion");
    hasEmissiveLocation_=glGetUniformLocation(program_,"uHasEmissive");
    normalScaleLocation_=glGetUniformLocation(program_,"uNormalScale");
    occlusionStrengthLocation_=glGetUniformLocation(program_,"uOcclusionStrength");
    emissiveFactorLocation_=glGetUniformLocation(program_,"uEmissiveFactor");
    const char* uvOffsetNames[5]={"uAlbedoUvOffset","uMrUvOffset","uNormalUvOffset","uAoUvOffset","uEmissiveUvOffset"};
    const char* uvScaleNames[5]={"uAlbedoUvScale","uMrUvScale","uNormalUvScale","uAoUvScale","uEmissiveUvScale"};
    const char* uvRotationNames[5]={"uAlbedoUvRotation","uMrUvRotation","uNormalUvRotation","uAoUvRotation","uEmissiveUvRotation"};
    const char* uvSetNames[5]={"uAlbedoUvSet","uMrUvSet","uNormalUvSet","uAoUvSet","uEmissiveUvSet"};
    for(std::size_t i=0;i<5;++i){
        textureUvOffsetLocations_[i]=glGetUniformLocation(program_,uvOffsetNames[i]);
        textureUvScaleLocations_[i]=glGetUniformLocation(program_,uvScaleNames[i]);
        textureUvRotationLocations_[i]=glGetUniformLocation(program_,uvRotationNames[i]);
        textureUvSetLocations_[i]=glGetUniformLocation(program_,uvSetNames[i]);
    }
    lightSpaceLocation_=glGetUniformLocation(program_,"uLightSpace");
    shadowMapLocation_=glGetUniformLocation(program_,"uShadowMap");
    shadowsEnabledLocation_=glGetUniformLocation(program_,"uShadowsEnabled");
    cameraPositionLocation_=glGetUniformLocation(program_,"uCameraPosition");
    spotLightCountLocation_=glGetUniformLocation(program_,"uSpotLightCount");
    for(std::size_t i=0;i<4;++i){const std::string base="uSpotLights["+std::to_string(i)+"].";spotPositionLocations_[i]=glGetUniformLocation(program_,(base+"position").c_str());spotDirectionLocations_[i]=glGetUniformLocation(program_,(base+"direction").c_str());spotColorLocations_[i]=glGetUniformLocation(program_,(base+"color").c_str());spotIntensityLocations_[i]=glGetUniformLocation(program_,(base+"intensity").c_str());spotRangeLocations_[i]=glGetUniformLocation(program_,(base+"range").c_str());spotInnerLocations_[i]=glGetUniformLocation(program_,(base+"innerCos").c_str());spotOuterLocations_[i]=glGetUniformLocation(program_,(base+"outerCos").c_str());}
    skinningEnabledLocation_=glGetUniformLocation(program_,"uSkinningEnabled");
    const GLuint skinBlock=glGetUniformBlockIndex(program_,"SkinPalette");
    if(skinBlock!=GL_INVALID_INDEX)glUniformBlockBinding(program_,skinBlock,0);
    glGenBuffers(1,&skinUbo_);glBindBuffer(GL_UNIFORM_BUFFER,skinUbo_);
    glBufferData(GL_UNIFORM_BUFFER,128u*16u*sizeof(float),nullptr,GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER,0,skinUbo_);glBindBuffer(GL_UNIFORM_BUFFER,0);

    // Initial backend uses a unit cube mesh; scene entities supply their own transforms and colors.
    static constexpr float vertices[] = {
        -1,-1, 1, 0,0,1,   1,-1, 1, 0,0,1,   1, 1, 1, 0,0,1,  -1, 1, 1, 0,0,1,
         1,-1,-1, 0,0,-1, -1,-1,-1, 0,0,-1, -1, 1,-1, 0,0,-1,  1, 1,-1, 0,0,-1,
         1,-1, 1, 1,0,0,   1,-1,-1, 1,0,0,   1, 1,-1, 1,0,0,   1, 1, 1, 1,0,0,
        -1,-1,-1,-1,0,0,  -1,-1, 1,-1,0,0,  -1, 1, 1,-1,0,0,  -1, 1,-1,-1,0,0,
        -1, 1, 1, 0,1,0,   1, 1, 1, 0,1,0,   1, 1,-1, 0,1,0,  -1, 1,-1, 0,1,0,
        -1,-1,-1,0,-1,0,   1,-1,-1,0,-1,0,  1,-1, 1,0,-1,0,  -1,-1, 1,0,-1,0
    };
    static constexpr unsigned short indices[] = {
         0, 1, 2,  2, 3, 0,  4, 5, 6,  6, 7, 4,
         8, 9,10, 10,11, 8, 12,13,14, 14,15,12,
        16,17,18, 18,19,16, 20,21,22, 22,23,20
    };

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ebo_);
    if (!vao_ || !vbo_ || !ebo_) {
        Log::Write(LogLevel::Error, "Failed to create cube GPU buffers.");
        DestroyScenePipeline();
        return false;
    }

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                          reinterpret_cast<void*>(3 * sizeof(float)));
    glBindVertexArray(0);
    if(glGetError()!=GL_NO_ERROR)return false;
    (void)CreateShadowResources();
    return true;
}

bool AndroidEglRenderer::CreateSpritePipeline() {
    static constexpr char vertexSource[] =
        "#version 300 es\n"
        "layout(location=0) in vec2 aPosition; layout(location=1) in vec2 aUv;\n"
        "uniform vec2 uViewport; uniform vec2 uCamera; uniform vec2 uZoom; uniform float uCameraRotation;\n"
        "uniform vec2 uPosition; uniform vec2 uSize; uniform vec2 uOrigin; uniform float uRotation;\n"
        "uniform vec4 uSource; uniform vec2 uTextureSize; uniform vec2 uFlip; out vec2 vUv;\n"
        "void main(){vec2 p=(aPosition-uOrigin)*uSize;float c=cos(uRotation),s=sin(uRotation);p=mat2(c,-s,s,c)*p+uPosition-uCamera;"
        "c=cos(-uCameraRotation);s=sin(-uCameraRotation);p=mat2(c,-s,s,c)*p;vec2 screen=uViewport*0.5+p*uZoom;"
        "vec2 ndc=screen/uViewport*2.0-1.0;gl_Position=vec4(ndc.x,-ndc.y,0.0,1.0);"
        "vec2 uv=aUv;if(uFlip.x>0.5)uv.x=1.0-uv.x;if(uFlip.y>0.5)uv.y=1.0-uv.y;"
        "vUv=(uSource.xy+uv*uSource.zw)/uTextureSize;}\n";
    static constexpr char fragmentSource[] =
        "#version 300 es\nprecision mediump float;in vec2 vUv;uniform sampler2D uTexture;uniform vec4 uTint;out vec4 outColor;"
        "void main(){outColor=texture(uTexture,vUv)*uTint;}\n";
    const GLuint vs=CompileShader(GL_VERTEX_SHADER,vertexSource);
    const GLuint fs=CompileShader(GL_FRAGMENT_SHADER,fragmentSource);
    if(!vs||!fs){if(vs)glDeleteShader(vs);if(fs)glDeleteShader(fs);return false;}
    spriteProgram_=glCreateProgram();
    glAttachShader(spriteProgram_,vs);glAttachShader(spriteProgram_,fs);glLinkProgram(spriteProgram_);
    glDeleteShader(vs);glDeleteShader(fs);
    GLint linked=GL_FALSE;glGetProgramiv(spriteProgram_,GL_LINK_STATUS,&linked);
    if(linked!=GL_TRUE){char message[512]{};glGetProgramInfoLog(spriteProgram_,sizeof(message),nullptr,message);Log::Write(LogLevel::Error,message);glDeleteProgram(spriteProgram_);spriteProgram_=0;return false;}
    spriteViewportLocation_=glGetUniformLocation(spriteProgram_,"uViewport");
    spriteCameraLocation_=glGetUniformLocation(spriteProgram_,"uCamera");
    spriteZoomLocation_=glGetUniformLocation(spriteProgram_,"uZoom");
    spriteCameraRotationLocation_=glGetUniformLocation(spriteProgram_,"uCameraRotation");
    spritePositionLocation_=glGetUniformLocation(spriteProgram_,"uPosition");
    spriteSizeLocation_=glGetUniformLocation(spriteProgram_,"uSize");
    spriteOriginLocation_=glGetUniformLocation(spriteProgram_,"uOrigin");
    spriteRotationLocation_=glGetUniformLocation(spriteProgram_,"uRotation");
    spriteTintLocation_=glGetUniformLocation(spriteProgram_,"uTint");
    spriteSourceLocation_=glGetUniformLocation(spriteProgram_,"uSource");
    spriteTextureSizeLocation_=glGetUniformLocation(spriteProgram_,"uTextureSize");
    spriteFlipLocation_=glGetUniformLocation(spriteProgram_,"uFlip");
    spriteTextureLocation_=glGetUniformLocation(spriteProgram_,"uTexture");
    static constexpr float vertices[]={0,0,0,0, 1,0,1,0, 0,1,0,1, 1,1,1,1};
    glGenVertexArrays(1,&spriteVao_);glGenBuffers(1,&spriteVbo_);
    if(!spriteVao_||!spriteVbo_)return false;
    glBindVertexArray(spriteVao_);glBindBuffer(GL_ARRAY_BUFFER,spriteVbo_);
    glBufferData(GL_ARRAY_BUFFER,sizeof(vertices),vertices,GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,4*sizeof(float),nullptr);
    glEnableVertexAttribArray(1);glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,4*sizeof(float),reinterpret_cast<void*>(2*sizeof(float)));
    glBindVertexArray(0);
    return glGetError()==GL_NO_ERROR;
}

bool AndroidEglRenderer::CreateShadowResources() {
    static constexpr char vsSource[] =
        "#version 300 es\n"
        "layout(location=0) in vec3 aPosition; layout(location=4) in uvec4 aJoints; layout(location=5) in vec4 aWeights; "
        "layout(location=6) in uvec4 aJoints1; layout(location=7) in vec4 aWeights1; "
        "layout(std140) uniform SkinPalette { mat4 uJointMatrices[128]; }; uniform int uSkinningEnabled; uniform mat4 uLightMvp; "
        "void main(){mat4 skin=mat4(1.0);if(uSkinningEnabled==1&&(dot(aWeights,vec4(1.0))+dot(aWeights1,vec4(1.0)))>0.00001){skin=uJointMatrices[aJoints.x]*aWeights.x+uJointMatrices[aJoints.y]*aWeights.y+uJointMatrices[aJoints.z]*aWeights.z+uJointMatrices[aJoints.w]*aWeights.w;skin+=uJointMatrices[aJoints1.x]*aWeights1.x+uJointMatrices[aJoints1.y]*aWeights1.y+uJointMatrices[aJoints1.z]*aWeights1.z+uJointMatrices[aJoints1.w]*aWeights1.w;}gl_Position=uLightMvp*skin*vec4(aPosition,1.0);}";
    static constexpr char fsSource[] =
        "#version 300 es\n"
        "precision highp float; void main() {}";
    GLuint vs=CompileShader(GL_VERTEX_SHADER,vsSource),fs=CompileShader(GL_FRAGMENT_SHADER,fsSource);
    if(!vs||!fs){if(vs)glDeleteShader(vs);if(fs)glDeleteShader(fs);return false;}
    shadowProgram_=glCreateProgram();glAttachShader(shadowProgram_,vs);glAttachShader(shadowProgram_,fs);glLinkProgram(shadowProgram_);glDeleteShader(vs);glDeleteShader(fs);
    GLint linked=GL_FALSE;glGetProgramiv(shadowProgram_,GL_LINK_STATUS,&linked);if(linked!=GL_TRUE){glDeleteProgram(shadowProgram_);shadowProgram_=0;return false;}
    shadowLightMvpLocation_=glGetUniformLocation(shadowProgram_,"uLightMvp");
    shadowSkinningEnabledLocation_=glGetUniformLocation(shadowProgram_,"uSkinningEnabled");
    const GLuint skinBlock=glGetUniformBlockIndex(shadowProgram_,"SkinPalette");
    if(skinBlock!=GL_INVALID_INDEX)glUniformBlockBinding(shadowProgram_,skinBlock,0);
    glGenTextures(1,&shadowTexture_);glBindTexture(GL_TEXTURE_2D,shadowTexture_);
    glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,shadowMapSize_,shadowMapSize_,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1,&shadowFramebuffer_);glBindFramebuffer(GL_FRAMEBUFFER,shadowFramebuffer_);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,shadowTexture_,0);
    const GLenum none=GL_NONE;glDrawBuffers(1,&none);glReadBuffer(GL_NONE);
    const bool ok=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;glBindFramebuffer(GL_FRAMEBUFFER,0);
    if(!ok){if(shadowFramebuffer_)glDeleteFramebuffers(1,&shadowFramebuffer_);if(shadowTexture_)glDeleteTextures(1,&shadowTexture_);if(shadowProgram_)glDeleteProgram(shadowProgram_);shadowFramebuffer_=shadowTexture_=shadowProgram_=0;return false;}
    Log::Write(LogLevel::Info,"GMC directional shadow map initialized.");return true;
}

void AndroidEglRenderer::DestroyScenePipeline() noexcept {
    if (ebo_) glDeleteBuffers(1, &ebo_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (program_) glDeleteProgram(program_);
    if (skyProgram_) glDeleteProgram(skyProgram_);
    if (skyVao_) glDeleteVertexArrays(1,&skyVao_);
    if(shadowFramebuffer_)glDeleteFramebuffers(1,&shadowFramebuffer_);
    if(shadowTexture_)glDeleteTextures(1,&shadowTexture_);
    if(shadowProgram_)glDeleteProgram(shadowProgram_);
    ebo_ = vbo_ = vao_ = program_ = 0;
    shadowFramebuffer_=shadowTexture_=shadowProgram_=0;
    skyProgram_=skyVao_=0;skySunDirectionLocation_=-1;
    mvpLocation_ = modelLocation_ = lightLocation_ = colorLocation_ = -1;
    skinningEnabledLocation_=-1;
    ambientLocation_ = intensityLocation_ = roughnessLocation_ = metallicLocation_ = textureLocation_ = hasTextureLocation_ = -1;
    environmentColorLocation_=environmentGroundColorLocation_=environmentIntensityLocation_=-1;
    lightSpaceLocation_=shadowMapLocation_=shadowsEnabledLocation_=cameraPositionLocation_=shadowLightMvpLocation_=-1;shadowSkinningEnabledLocation_=-1;
}

bool AndroidEglRenderer::Initialize(void* nativeWindow) {
    auto* window = static_cast<ANativeWindow*>(nativeWindow);
    if (!window) {
        Log::Write(LogLevel::Error, "Android native window is null.");
        return false;
    }

    display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display_ == EGL_NO_DISPLAY) { LogEglError("eglGetDisplay"); Shutdown(); return false; }
    if (!eglInitialize(display_, nullptr, nullptr)) { LogEglError("eglInitialize"); Shutdown(); return false; }

    // Some Android GPU drivers do not expose an ES3 window config with a
    // 24-bit depth buffer. Retry with progressively less restrictive depth/
    // alpha requirements instead of leaving the editor on a permanent black screen.
    const EGLint configCandidates[][17] = {
        {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
         EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
         EGL_DEPTH_SIZE, 24, EGL_NONE},
        {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
         EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
         EGL_DEPTH_SIZE, 16, EGL_NONE},
        {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
         EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
         EGL_DEPTH_SIZE, 16, EGL_NONE}
    };
    EGLConfig config{};
    EGLint configCount = 0;
    bool configFound = false;
    for (const auto& attributes : configCandidates) {
        configCount = 0;
        if (eglChooseConfig(display_, attributes, &config, 1, &configCount) && configCount > 0) {
            configFound = true;
            break;
        }
    }
    if (!configFound) {
        LogEglError("eglChooseConfig (all ES3 config candidates failed)");
        Shutdown();
        return false;
    }

    // EGL window surfaces must use the native visual format selected by EGL.
    // Explicitly align the Android native window before creating the surface;
    // otherwise some device drivers accept the config but later render a black
    // buffer because the window and EGL config formats do not match.
    EGLint nativeVisualId = 0;
    if (!eglGetConfigAttrib(display_, config, EGL_NATIVE_VISUAL_ID, &nativeVisualId)) {
        LogEglError("eglGetConfigAttrib(EGL_NATIVE_VISUAL_ID)");
        Shutdown();
        return false;
    }
    if (nativeVisualId > 0) {
        const int geometryResult = ANativeWindow_setBuffersGeometry(window, 0, 0, nativeVisualId);
        if (geometryResult != 0) {
            char message[160]{};
            std::snprintf(message, sizeof(message),
                          "ANativeWindow_setBuffersGeometry returned %d for EGL visual %d",
                          geometryResult, nativeVisualId);
            Log::Write(LogLevel::Warning, message);
        }
    }

    const EGLint contextAttributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, contextAttributes);
    if (context_ == EGL_NO_CONTEXT) { LogEglError("eglCreateContext"); Shutdown(); return false; }
    surface_ = eglCreateWindowSurface(display_, config, window, nullptr);
    if (surface_ == EGL_NO_SURFACE) { LogEglError("eglCreateWindowSurface"); Shutdown(); return false; }
    if (!eglMakeCurrent(display_, surface_, surface_, context_)) { LogEglError("eglMakeCurrent"); Shutdown(); return false; }

    width_ = ANativeWindow_getWidth(window);
    height_ = ANativeWindow_getHeight(window);
    viewportWidth_ = width_;
    viewportHeight_ = height_;
    if (width_ < 1) width_ = 1;
    if (height_ < 1) height_ = 1;
    glViewport(0, 0, width_, height_);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    const GLubyte* version = glGetString(GL_VERSION);
    const GLubyte* deviceRenderer = glGetString(GL_RENDERER);
    if (version) Log::Write(LogLevel::Info, "OpenGL ES: " + std::string(reinterpret_cast<const char*>(version)));
    if (deviceRenderer) Log::Write(LogLevel::Info, "GPU renderer: " + std::string(reinterpret_cast<const char*>(deviceRenderer)));
    Log::Write(LogLevel::Info, "Android window format: " + std::to_string(ANativeWindow_getFormat(window)) +
        ", EGL native visual: " + std::to_string(nativeVisualId));
    // EGL surface creation is the critical startup requirement. Optional draw
    // pipelines must not tear down a valid native window: a shader compile/link
    // failure previously converted a recoverable renderer issue into a black app.
    if (!CreateSkyPipeline())
        Log::Write(LogLevel::Error, "Procedural sky pipeline unavailable; using clear-color fallback.");
    if (!CreateScenePipeline())
        Log::Write(LogLevel::Error, "3D renderer pipeline unavailable; editor will start in fallback mode.");
    if (!CreateSpritePipeline())
        Log::Write(LogLevel::Warning, "2D sprite pipeline unavailable; 3D/editor startup will continue.");

    // Present a known, non-black startup frame immediately. This verifies the
    // newly-created EGL window surface before ImGui/project loading begins.
    glViewport(0, 0, width_, height_);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.055f, 0.070f, 0.095f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glFinish();
    const GLenum startupGlError = glGetError();
    if (startupGlError != GL_NO_ERROR)
        Log::Write(LogLevel::Warning, "OpenGL startup clear reported error: " + std::to_string(startupGlError));
    if (!eglSwapBuffers(display_, surface_)) {
        LogEglError("initial eglSwapBuffers");
        Shutdown();
        return false;
    }
    Log::Write(LogLevel::Info, "GMC ECS scene renderer initialized and initial frame presented.");
    return true;
}

void AndroidEglRenderer::BeginFrame(const graphics::ClearColor& color) {
    submitted_.clear();
    submittedSprites_.clear();
    // Restore a known full-window state before clearing; stale scissor/viewport
    // state must never restrict the startup/editor background clear.
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glViewport(0, 0, width_ > 0 ? width_ : 1, height_ > 0 ? height_ : 1);
    glClearColor(color.r, color.g, color.b, color.a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void AndroidEglRenderer::Submit(const graphics::RenderItem& item) {
    submitted_.push_back(item);
}

void AndroidEglRenderer::SubmitSprite(const graphics::SpriteRenderItem& item) {
    if(!item.texture||!item.texture->IsValid()||!item.sprite.IsValid()||
       !std::isfinite(item.position.x)||!std::isfinite(item.position.y))return;
    const auto& source=item.sprite.source;
    if(source.width>0.0f&&(source.x<0.0f||source.y<0.0f||
       source.x+source.width>item.texture->width||source.y+source.height>item.texture->height))return;
    submittedSprites_.push_back(item);
}

void AndroidEglRenderer::SetCamera2D(const graphics::Camera2D& camera) noexcept {
    if(camera.IsValid())camera2D_=camera;
}

unsigned int AndroidEglRenderer::UploadTexture(const graphics::TextureData& texture) {
    if(!texture.IsValid())return 0;
    const auto found=textureCache_.find(&texture);
    if(found!=textureCache_.end())return found->second;
    GLuint id=0;glGenTextures(1,&id);if(!id)return 0;
    glBindTexture(GL_TEXTURE_2D,id);
    auto wrap=[](graphics::TextureWrap value)->GLint {
        switch(value) {
            case graphics::TextureWrap::ClampToEdge:return GL_CLAMP_TO_EDGE;
            case graphics::TextureWrap::MirroredRepeat:return GL_MIRRORED_REPEAT;
            case graphics::TextureWrap::Repeat:
            default:return GL_REPEAT;
        }
    };
    auto filter=[](graphics::TextureFilter value)->GLint {
        switch(value) {
            case graphics::TextureFilter::Nearest:return GL_NEAREST;
            case graphics::TextureFilter::NearestMipmapNearest:return GL_NEAREST_MIPMAP_NEAREST;
            case graphics::TextureFilter::LinearMipmapNearest:return GL_LINEAR_MIPMAP_NEAREST;
            case graphics::TextureFilter::NearestMipmapLinear:return GL_NEAREST_MIPMAP_LINEAR;
            case graphics::TextureFilter::LinearMipmapLinear:return GL_LINEAR_MIPMAP_LINEAR;
            case graphics::TextureFilter::Linear:
            default:return GL_LINEAR;
        }
    };
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,filter(texture.minFilter));
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,filter(texture.magFilter));
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,wrap(texture.wrapS));
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,wrap(texture.wrapT));
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    const GLint internalFormat=texture.colorSpace==graphics::TextureColorSpace::Srgb
        ?GL_SRGB8_ALPHA8:GL_RGBA8;
    glTexImage2D(GL_TEXTURE_2D,0,internalFormat,static_cast<GLsizei>(texture.width),static_cast<GLsizei>(texture.height),0,GL_RGBA,GL_UNSIGNED_BYTE,texture.rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    if(glGetError()!=GL_NO_ERROR){glDeleteTextures(1,&id);return 0;}
    textureCache_.emplace(&texture,id);return id;
}

AndroidEglRenderer::GpuMesh* AndroidEglRenderer::UploadMesh(const graphics::MeshData& mesh) {
    const auto found = meshCache_.find(&mesh);
    if (found != meshCache_.end()) return &found->second;
    if (!mesh.IsValid() || mesh.indices.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) return nullptr;
    GpuMesh gpu;
    glGenVertexArrays(1,&gpu.vao); glGenBuffers(1,&gpu.vbo); glGenBuffers(1,&gpu.ebo);
    if(!gpu.vao||!gpu.vbo||!gpu.ebo){
        if(gpu.ebo)glDeleteBuffers(1,&gpu.ebo);if(gpu.vbo)glDeleteBuffers(1,&gpu.vbo);if(gpu.vao)glDeleteVertexArrays(1,&gpu.vao);return nullptr;
    }
    glBindVertexArray(gpu.vao);
    glBindBuffer(GL_ARRAY_BUFFER,gpu.vbo);
    glBufferData(GL_ARRAY_BUFFER,static_cast<GLsizeiptr>(mesh.vertices.size()*sizeof(graphics::Vertex)),mesh.vertices.data(),GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,gpu.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,static_cast<GLsizeiptr>(mesh.indices.size()*sizeof(std::uint32_t)),mesh.indices.data(),GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(graphics::Vertex),reinterpret_cast<void*>(offsetof(graphics::Vertex,position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(graphics::Vertex),reinterpret_cast<void*>(offsetof(graphics::Vertex,normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(graphics::Vertex),reinterpret_cast<void*>(offsetof(graphics::Vertex,uv)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3,3,GL_FLOAT,GL_FALSE,sizeof(graphics::Vertex),reinterpret_cast<void*>(offsetof(graphics::Vertex,color)));
    glEnableVertexAttribArray(4);
    glVertexAttribIPointer(4,4,GL_UNSIGNED_SHORT,sizeof(graphics::Vertex),reinterpret_cast<void*>(offsetof(graphics::Vertex,joints)));
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5,4,GL_FLOAT,GL_FALSE,sizeof(graphics::Vertex),reinterpret_cast<void*>(offsetof(graphics::Vertex,weights)));
    glEnableVertexAttribArray(6);
    glVertexAttribIPointer(6,4,GL_UNSIGNED_SHORT,sizeof(graphics::Vertex),reinterpret_cast<void*>(offsetof(graphics::Vertex,joints)+4*sizeof(std::uint16_t)));
    glEnableVertexAttribArray(7);
    glVertexAttribPointer(7,4,GL_FLOAT,GL_FALSE,sizeof(graphics::Vertex),reinterpret_cast<void*>(offsetof(graphics::Vertex,weights)+4*sizeof(float)));
    glEnableVertexAttribArray(8);
    glVertexAttribPointer(8,2,GL_FLOAT,GL_FALSE,sizeof(graphics::Vertex),reinterpret_cast<void*>(offsetof(graphics::Vertex,uv1)));
    gpu.indexCount=static_cast<int>(mesh.indices.size());
    glBindVertexArray(0);
    if(glGetError()!=GL_NO_ERROR){glDeleteBuffers(1,&gpu.ebo);glDeleteBuffers(1,&gpu.vbo);glDeleteVertexArrays(1,&gpu.vao);return nullptr;}
    return &meshCache_.emplace(&mesh,gpu).first->second;
}

void AndroidEglRenderer::DrawScene() {
    gmc::core::Profiler::Scope profile("Android.RenderScene");
    // Keep the background visible even when the optional 3D pipeline failed.
    DrawSky();
    if(!program_||!vao_)return;
    if(submitted_.empty())return;
    using namespace gmc::math;
    const Mat4 view=Mat4::lookAt(cameraPosition_,cameraTarget_,{0,1,0});
    const Mat4 projection=Mat4::perspective(radians(55.0f),static_cast<float>(viewportWidth_)/static_cast<float>(viewportHeight_),0.1f,100.0f);
    const Vec3 ld=lightDirection_.normalized();
    const Mat4 lightView=Mat4::lookAt(cameraTarget_-ld*18.0f,cameraTarget_,{0,1,0});
    const Mat4 lightSpace=Mat4::orthographic(-18,18,-18,18,0.1f,45.0f)*lightView;
    if(shadowsEnabled_&&shadowFramebuffer_&&shadowProgram_){
        glBindFramebuffer(GL_FRAMEBUFFER,shadowFramebuffer_);glViewport(0,0,shadowMapSize_,shadowMapSize_);glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(2.0f,4.0f);glUseProgram(shadowProgram_);
        for(const auto& item:submitted_){
            const Mat4 lm=lightSpace*item.model;if(shadowLightMvpLocation_>=0)glUniformMatrix4fv(shadowLightMvpLocation_,1,GL_FALSE,lm.data.data());
            if(item.mesh&&item.mesh->IsValid()){
                auto* gpu=UploadMesh(*item.mesh);
                if(gpu){
                    glBindVertexArray(gpu->vao);
                    const bool useSkin=item.jointMatrices&&item.jointMatrixCount>0&&
                        item.jointMatrixCount<=128&&!item.mesh->skeleton.joints.empty();
                    if(shadowSkinningEnabledLocation_>=0)glUniform1i(shadowSkinningEnabledLocation_,useSkin?1:0);
                    if(useSkin){
                        std::array<math::Mat4,128> palette{};
                        for(auto& matrix:palette)matrix=math::Mat4::identity();
                        for(std::size_t j=0;j<item.jointMatrixCount;++j)palette[j]=item.jointMatrices[j];
                        glBindBuffer(GL_UNIFORM_BUFFER,skinUbo_);
                        glBufferSubData(GL_UNIFORM_BUFFER,0,sizeof(palette),palette.data());
                        glBindBufferBase(GL_UNIFORM_BUFFER,0,skinUbo_);
                        glBindBuffer(GL_UNIFORM_BUFFER,0);
                    }
                    glDrawElements(GL_TRIANGLES,gpu->indexCount,GL_UNSIGNED_INT,nullptr);
                }
            }

        }
        glBindVertexArray(0);glUseProgram(0);glDisable(GL_POLYGON_OFFSET_FILL);glBindFramebuffer(GL_FRAMEBUFFER,0);
    }
    glViewport(viewportX_,viewportY_,viewportWidth_,viewportHeight_);glUseProgram(program_);
    if(lightLocation_>=0)glUniform3f(lightLocation_,lightDirection_.x,lightDirection_.y,lightDirection_.z);
    if(ambientLocation_>=0)glUniform1f(ambientLocation_,ambient_);
    if(environmentColorLocation_>=0)glUniform3f(environmentColorLocation_,environmentColor_.x,environmentColor_.y,environmentColor_.z);
    if(environmentGroundColorLocation_>=0)glUniform3f(environmentGroundColorLocation_,environmentGroundColor_.x,environmentGroundColor_.y,environmentGroundColor_.z);
    if(environmentIntensityLocation_>=0)glUniform1f(environmentIntensityLocation_,environmentIntensity_);
    if(intensityLocation_>=0)glUniform1f(intensityLocation_,lightIntensity_);
    if(lightSpaceLocation_>=0)glUniformMatrix4fv(lightSpaceLocation_,1,GL_FALSE,lightSpace.data.data());
    if(shadowsEnabledLocation_>=0)glUniform1i(shadowsEnabledLocation_,(shadowsEnabled_&&shadowTexture_)?1:0);
    if(cameraPositionLocation_>=0)glUniform3f(cameraPositionLocation_,cameraPosition_.x,cameraPosition_.y,cameraPosition_.z);
    if(spotLightCountLocation_>=0)glUniform1i(spotLightCountLocation_,static_cast<GLint>(spotLightCount_));
    for(std::size_t i=0;i<spotLightCount_;++i){const auto& light=spotLights_[i];if(spotPositionLocations_[i]>=0)glUniform3f(spotPositionLocations_[i],light.position.x,light.position.y,light.position.z);if(spotDirectionLocations_[i]>=0)glUniform3f(spotDirectionLocations_[i],light.direction.x,light.direction.y,light.direction.z);if(spotColorLocations_[i]>=0)glUniform3f(spotColorLocations_[i],light.color.x,light.color.y,light.color.z);if(spotIntensityLocations_[i]>=0)glUniform1f(spotIntensityLocations_[i],light.intensity);if(spotRangeLocations_[i]>=0)glUniform1f(spotRangeLocations_[i],light.range);if(spotInnerLocations_[i]>=0)glUniform1f(spotInnerLocations_[i],light.innerCos);if(spotOuterLocations_[i]>=0)glUniform1f(spotOuterLocations_[i],light.outerCos);}
    if(shadowMapLocation_>=0)glUniform1i(shadowMapLocation_,1);
    glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,shadowTexture_);glActiveTexture(GL_TEXTURE0);glBindVertexArray(vao_);
    for(const auto& item:submitted_){
        const Mat4 mvp=projection*view*item.model;
        if(mvpLocation_>=0)glUniformMatrix4fv(mvpLocation_,1,GL_FALSE,mvp.data.data());
        if(modelLocation_>=0)glUniformMatrix4fv(modelLocation_,1,GL_FALSE,item.model.data.data());
        if(colorLocation_>=0)glUniform3f(colorLocation_,item.color.x,item.color.y,item.color.z);
        if(item.mesh&&item.mesh->IsValid()){
            auto* gpu=UploadMesh(*item.mesh);
            if(gpu){
                glBindVertexArray(gpu->vao);
                const auto& mesh=*item.mesh;
                const bool useSkin=item.jointMatrices && item.jointMatrixCount>0 &&
                    item.jointMatrixCount<=128 && !mesh.skeleton.joints.empty();
                if(skinningEnabledLocation_>=0)glUniform1i(skinningEnabledLocation_,useSkin?1:0);
                if(useSkin){
                    std::array<math::Mat4,128> palette{};
                    for(auto& matrix:palette)matrix=math::Mat4::identity();
                    for(std::size_t j=0;j<item.jointMatrixCount;++j)palette[j]=item.jointMatrices[j];
                    glBindBuffer(GL_UNIFORM_BUFFER,skinUbo_);
                    glBufferSubData(GL_UNIFORM_BUFFER,0,sizeof(palette),palette.data());
                    glBindBufferBase(GL_UNIFORM_BUFFER,0,skinUbo_);
                    glBindBuffer(GL_UNIFORM_BUFFER,0);
                }
                auto drawRange=[&](std::uint32_t first,std::uint32_t count,
                                   const graphics::MeshMaterial* material){
                    const math::Vec3 base=material?math::Vec3{
                        item.color.x*material->baseColor.x,
                        item.color.y*material->baseColor.y,
                        item.color.z*material->baseColor.z}:item.color;
                    const float rough=material?material->roughness:item.roughness;
                    const float metal=material?material->metallic:item.metallic;
                    const auto* texture=material?material->albedoTexture.get():item.albedoTexture;
                    const auto* mrTexture=material?material->metallicRoughnessTexture.get():nullptr;
                    const auto* normalTexture=material?material->normalTexture.get():nullptr;
                    const auto* aoTexture=material?material->occlusionTexture.get():nullptr;
                    const auto* emissiveTexture=material?material->emissiveTexture.get():nullptr;
                    const graphics::TextureUvTransform identityUv{};
                    const std::array<const graphics::TextureUvTransform*,5> uvTransforms={{
                        material?&material->albedoUvTransform:&identityUv,
                        material?&material->metallicRoughnessUvTransform:&identityUv,
                        material?&material->normalUvTransform:&identityUv,
                        material?&material->occlusionUvTransform:&identityUv,
                        material?&material->emissiveUvTransform:&identityUv}};
                    for(std::size_t uvIndex=0;uvIndex<uvTransforms.size();++uvIndex){
                        const auto& uv=*uvTransforms[uvIndex];
                        if(textureUvOffsetLocations_[uvIndex]>=0)glUniform2f(textureUvOffsetLocations_[uvIndex],uv.offset.x,uv.offset.y);
                        if(textureUvScaleLocations_[uvIndex]>=0)glUniform2f(textureUvScaleLocations_[uvIndex],uv.scale.x,uv.scale.y);
                        if(textureUvRotationLocations_[uvIndex]>=0)glUniform1f(textureUvRotationLocations_[uvIndex],uv.rotation);
                        if(textureUvSetLocations_[uvIndex]>=0)glUniform1i(textureUvSetLocations_[uvIndex],uv.texCoord);
                    }
                    if(colorLocation_>=0)glUniform3f(colorLocation_,base.x,base.y,base.z);
                    if(roughnessLocation_>=0)glUniform1f(roughnessLocation_,rough);
                    if(metallicLocation_>=0)glUniform1f(metallicLocation_,metal);
                    const unsigned int tid=texture?UploadTexture(*texture):0;
                    if(hasTextureLocation_>=0)glUniform1i(hasTextureLocation_,tid?1:0);
                    if(textureLocation_>=0)glUniform1i(textureLocation_,0);
                    const GLuint mrId=mrTexture?UploadTexture(*mrTexture):0;
                    const GLuint normalId=normalTexture?UploadTexture(*normalTexture):0;
                    const GLuint aoId=aoTexture?UploadTexture(*aoTexture):0;
                    const GLuint emissiveId=emissiveTexture?UploadTexture(*emissiveTexture):0;
                    if(metallicRoughnessTextureLocation_>=0)glUniform1i(metallicRoughnessTextureLocation_,2);
                    if(normalTextureLocation_>=0)glUniform1i(normalTextureLocation_,3);
                    if(occlusionTextureLocation_>=0)glUniform1i(occlusionTextureLocation_,4);
                    if(emissiveTextureLocation_>=0)glUniform1i(emissiveTextureLocation_,5);
                    if(hasMetallicRoughnessLocation_>=0)glUniform1i(hasMetallicRoughnessLocation_,mrId?1:0);
                    if(hasNormalLocation_>=0)glUniform1i(hasNormalLocation_,normalId?1:0);
                    if(hasOcclusionLocation_>=0)glUniform1i(hasOcclusionLocation_,aoId?1:0);
                    if(hasEmissiveLocation_>=0)glUniform1i(hasEmissiveLocation_,emissiveId?1:0);
                    if(normalScaleLocation_>=0)glUniform1f(normalScaleLocation_,material?material->normalScale:1.0f);
                    if(occlusionStrengthLocation_>=0)glUniform1f(occlusionStrengthLocation_,material?material->occlusionStrength:1.0f);
                    if(emissiveFactorLocation_>=0)glUniform3f(emissiveFactorLocation_,
                        material?material->emissiveFactor.x:0.0f,material?material->emissiveFactor.y:0.0f,
                        material?material->emissiveFactor.z:0.0f);
                    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,tid);
                    glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,mrId);
                    glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,normalId);
                    glActiveTexture(GL_TEXTURE4);glBindTexture(GL_TEXTURE_2D,aoId);
                    glActiveTexture(GL_TEXTURE5);glBindTexture(GL_TEXTURE_2D,emissiveId);
                    glActiveTexture(GL_TEXTURE0);
                    glDrawElements(GL_TRIANGLES,static_cast<GLsizei>(count),GL_UNSIGNED_INT,
                        reinterpret_cast<const void*>(static_cast<std::uintptr_t>(first)*sizeof(std::uint32_t)));
                };
                if(mesh.submeshes.empty())drawRange(0,static_cast<std::uint32_t>(gpu->indexCount),nullptr);
                else for(const auto& range:mesh.submeshes){
                    const auto* material=range.materialIndex<mesh.materials.size()
                        ?&mesh.materials[range.materialIndex]:nullptr;
                    drawRange(range.firstIndex,range.indexCount,material);
                }
                glBindVertexArray(vao_);
            }
        }

    }
    const GLenum error=glGetError();if(error!=GL_NO_ERROR){char msg[128]{};std::snprintf(msg,sizeof(msg),"ECS scene draw OpenGL error: 0x%04X",static_cast<unsigned int>(error));Log::Write(LogLevel::Error,msg);}
    glBindVertexArray(0);glUseProgram(0);
}

void AndroidEglRenderer::DrawSprites() {
    if(!spriteProgram_||!spriteVao_||submittedSprites_.empty())return;
    std::stable_sort(submittedSprites_.begin(),submittedSprites_.end(),[](const auto& a,const auto& b){
        if(a.sprite.sortingLayer!=b.sprite.sortingLayer)return a.sprite.sortingLayer<b.sprite.sortingLayer;
        return a.sprite.depth<b.sprite.depth;
    });
    glViewport(viewportX_,viewportY_,viewportWidth_,viewportHeight_);
    glDisable(GL_DEPTH_TEST);glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(spriteProgram_);glBindVertexArray(spriteVao_);
    const float vw=static_cast<float>(viewportWidth_),vh=static_cast<float>(viewportHeight_);
    if(spriteViewportLocation_>=0)glUniform2f(spriteViewportLocation_,vw,vh);
    if(spriteCameraLocation_>=0)glUniform2f(spriteCameraLocation_,camera2D_.position.x,camera2D_.position.y);
    if(spriteZoomLocation_>=0)glUniform2f(spriteZoomLocation_,camera2D_.zoom.x,camera2D_.zoom.y);
    if(spriteCameraRotationLocation_>=0)glUniform1f(spriteCameraRotationLocation_,camera2D_.rotationRadians);
    if(spriteTextureLocation_>=0)glUniform1i(spriteTextureLocation_,0);
    for(const auto& item:submittedSprites_){
        const GLuint texture=UploadTexture(*item.texture);if(!texture)continue;
        const auto& sprite=item.sprite;
        const float sx=sprite.source.width>0.0f?sprite.source.x:0.0f;
        const float sy=sprite.source.height>0.0f?sprite.source.y:0.0f;
        const float sw=sprite.source.width>0.0f?sprite.source.width:static_cast<float>(item.texture->width);
        const float sh=sprite.source.height>0.0f?sprite.source.height:static_cast<float>(item.texture->height);
        if(spritePositionLocation_>=0)glUniform2f(spritePositionLocation_,item.position.x,item.position.y);
        if(spriteSizeLocation_>=0)glUniform2f(spriteSizeLocation_,sprite.size.x,sprite.size.y);
        if(spriteOriginLocation_>=0)glUniform2f(spriteOriginLocation_,sprite.origin.x,sprite.origin.y);
        if(spriteRotationLocation_>=0)glUniform1f(spriteRotationLocation_,sprite.rotationRadians);
        if(spriteTintLocation_>=0)glUniform4f(spriteTintLocation_,sprite.tint.r/255.0f,sprite.tint.g/255.0f,sprite.tint.b/255.0f,sprite.tint.a/255.0f);
        if(spriteSourceLocation_>=0)glUniform4f(spriteSourceLocation_,sx,sy,sw,sh);
        if(spriteTextureSizeLocation_>=0)glUniform2f(spriteTextureSizeLocation_,static_cast<float>(item.texture->width),static_cast<float>(item.texture->height));
        if(spriteFlipLocation_>=0)glUniform2f(spriteFlipLocation_,sprite.flipX?1.0f:0.0f,sprite.flipY?1.0f:0.0f);
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texture);glDrawArrays(GL_TRIANGLE_STRIP,0,4);
    }
    glBindVertexArray(0);glUseProgram(0);glDisable(GL_BLEND);glEnable(GL_DEPTH_TEST);
}

void AndroidEglRenderer::EndFrame() {
    DrawScene();
    DrawSprites();
}

void AndroidEglRenderer::ResetAssetCache() noexcept {
    for(auto& [key,gpu]:meshCache_){(void)key;if(gpu.ebo)glDeleteBuffers(1,&gpu.ebo);if(gpu.vbo)glDeleteBuffers(1,&gpu.vbo);if(gpu.vao)glDeleteVertexArrays(1,&gpu.vao);}
    meshCache_.clear();
    for(auto& [key,id]:textureCache_){(void)key;if(id)glDeleteTextures(1,&id);}
    textureCache_.clear();
}

void AndroidEglRenderer::SetCamera(math::Vec3 position, math::Vec3 target) noexcept {
    cameraPosition_ = position;
    cameraTarget_ = target;
}

void AndroidEglRenderer::SetSceneViewport(int x, int y, int width, int height) noexcept {
    viewportX_ = std::clamp(x, 0, width_ - 1);
    viewportY_ = std::clamp(y, 0, height_ - 1);
    viewportWidth_ = std::clamp(width, 1, width_ - viewportX_);
    viewportHeight_ = std::clamp(height, 1, height_ - viewportY_);
}

void AndroidEglRenderer::SetLighting(float ambient, float intensity, math::Vec3 direction) noexcept {
    ambient_ = math::clamp(ambient, 0.0f, 1.0f);
    lightIntensity_ = math::clamp(intensity, 0.0f, 2.0f);
    lightDirection_ = direction.lengthSquared()>math::epsilon?direction.normalized():math::Vec3{-0.5f,-1.0f,-0.4f}.normalized();
}

void AndroidEglRenderer::SetSpotLights(const graphics::SpotLight* lights,std::size_t count) {
    spotLightCount_=lights?std::min<std::size_t>(count,spotLights_.size()):0;
    for(std::size_t i=0;i<spotLightCount_;++i)spotLights_[i]=lights[i];
}

void AndroidEglRenderer::SetEnvironmentLighting(math::Vec3 color,float intensity) noexcept {
    SetEnvironmentLighting(color,environmentGroundColor_,intensity);
}

void AndroidEglRenderer::SetEnvironmentLighting(math::Vec3 skyColor,math::Vec3 groundColor,float intensity) noexcept {
    environmentColor_={math::clamp(skyColor.x,0.0f,4.0f),math::clamp(skyColor.y,0.0f,4.0f),math::clamp(skyColor.z,0.0f,4.0f)};
    environmentGroundColor_={math::clamp(groundColor.x,0.0f,4.0f),math::clamp(groundColor.y,0.0f,4.0f),math::clamp(groundColor.z,0.0f,4.0f)};
    environmentIntensity_=math::clamp(intensity,0.0f,4.0f);
}

void AndroidEglRenderer::PresentFrame() {
    if (display_ != EGL_NO_DISPLAY && surface_ != EGL_NO_SURFACE &&
        !eglSwapBuffers(display_, surface_))
        LogEglError("eglSwapBuffers");
}

void AndroidEglRenderer::Shutdown() noexcept {
    if (display_ != EGL_NO_DISPLAY && context_ != EGL_NO_CONTEXT && eglGetCurrentContext() == context_) {
        for(auto& [key,gpu]:meshCache_){(void)key;if(gpu.ebo)glDeleteBuffers(1,&gpu.ebo);if(gpu.vbo)glDeleteBuffers(1,&gpu.vbo);if(gpu.vao)glDeleteVertexArrays(1,&gpu.vao);}
        meshCache_.clear();
        for(auto& [key,id]:textureCache_){(void)key;if(id)glDeleteTextures(1,&id);}
        textureCache_.clear();
        DestroyScenePipeline();
        if(skinUbo_)glDeleteBuffers(1,&skinUbo_);if(spriteVbo_)glDeleteBuffers(1,&spriteVbo_);if(spriteVao_)glDeleteVertexArrays(1,&spriteVao_);if(spriteProgram_)glDeleteProgram(spriteProgram_);
    }
    if (display_ != EGL_NO_DISPLAY) eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (display_ != EGL_NO_DISPLAY && surface_ != EGL_NO_SURFACE) eglDestroySurface(display_, surface_);
    if (display_ != EGL_NO_DISPLAY && context_ != EGL_NO_CONTEXT) eglDestroyContext(display_, context_);
    if (display_ != EGL_NO_DISPLAY) eglTerminate(display_);
    display_ = EGL_NO_DISPLAY;
    surface_ = EGL_NO_SURFACE;
    context_ = EGL_NO_CONTEXT;
    program_ = vao_ = vbo_ = ebo_ = skinUbo_ = 0;
    spriteProgram_=spriteVao_=spriteVbo_=0;
    meshCache_.clear();textureCache_.clear();shadowFramebuffer_=shadowTexture_=shadowProgram_=0;
    lightSpaceLocation_=shadowMapLocation_=shadowsEnabledLocation_=cameraPositionLocation_=shadowLightMvpLocation_=-1;
    mvpLocation_ = modelLocation_ = lightLocation_ = colorLocation_ = -1;
    submitted_.clear();submittedSprites_.clear();
}
}
