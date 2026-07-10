cmake_minimum_required(VERSION 3.16)
project(SurveyLinePlanner VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include(FetchContent)

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    SDL2
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG        release-2.30.10
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(SDL2)

FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.6
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(imgui)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb_image.h")
    file(DOWNLOAD
        "https://raw.githubusercontent.com/nothings/stb/master/stb_image.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb_image.h"
        SHOW_PROGRESS
    )
endif()

add_library(imgui_sdl STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer2.cpp
)
target_include_directories(imgui_sdl PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui_sdl PUBLIC SDL2::SDL2-static)

add_executable(SurveyLinePlanner
    src/main.cpp
    src/App.cpp
    src/UiStyle.cpp
    src/Coordinates.cpp
    src/MapTypes.cpp
    src/TileMapLayer.cpp
    src/WmsMapLayer.cpp
    src/SurveyGeometry.cpp
    src/CsvIO.cpp
    src/ShpIO.cpp
    src/HttpClient.cpp
    src/stb_image_impl.cpp
)

target_include_directories(SurveyLinePlanner PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)

target_link_libraries(SurveyLinePlanner PRIVATE
    imgui_sdl
    SDL2::SDL2-static
    SDL2::SDL2main
    winhttp
    comdlg32
    gdiplus
    ole32
)

if(MINGW)
    target_link_options(SurveyLinePlanner PRIVATE -static -static-libgcc -static-libstdc++)
endif()

if(WIN32)
    set_target_properties(SurveyLinePlanner PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
