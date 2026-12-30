cmake_minimum_required(VERSION 3.16)
project(storylab VERSION 0.3.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# The engine does all the video work. The command uses it now, and the app
# window will use the same engine later.
add_library(storylab_engine STATIC
  src/engine/clean.cpp
  src/engine/end_card.cpp
  src/engine/frames.cpp
  src/engine/healer.cpp
  src/engine/process.cpp
  src/engine/video_info.cpp
  src/engine/watermark.cpp
)
find_package(Threads REQUIRED)
target_link_libraries(storylab_engine PUBLIC Threads::Threads)
target_include_directories(storylab_engine PUBLIC src)
target_compile_options(storylab_engine PRIVATE -Wall -Wextra)

add_executable(storylab src/main.cpp)
target_compile_options(storylab PRIVATE -Wall -Wextra)
target_compile_definitions(storylab PRIVATE STORYLAB_VERSION="${PROJECT_VERSION}")
target_link_libraries(storylab PRIVATE storylab_engine)

include(CTest)
if(BUILD_TESTING)
  add_executable(storylab_tests tests/engine_tests.cpp)
  target_compile_options(storylab_tests PRIVATE -Wall -Wextra)
  target_link_libraries(storylab_tests PRIVATE storylab_engine)
  # One entry per test, so ctest can run them at the same time.
  foreach(name finds-end-card leaves-other-reels-alone frames-out-of-order removes-watermark brings-back-hidden-picture
          leaves-no-ghost late-swap
          never-overwrites clear-errors command)
    add_test(NAME ${name} COMMAND storylab_tests $<TARGET_FILE:storylab> ${name})
  endforeach()
endif()
