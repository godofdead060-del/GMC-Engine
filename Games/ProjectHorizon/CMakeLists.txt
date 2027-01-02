add_executable(project_horizon src/main.cpp)
target_link_libraries(project_horizon PRIVATE gmc_scene raylib)
target_compile_features(project_horizon PRIVATE cxx_std_23)
if(MSVC)
    target_compile_options(project_horizon PRIVATE /W4)
else()
    target_compile_options(project_horizon PRIVATE -Wall -Wextra -Wpedantic)
endif()
set_target_properties(project_horizon PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Games/ProjectHorizon"
)
