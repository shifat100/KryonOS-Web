cmake_minimum_required(VERSION 3.20)
project(KryonOSDesktopSimulator VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(FETCHCONTENT_QUIET OFF)
include(FetchContent)

if(NOT EMSCRIPTEN)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(SDL2
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-2.30.11
    GIT_SHALLOW TRUE
  )
  FetchContent_MakeAvailable(SDL2)
endif()

FetchContent_Declare(duktape
  URL https://github.com/svaarala/duktape/releases/download/v2.7.0/duktape-2.7.0.tar.xz
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(duktape)
add_library(duktape STATIC "${duktape_SOURCE_DIR}/src/duktape.c")
target_include_directories(duktape PUBLIC "${duktape_SOURCE_DIR}/src")

add_executable(KryonOS-Simulator
  src/main.cpp
  src/Runtime.cpp
  src/Graphics.cpp
)
target_include_directories(KryonOS-Simulator PRIVATE include)

if(EMSCRIPTEN)
  target_link_libraries(KryonOS-Simulator PRIVATE duktape)
  target_compile_options(KryonOS-Simulator PRIVATE "SHELL:-sUSE_SDL=2")
  target_link_options(KryonOS-Simulator PRIVATE
    "SHELL:-sUSE_SDL=2"
    "SHELL:-sASYNCIFY"
    "SHELL:-sALLOW_MEMORY_GROWTH=1"
    "SHELL:-sFORCE_FILESYSTEM=1"
    "SHELL:-sEXPORTED_FUNCTIONS=_main,_malloc,_free"
    "SHELL:-sEXPORTED_RUNTIME_METHODS=FS,UTF8ToString,stringToUTF8,lengthBytesUTF8"
    "SHELL:--shell-file ${CMAKE_SOURCE_DIR}/web/shell.html"
    "SHELL:--preload-file ${CMAKE_SOURCE_DIR}/samples@/samples"
  )
  set_target_properties(KryonOS-Simulator PROPERTIES SUFFIX ".html")
else()
  target_link_libraries(KryonOS-Simulator PRIVATE duktape SDL2::SDL2-static)
  if(WIN32)
    target_compile_definitions(KryonOS-Simulator PRIVATE SDL_MAIN_HANDLED)
  endif()
  if(MINGW)
    target_link_options(KryonOS-Simulator PRIVATE -static)
  endif()
  add_custom_command(TARGET KryonOS-Simulator POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/samples" "$<TARGET_FILE_DIR:KryonOS-Simulator>/samples"
  )
endif()

if(MSVC)
  target_compile_options(KryonOS-Simulator PRIVATE /W4)
else()
  target_compile_options(KryonOS-Simulator PRIVATE -Wall -Wextra -Wpedantic)
endif()