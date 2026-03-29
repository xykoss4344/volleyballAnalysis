cmake_minimum_required(VERSION 3.15)
project(VolleyballAnalysis)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

# ── OpenCV ─────────────────────────────────────────────────────────────────────
find_package(OpenCV REQUIRED)

# ── GLFW ──────────────────────────────────────────────────────────────────────
FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG        3.4
    GIT_SHALLOW    TRUE
)
set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw)

# ── Dear ImGui ────────────────────────────────────────────────────────────────
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.5
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(imgui)

# ImGui has no CMakeLists — build it as a static library manually.
add_library(dear_imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(dear_imgui PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(dear_imgui PUBLIC glfw)

# ── nlohmann/json (header-only, session history) ──────────────────────────────
FetchContent_Declare(
    json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.11.3
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(json)

# ── OpenGL ────────────────────────────────────────────────────────────────────
find_package(OpenGL REQUIRED)

# ── ONNX Runtime (vcpkg or manual install) ────────────────────────────────────
# Uncomment once onnxruntime is available via vcpkg toolchain:
# find_package(onnxruntime CONFIG REQUIRED)

# ── Executable ────────────────────────────────────────────────────────────────
add_executable(volleyball_analysis
    src/main.cpp
)

target_include_directories(volleyball_analysis PRIVATE
    ${OpenCV_INCLUDE_DIRS}
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
    ${CMAKE_CURRENT_SOURCE_DIR}/src   # for "core/..." and "ui/..." relative includes
)

target_link_libraries(volleyball_analysis PRIVATE
    ${OpenCV_LIBS}
    dear_imgui
    glfw
    OpenGL::GL
    nlohmann_json::nlohmann_json
    Comdlg32       # Win32 GetOpenFileName (file picker)
    winhttp        # WinHTTP for Claude API calls
    # onnxruntime::onnxruntime   # uncomment with vcpkg
)

# ── Post-build: copy ONNX model next to the exe ───────────────────────────────
add_custom_command(TARGET volleyball_analysis POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/../ml_pipeline/form_evaluator_stgcn.onnx"
        "$<TARGET_FILE_DIR:volleyball_analysis>/form_evaluator_stgcn.onnx"
)
