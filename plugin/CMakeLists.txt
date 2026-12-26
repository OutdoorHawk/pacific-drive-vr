cmake_minimum_required(VERSION 3.24)

project(pacific-drive-vr LANGUAGES C CXX)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options(/MP)

include(FetchContent)
FetchContent_Declare(uevr
	GIT_REPOSITORY "https://github.com/praydog/UEVR"
	GIT_TAG 1a810f69fe4cab82b352c574763959d4390b84ce
	GIT_SUBMODULES "dependencies/submodules/glm" "dependencies/submodules/imgui"
	SOURCE_SUBDIR "not-built"
)
FetchContent_MakeAvailable(uevr)

set(SUBMODULES "${uevr_SOURCE_DIR}/dependencies/submodules")

add_library(glm STATIC "${SUBMODULES}/glm/glm/detail/glm.cpp")
target_include_directories(glm SYSTEM PUBLIC "${SUBMODULES}/glm")

add_library(imgui STATIC
	"${SUBMODULES}/imgui/imgui.cpp"
	"${SUBMODULES}/imgui/imgui_demo.cpp"
	"${SUBMODULES}/imgui/imgui_draw.cpp"
	"${SUBMODULES}/imgui/imgui_tables.cpp"
	"${SUBMODULES}/imgui/imgui_widgets.cpp"
)
target_compile_definitions(imgui PUBLIC
	"IMGUI_USER_CONFIG=\"${uevr_SOURCE_DIR}/src/uevr-imgui/uevr_imconfig.hpp\""
)
target_include_directories(imgui SYSTEM PUBLIC "${SUBMODULES}/imgui" "${uevr_SOURCE_DIR}/src/uevr-imgui")

set(RENDERLIB "${uevr_SOURCE_DIR}/examples/renderlib")
add_library(plugin_renderlib STATIC
	"${RENDERLIB}/imgui/imgui_impl_dx11.cpp"
	"${RENDERLIB}/imgui/imgui_impl_dx12.cpp"
	"${RENDERLIB}/imgui/imgui_impl_win32.cpp"
	"${RENDERLIB}/rendering/d3d11.cpp"
	"${RENDERLIB}/rendering/d3d12.cpp"
)
target_compile_features(plugin_renderlib PUBLIC cxx_std_23)
target_compile_options(plugin_renderlib PUBLIC /EHa)
target_include_directories(plugin_renderlib SYSTEM PUBLIC "${RENDERLIB}" "${uevr_SOURCE_DIR}/include")
target_link_libraries(plugin_renderlib PUBLIC imgui)

file(GLOB_RECURSE PLUGIN_SOURCES CONFIGURE_DEPENDS "src/*.cpp")
add_library(pacific_drive_plugin SHARED ${PLUGIN_SOURCES})
target_compile_options(pacific_drive_plugin PRIVATE /utf-8)
target_include_directories(pacific_drive_plugin PRIVATE include)
target_link_libraries(pacific_drive_plugin PRIVATE glm plugin_renderlib)

add_executable(motion_tests EXCLUDE_FROM_ALL tests/motion_tests.cpp src/motion/Glove.cpp src/motion/Settings.cpp)
target_compile_options(motion_tests PRIVATE /utf-8)
target_compile_features(motion_tests PRIVATE cxx_std_23)
target_include_directories(motion_tests PRIVATE include)
target_link_libraries(motion_tests PRIVATE glm imgui)
