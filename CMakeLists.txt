cmake_minimum_required(VERSION 3.25)
project(GMC_Engine VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(GMC_BUILD_TESTS "Build GMC automated tests" ON)
option(GMC_BUILD_DESKTOP_EDITOR "Build the graphical GMC desktop editor" ON)
option(GMC_ENABLE_VULKAN "Enable optional Vulkan device probe on Android" ON)

add_library(gmc_core Engine/Core/src/Log.cpp Engine/Core/src/Engine.cpp)
target_include_directories(gmc_core PUBLIC Engine/Core/include)
target_compile_features(gmc_core PUBLIC cxx_std_23)

# Model Context Protocol (MCP) is a transport-neutral JSON-RPC integration layer.
include(FetchContent)
FetchContent_Declare(gmc_nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(gmc_nlohmann_json)
add_library(gmc_mcp Engine/MCP/src/McpProtocol.cpp Engine/MCP/src/McpProcess.cpp)
target_include_directories(gmc_mcp PUBLIC Engine/MCP/include)
target_link_libraries(gmc_mcp PUBLIC nlohmann_json::nlohmann_json)
target_compile_features(gmc_mcp PUBLIC cxx_std_23)

add_library(gmc_graphics Engine/Graphics/src/Renderer.cpp)
target_include_directories(gmc_graphics PUBLIC Engine/Graphics/include Engine/Math/include)
target_link_libraries(gmc_graphics PUBLIC gmc_core)

add_library(gmc_audio Engine/Audio/src/AudioDevice.cpp)
target_include_directories(gmc_audio PUBLIC Engine/Audio/include)
if(WIN32)
    target_link_libraries(gmc_audio PUBLIC winmm)
endif()

add_library(gmc_math INTERFACE)
target_include_directories(gmc_math INTERFACE Engine/Math/include)
target_compile_features(gmc_math INTERFACE cxx_std_20)

add_library(gmc_ecs INTERFACE)
target_include_directories(gmc_ecs INTERFACE Engine/ECS/include)
target_compile_features(gmc_ecs INTERFACE cxx_std_20)

add_library(gmc_scene INTERFACE)
target_include_directories(gmc_scene INTERFACE Engine/Scene/include)
target_link_libraries(gmc_scene INTERFACE gmc_ecs gmc_math gmc_graphics)
target_include_directories(gmc_scene INTERFACE Engine/Animation/include Engine/Audio/include Engine/Scripting/include Engine/Plugins/include Engine/MCP/include)
target_link_libraries(gmc_scene INTERFACE gmc_mcp)

add_library(gmc_physics INTERFACE)
target_include_directories(gmc_physics INTERFACE Engine/Physics/include)
target_link_libraries(gmc_physics INTERFACE gmc_math)

add_library(gmc_jobs INTERFACE)
target_include_directories(gmc_jobs INTERFACE Engine/Jobs/include)
target_compile_features(gmc_jobs INTERFACE cxx_std_20)
find_package(Threads REQUIRED)
target_link_libraries(gmc_jobs INTERFACE Threads::Threads)

add_library(gmc_assets INTERFACE)
target_include_directories(gmc_assets INTERFACE Engine/Assets/include)

add_library(gmc_input INTERFACE)
target_include_directories(gmc_input INTERFACE Engine/Input/include)

# Optional image codecs used by the glTF importer. Both libraries are built
# from pinned upstream releases so Android, Windows and Linux use the same
# decoding behavior.
function(gmc_add_image_codecs)
    include(FetchContent)

    set(KTX_FEATURE_TOOLS OFF CACHE BOOL "" FORCE)
    set(KTX_FEATURE_DOC OFF CACHE BOOL "" FORCE)
    set(KTX_FEATURE_STATIC_LIBRARY ON CACHE BOOL "" FORCE)
    set(KTX_FEATURE_JNI OFF CACHE BOOL "" FORCE)
    set(KTX_FEATURE_PY OFF CACHE BOOL "" FORCE)
    set(KTX_FEATURE_TESTS OFF CACHE BOOL "" FORCE)
    set(KTX_FEATURE_TOOLS_CTS OFF CACHE BOOL "" FORCE)
    set(KTX_FEATURE_GL_UPLOAD OFF CACHE BOOL "" FORCE)
    set(KTX_FEATURE_VK_UPLOAD OFF CACHE BOOL "" FORCE)
    set(KTX_FEATURE_LOADTEST_APPS "" CACHE STRING "" FORCE)
    set(BASISU_SUPPORT_SSE OFF CACHE BOOL "" FORCE)
    set(BASISU_SUPPORT_OPENCL OFF CACHE BOOL "" FORCE)

    set(WEBP_BUILD_ANIM_UTILS OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_CWEBP OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_DWEBP OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_GIF2WEBP OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_IMG2WEBP OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_VWEBP OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_WEBPINFO OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_LIBWEBPMUX OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_WEBPMUX OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_EXTRAS OFF CACHE BOOL "" FORCE)
    set(WEBP_BUILD_FUZZTEST OFF CACHE BOOL "" FORCE)
    set(WEBP_ENABLE_SIMD OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(gmc_ktx
        GIT_REPOSITORY https://github.com/KhronosGroup/KTX-Software.git
        GIT_TAG v4.3.2
        GIT_SHALLOW TRUE)
    FetchContent_Declare(gmc_webp
        GIT_REPOSITORY https://github.com/webmproject/libwebp.git
        GIT_TAG v1.5.0
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(gmc_ktx gmc_webp)

    if(NOT TARGET ktx OR NOT TARGET webp)
        message(FATAL_ERROR "GMC image codec dependencies did not create ktx and webp targets")
    endif()
endfunction()
target_include_directories(gmc_input INTERFACE Engine/Input/include)

if(ANDROID)
    include(FetchContent)
    gmc_add_image_codecs()
    FetchContent_Declare(imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG docking
        GIT_SHALLOW TRUE)
    FetchContent_GetProperties(imgui)
    if(NOT imgui_POPULATED)
        FetchContent_Populate(imgui)
    endif()
    FetchContent_Declare(stb
        GIT_REPOSITORY https://github.com/nothings/stb.git
        GIT_TAG master
        GIT_SHALLOW TRUE)
    FetchContent_GetProperties(stb)
    if(NOT stb_POPULATED)
        FetchContent_Populate(stb)
    endif()
    FetchContent_Declare(cgltf
        GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
        GIT_TAG v1.15
        GIT_SHALLOW TRUE)
    FetchContent_GetProperties(cgltf)
    if(NOT cgltf_POPULATED)
        FetchContent_Populate(cgltf)
    endif()
    add_library(gmc_imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_android.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
    target_include_directories(gmc_imgui PUBLIC
        ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
    set_target_properties(gmc_imgui PROPERTIES POSITION_INDEPENDENT_CODE ON)

    if(NOT DEFINED CMAKE_ANDROID_NDK)
        message(FATAL_ERROR "Android build requires Android NDK")
    endif()
    set(NATIVE_APP_GLUE_DIR "${CMAKE_ANDROID_NDK}/sources/android/native_app_glue")
    if(NOT EXISTS "${NATIVE_APP_GLUE_DIR}/android_native_app_glue.c")
        message(FATAL_ERROR "Native App Glue not found: ${NATIVE_APP_GLUE_DIR}")
    endif()
    add_library(gmc_android SHARED
        app/src/main/cpp/android_main.cpp
        Editor/Android/AndroidEditorUI.cpp
        Engine/Platform/Android/AndroidEglRenderer.cpp
        Engine/Assets/src/GltfImporter.cpp
        Engine/Graphics/src/VulkanDeviceProbe.cpp
        "${NATIVE_APP_GLUE_DIR}/android_native_app_glue.c")
    target_include_directories(gmc_android PRIVATE
        Engine/Core/include Engine/Graphics/include Engine/Platform/Android
        Engine/Math/include Engine/ECS/include Engine/Scene/include
        Engine/Physics/include Engine/Jobs/include Engine/Assets/include Engine/Input/include
        Engine/Animation/include Engine/Scripting/include Editor/Android ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends ${stb_SOURCE_DIR} ${cgltf_SOURCE_DIR}
        "${NATIVE_APP_GLUE_DIR}")
    target_compile_definitions(gmc_android PRIVATE GMC_ANDROID=1)
    target_compile_features(gmc_android PRIVATE cxx_std_23)
    find_library(ANDROID_LIB android REQUIRED)
    find_library(LOG_LIB log REQUIRED)
    find_library(EGL_LIB EGL REQUIRED)
    find_library(GLES_LIB GLESv3 REQUIRED)
    find_library(OPENSL_ES_LIB OpenSLES REQUIRED)
    target_link_libraries(gmc_android PRIVATE gmc_core gmc_graphics gmc_audio gmc_mcp gmc_imgui ktx webp
        ${ANDROID_LIB} ${LOG_LIB} ${EGL_LIB} ${GLES_LIB} ${OPENSL_ES_LIB})
    if(GMC_ENABLE_VULKAN)
        find_library(VULKAN_LIB vulkan)
        if(VULKAN_LIB)
            target_compile_definitions(gmc_android PRIVATE GMC_HAS_VULKAN=1)
            target_link_libraries(gmc_android PRIVATE ${VULKAN_LIB})
        endif()
    endif()
else()
    add_executable(gmc_mcp_server Tools/MCPServer/main.cpp)
    target_link_libraries(gmc_mcp_server PRIVATE gmc_mcp)
    if(GMC_BUILD_DESKTOP_EDITOR)
        gmc_add_image_codecs()
        include(FetchContent)
        set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
        set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(raylib
            URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
        FetchContent_MakeAvailable(raylib)
        FetchContent_Declare(gmc_desktop_stb
            GIT_REPOSITORY https://github.com/nothings/stb.git
            GIT_TAG master
            GIT_SHALLOW TRUE)
        FetchContent_GetProperties(gmc_desktop_stb)
        if(NOT gmc_desktop_stb_POPULATED)
            FetchContent_Populate(gmc_desktop_stb)
        endif()
        FetchContent_Declare(gmc_desktop_cgltf
            GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
            GIT_TAG v1.15
            GIT_SHALLOW TRUE)
        FetchContent_GetProperties(gmc_desktop_cgltf)
        if(NOT gmc_desktop_cgltf_POPULATED)
            FetchContent_Populate(gmc_desktop_cgltf)
        endif()
        add_library(gmc_desktop_gltf_importer STATIC Engine/Assets/src/GltfImporter.cpp)
        target_include_directories(gmc_desktop_gltf_importer PUBLIC
            Engine/Assets/include Engine/Graphics/include Engine/Math/include
            ${gmc_desktop_stb_SOURCE_DIR} ${gmc_desktop_cgltf_SOURCE_DIR})
        target_link_libraries(gmc_desktop_gltf_importer PUBLIC gmc_graphics gmc_math ktx webp)
        target_compile_features(gmc_desktop_gltf_importer PUBLIC cxx_std_23)
        add_executable(gmc_editor Editor/Desktop/main.cpp)
        target_link_libraries(gmc_editor PRIVATE gmc_core gmc_graphics gmc_audio gmc_mcp gmc_scene gmc_assets gmc_desktop_gltf_importer raylib)
        add_subdirectory(Games/ProjectHorizon)
    endif()
    if(GMC_BUILD_TESTS)
        enable_testing()
        add_executable(gmc_engine_tests Tests/EngineTests.cpp)
        target_link_libraries(gmc_engine_tests PRIVATE gmc_core gmc_graphics gmc_audio gmc_math gmc_ecs gmc_scene gmc_physics gmc_jobs gmc_assets gmc_input)
        # Keep assert-based engine checks active in Release CI builds.
        if(MSVC)
            target_compile_options(gmc_engine_tests PRIVATE /UNDEBUG)
        else()
            target_compile_options(gmc_engine_tests PRIVATE -UNDEBUG)
        endif()
        add_test(NAME gmc_engine_tests COMMAND gmc_engine_tests)
        add_executable(gmc_mcp_tests Tests/McpProtocolTests.cpp)
        target_link_libraries(gmc_mcp_tests PRIVATE gmc_mcp)
        if(MSVC)
            target_compile_options(gmc_mcp_tests PRIVATE /UNDEBUG)
        else()
            target_compile_options(gmc_mcp_tests PRIVATE -UNDEBUG)
        endif()
        add_test(NAME gmc_mcp_tests COMMAND gmc_mcp_tests)
        add_executable(gmc_mcp_process_tests Tests/McpProcessTests.cpp)
        target_link_libraries(gmc_mcp_process_tests PRIVATE gmc_mcp)
        if(MSVC)
            target_compile_options(gmc_mcp_process_tests PRIVATE /UNDEBUG)
        else()
            target_compile_options(gmc_mcp_process_tests PRIVATE -UNDEBUG)
        endif()
        add_test(NAME gmc_mcp_process_tests COMMAND gmc_mcp_process_tests $<TARGET_FILE:gmc_mcp_server>)
        add_executable(gmc_runtime_tests Tests/RuntimeTests.cpp)
        target_link_libraries(gmc_runtime_tests PRIVATE gmc_scene gmc_math gmc_ecs gmc_graphics gmc_physics gmc_input)
        if(MSVC)
            target_compile_options(gmc_runtime_tests PRIVATE /UNDEBUG)
        else()
            target_compile_options(gmc_runtime_tests PRIVATE -UNDEBUG)
        endif()
        add_test(NAME gmc_runtime_tests COMMAND gmc_runtime_tests)
        if(UNIX)
            if(NOT TARGET ktx OR NOT TARGET webp)
                gmc_add_image_codecs()
            endif()
            include(FetchContent)
            FetchContent_Declare(gmc_stb
                GIT_REPOSITORY https://github.com/nothings/stb.git
                GIT_TAG master
                GIT_SHALLOW TRUE)
            FetchContent_GetProperties(gmc_stb)
            if(NOT gmc_stb_POPULATED)
                FetchContent_Populate(gmc_stb)
            endif()
            FetchContent_Declare(gmc_cgltf
                GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
                GIT_TAG v1.15
                GIT_SHALLOW TRUE)
            FetchContent_GetProperties(gmc_cgltf)
            if(NOT gmc_cgltf_POPULATED)
                FetchContent_Populate(gmc_cgltf)
            endif()
            add_library(gmc_gltf_importer STATIC Engine/Assets/src/GltfImporter.cpp)
            target_include_directories(gmc_gltf_importer PUBLIC
                Engine/Assets/include Engine/Graphics/include Engine/Math/include
                ${gmc_stb_SOURCE_DIR} ${gmc_cgltf_SOURCE_DIR})
            target_link_libraries(gmc_gltf_importer PUBLIC gmc_graphics gmc_math ktx webp)
            target_compile_features(gmc_gltf_importer PUBLIC cxx_std_23)
            add_executable(gmc_gltf_asset_tests Tests/GltfAssetIntegrationTests.cpp)
            target_link_libraries(gmc_gltf_asset_tests PRIVATE gmc_gltf_importer gmc_scene)
            if(MSVC)
                target_compile_options(gmc_gltf_asset_tests PRIVATE /UNDEBUG)
            else()
                target_compile_options(gmc_gltf_asset_tests PRIVATE -UNDEBUG)
            endif()
            add_test(NAME gmc_gltf_asset_tests COMMAND gmc_gltf_asset_tests
                ${CMAKE_BINARY_DIR}/test-assets/CesiumMan.glb
                ${CMAKE_BINARY_DIR}/test-assets/CesiumMilkTruck.glb)
            set_tests_properties(gmc_gltf_asset_tests PROPERTIES SKIP_RETURN_CODE 77)
        endif()
    endif()
endif()

# Produce a relocatable desktop editor bundle. Android distribution remains
# the Gradle APK produced by :app:assembleDebug / :app:assembleRelease.
if(GMC_BUILD_DESKTOP_EDITOR AND NOT ANDROID)
    install(TARGETS gmc_editor gmc_mcp_server
        RUNTIME DESTINATION bin
        BUNDLE DESTINATION .)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Assets")
        install(DIRECTORY "${CMAKE_SOURCE_DIR}/Assets/"
            DESTINATION share/gmc-engine/Assets)
    endif()
    set(CPACK_PACKAGE_NAME "GMC-Engine")
    set(CPACK_PACKAGE_VENDOR "GMC Engine Project")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "GMC Engine desktop editor bundle")
    set(CPACK_GENERATOR "ZIP")
    include(CPack)
endif()
