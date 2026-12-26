cmake_minimum_required(VERSION 3.21)
project(InputProcessor LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(MSVC)
    add_compile_options(/utf-8)
endif()

# Fail early with a readable message instead of cryptic compile/link errors.
if(WIN32 AND NOT MSVC AND VCPKG_TARGET_TRIPLET AND NOT VCPKG_TARGET_TRIPLET MATCHES "mingw")
    message(FATAL_ERROR
        "vcpkg triplet '${VCPKG_TARGET_TRIPLET}' builds libraries with MSVC, but the compiler is "
        "${CMAKE_CXX_COMPILER_ID} (${CMAKE_CXX_COMPILER}).\n"
        "Use the vcpkg-debug/vcpkg-release preset from Visual Studio, VS Code, or "
        "'Developer PowerShell for VS', then delete the build folder and configure again.")
endif()
include(CheckCXXSourceCompiles)
check_cxx_source_compiles("#include <format>\nint main() { return std::format(\"{}\", 1).size() == 1 ? 0 : 1; }"
    INPUTPROCESSOR_HAS_STD_FORMAT)
if(NOT INPUTPROCESSOR_HAS_STD_FORMAT)
    message(FATAL_ERROR
        "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION} does not provide C++20 <format>. "
        "Use Visual Studio 2022/2026 (MSVC) or GCC 13+, then delete the build folder and configure again.")
endif()

find_package(OpenGL REQUIRED)
find_package(wxWidgets 3.2 CONFIG QUIET)
if(TARGET wx::core)
    set(WX_LIBRARIES wx::core wx::base wx::gl)
else()
    find_package(wxWidgets 3.2 REQUIRED COMPONENTS core base gl)
    include(${wxWidgets_USE_FILE})
    set(WX_LIBRARIES ${wxWidgets_LIBRARIES})
endif()
find_package(assimp CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_path(GLM_INCLUDE_DIR glm/glm.hpp REQUIRED)
find_path(STB_INCLUDE_DIR stb_image.h PATH_SUFFIXES stb REQUIRED)
# JSON of the glTF files (header only; Linux package: rapidjson-dev).
find_path(RAPIDJSON_INCLUDE_DIR rapidjson/document.h REQUIRED)
# Tangents of the normal maps. vcpkg has it; the system-library presets (debug, release) usually don't, so there the
# two source files are downloaded, at the commit the vcpkg port uses.
find_package(mikktspace CONFIG QUIET)
if(NOT TARGET mikktspace::mikktspace)
    include(FetchContent)
    FetchContent_Declare(mikktspace_source
        GIT_REPOSITORY https://github.com/mmikk/MikkTSpace.git
        GIT_TAG 3e895b49d05ea07e4c2133156cfa94369e19e409)
    FetchContent_MakeAvailable(mikktspace_source) # The repository has no CMakeLists.txt: this only downloads it
    add_library(mikktspace STATIC ${mikktspace_source_SOURCE_DIR}/mikktspace.c)
    target_include_directories(mikktspace PUBLIC ${mikktspace_source_SOURCE_DIR})
    add_library(mikktspace::mikktspace ALIAS mikktspace)
endif()

file(GLOB ENGINE_SOURCES CONFIGURE_DEPENDS
    Core/Application/*.cpp Core/Input/Wx/*.cpp Core/Window/Wx/*.cpp
    Core/Systems/Renderer/Opengl/*.cpp Core/Systems/Renderer/Components/*.cpp Core/Systems/Renderer/Environment/*.cpp Core/Systems/Renderer/Material/*.cpp Core/Systems/Renderer/Resource/CubeMapLayout/*.cpp Core/Systems/Renderer/Shadow/*.cpp Core/Systems/Renderer/Shadow/Opengl/*.cpp Core/Systems/Renderer/Skinning/*.cpp Core/Systems/Transform/*.cpp Core/Systems/Script/*.cpp Core/Systems/Animation/*.cpp Core/Systems/Animation/Interpolation/*.cpp Core/Systems/Animation/Property/*.cpp Core/Systems/Animation/StateMachine/*.cpp Core/Systems/Animation/StateMachine/Condition/*.cpp Core/Logger/*.cpp Core/Logger/SpdLog/*.cpp Core/Memory/*.cpp Core/ECS/*.cpp Core/Scene/*.cpp
    Domain/Camera/OrbitCamera/*.cpp Domain/Camera/OrbitCamera/States/*.cpp
    Domain/Model/Formats/*.cpp Domain/Model/Formats/Gltf/*.cpp Domain/Model/Formats/Stl/*.cpp Domain/Model/Formats/Ply/*.cpp Domain/Model/Formats/Obj/*.cpp Domain/Model/Importers/*.cpp Domain/Model/Exporters/*.cpp Domain/Model/Fallback/Assimp/*.cpp)
add_library(engine STATIC ${ENGINE_SOURCES} Core/Window/WindowPlatformFactory.cpp
    Core/Systems/Renderer/RendererPlatformFactory.cpp Core/Systems/Renderer/RendererSystem.cpp Core/Systems/Renderer/CameraManager.cpp Core/Systems/Renderer/LightManager.cpp Domain/Model/RenderModel.cpp Domain/Model/AdsMaterial.cpp Domain/Model/AnimationTrackReader.cpp Domain/Model/ModelNodeBuilder.cpp Domain/Model/NodeTreeReader.cpp Library/Glad/src/glad.c)
target_include_directories(engine PUBLIC Core Domain Library/Glad ${GLM_INCLUDE_DIR} PRIVATE ${STB_INCLUDE_DIR} ${RAPIDJSON_INCLUDE_DIR})
target_link_libraries(engine PUBLIC ${WX_LIBRARIES} OpenGL::GL assimp::assimp mikktspace::mikktspace spdlog::spdlog ${CMAKE_DL_LIBS})
add_executable(DomainDemo main.cpp)
target_link_libraries(DomainDemo PRIVATE engine)

# Editor: its own window and panels (wxAUI + wxPropertyGrid), injected into the Application (Editor/main.cpp).
option(INPUTPROCESSOR_BUILD_EDITOR "Build the Editor app" ON)
if(INPUTPROCESSOR_BUILD_EDITOR)
    if(TARGET wx::core)
        set(EDITOR_WX_LIBRARIES wx::aui wx::propgrid)
    else()
        find_package(wxWidgets 3.2 REQUIRED COMPONENTS aui propgrid core base gl)
        set(EDITOR_WX_LIBRARIES ${wxWidgets_LIBRARIES})
    endif()
    file(GLOB_RECURSE EDITOR_SOURCES CONFIGURE_DEPENDS Editor/*.cpp)
    add_executable(Editor ${EDITOR_SOURCES})
    # Editor headers are included as <Editor/...>.
    target_include_directories(Editor PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(Editor PRIVATE engine ${EDITOR_WX_LIBRARIES})
endif()

enable_testing()
foreach(test_name IN ITEMS test_core test_animation test_engine_logic test_wx_integration)
    add_executable(${test_name} tests/${test_name}.cpp)
    target_link_libraries(${test_name} PRIVATE engine)
    target_compile_definitions(${test_name} PRIVATE TEST_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/assets")
    if(MSVC)
        target_compile_options(${test_name} PRIVATE /UNDEBUG)
    else()
        target_compile_options(${test_name} PRIVATE -UNDEBUG)
    endif()
endforeach()
# The tests of each of these, one file per subject under tests/<folder>/; tests/test_<folder>.cpp only runs them.
foreach(folder IN ITEMS core animation engine_logic)
    file(GLOB_RECURSE TEST_FOLDER_SOURCES CONFIGURE_DEPENDS tests/${folder}/*.cpp)
    target_sources(test_${folder} PRIVATE ${TEST_FOLDER_SOURCES})
endforeach()
# test_wx_integration also runs the Editor with its real window and panels, built from its sources without its main().
if(INPUTPROCESSOR_BUILD_EDITOR)
    set(EDITOR_WINDOW_SOURCES ${EDITOR_SOURCES})
    list(FILTER EDITOR_WINDOW_SOURCES EXCLUDE REGEX "/Editor/main\\.cpp$")
    target_sources(test_wx_integration PRIVATE ${EDITOR_WINDOW_SOURCES})
    target_include_directories(test_wx_integration PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(test_wx_integration PRIVATE INPUTPROCESSOR_BUILD_EDITOR)
    target_link_libraries(test_wx_integration PRIVATE ${EDITOR_WX_LIBRARIES})
endif()
# Editor logic that needs no window or GL (primitives, presets, picking, gizmo math), built from the Editor sources.
file(GLOB_RECURSE EDITOR_TEST_SOURCES CONFIGURE_DEPENDS tests/editor/*.cpp)
add_executable(test_editor tests/test_editor.cpp ${EDITOR_TEST_SOURCES}
    Editor/Animation/AnimationEditing.cpp Editor/Animation/AnimatorGraphLayout.cpp Editor/Animation/AnimatorSelection.cpp Editor/Animation/TrackTargets.cpp Editor/Assets/TextureLibrary.cpp Editor/Gizmo/GizmoMeshes.cpp Editor/Gizmo/LightGizmo.cpp Editor/Gizmo/SelectionBoundsGizmo.cpp
    Editor/Gizmo/TransformGizmo.cpp Editor/History/ComponentRecorders.cpp Editor/History/ControllerRecord.cpp Editor/History/HistoryStack.cpp
    Editor/History/SceneHistory.cpp Editor/History/SceneNodeIds.cpp Editor/History/SceneRecord.cpp Editor/History/SceneStep.cpp
    Editor/Scene/MeshPrimitives.cpp Editor/Scene/ModelExport.cpp Editor/Scene/ModelImport.cpp Editor/Scene/NodeBounds.cpp Editor/Scene/NodePresets.cpp
    Editor/Viewport/FrameStatistics.cpp Editor/Viewport/ViewportPicker.cpp)
target_include_directories(test_editor PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_editor PRIVATE engine)
target_compile_definitions(test_editor PRIVATE TEST_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/assets")
if(MSVC)
    target_compile_options(test_editor PRIVATE /UNDEBUG)
else()
    target_compile_options(test_editor PRIVATE -UNDEBUG)
endif()
add_test(NAME core COMMAND test_core)
add_test(NAME animation COMMAND test_animation)
add_test(NAME engine_logic COMMAND test_engine_logic)
add_test(NAME wx_integration COMMAND test_wx_integration)
add_test(NAME editor COMMAND test_editor)
set_tests_properties(core animation editor PROPERTIES TIMEOUT 30)
# Imports the sample models: about 30 s on its own in a debug build
set_tests_properties(engine_logic PROPERTIES TIMEOUT 90)
# Opens windows and draws: about 30 s on its own, more while the machine is busy
set_tests_properties(wx_integration PROPERTIES TIMEOUT 180)
