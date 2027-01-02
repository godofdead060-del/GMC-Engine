add_executable(project_horizon src/main.cpp)
target_link_libraries(project_horizon PRIVATE gmc_scene raylib)
target_compile_features(project_horizon PRIVATE cxx_std_23)
target_compile_options(project_horizon PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic>
)
set_target_properties(project_horizon PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Games/ProjectHorizon"
)
