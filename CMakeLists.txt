cmake_minimum_required(VERSION 3.20)
project(DLeveryMaps LANGUAGES CXX)

# BakkesMod SDK: by default the copy BakkesMod installs in %APPDATA%\bakkesmod\bakkesmod\bakkesmodsdk.
# Override with -DBAKKESMOD_SDK=<path> (e.g. a clone of https://github.com/bakkesmodorg/BakkesModSDK).
set(BAKKESMOD_SDK "$ENV{APPDATA}/bakkesmod/bakkesmod/bakkesmodsdk" CACHE PATH "BakkesMod SDK folder")
if(NOT EXISTS "${BAKKESMOD_SDK}/include/bakkesmod/plugin/bakkesmodplugin.h")
  message(FATAL_ERROR "BakkesMod SDK not found at ${BAKKESMOD_SDK}. Pass -DBAKKESMOD_SDK=<path>.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")

set(IMGUI ${CMAKE_SOURCE_DIR}/external/imgui/imgui)

add_library(DLeveryMaps SHARED
  src/DLeveryMaps.cpp
  src/Core.cpp
  src/Unzip.cpp
  ${IMGUI}/imgui.cpp
  ${IMGUI}/imgui_draw.cpp
  ${IMGUI}/imgui_widgets.cpp
)
target_include_directories(DLeveryMaps PRIVATE "${BAKKESMOD_SDK}/include" ${CMAKE_SOURCE_DIR}/external/imgui)
target_compile_definitions(DLeveryMaps PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_compile_options(DLeveryMaps PRIVATE /utf-8 /W3 /permissive- /EHsc)
target_link_libraries(DLeveryMaps PRIVATE "${BAKKESMOD_SDK}/lib/pluginsdk.lib" winhttp shell32 ole32)
