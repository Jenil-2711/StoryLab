cmake_minimum_required(VERSION 3.16)
project(storylab VERSION 0.8.0 LANGUAGES CXX)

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
  src/engine/export.cpp
  src/engine/fill.cpp
  src/engine/frames.cpp
  src/engine/healer.cpp
  src/engine/marks.cpp
  src/engine/process.cpp
  src/engine/save.cpp
  src/engine/score.cpp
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

# The app window needs Qt 6. Without it, only the command is built.
find_package(Qt6 QUIET COMPONENTS Widgets Multimedia OPTIONAL_COMPONENTS Test)
if(Qt6_FOUND)
  add_library(storylab_window STATIC
    src/app/cleaner.cpp src/app/cleaner.h
    src/app/clip_timeline.cpp src/app/clip_timeline.h
    src/app/dial.cpp src/app/dial.h
    src/app/editor_page.cpp src/app/editor_page.h
    src/app/exporter.cpp src/app/exporter.h
    src/app/home_page.cpp src/app/home_page.h
    src/app/library.cpp src/app/library.h
    src/app/main_window.cpp src/app/main_window.h
    src/app/pictures.cpp
    src/app/player.cpp src/app/player.h
    src/app/project.cpp src/app/project.h
    src/app/project_page.cpp src/app/project_page.h
    src/app/queue.cpp src/app/queue.h
    src/app/room.cpp src/app/room.h
    src/app/sounds.cpp
    src/app/stage.cpp src/app/stage.h
    src/app/text_art.cpp
    src/app/theme.cpp
    src/app/timeline.cpp src/app/timeline.h
    src/app/welcome_page.cpp src/app/welcome_page.h
    assets/welcome.qrc
  )
  set_target_properties(storylab_window PROPERTIES AUTOMOC ON AUTORCC ON)
  target_compile_options(storylab_window PRIVATE -Wall -Wextra)
  target_link_libraries(storylab_window PUBLIC storylab_engine Qt6::Widgets Qt6::Multimedia)

  add_executable(storylab_app MACOSX_BUNDLE src/app/main.cpp)
  target_compile_definitions(storylab_app PRIVATE STORYLAB_VERSION="${PROJECT_VERSION}")
  target_link_libraries(storylab_app PRIVATE storylab_window)
  if(APPLE)
    set_target_properties(storylab_app PROPERTIES
      OUTPUT_NAME StoryLab
      MACOSX_BUNDLE_BUNDLE_NAME StoryLab
      MACOSX_BUNDLE_GUI_IDENTIFIER io.github.jenil-2711.storylab
      MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
      MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    )
  endif()
  message(STATUS "Qt ${Qt6_VERSION} found: the app window will be built")
else()
  message(STATUS "Qt 6 not found: only the command will be built")
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(storylab_tests tests/engine_tests.cpp)
  target_compile_options(storylab_tests PRIVATE -Wall -Wextra)
  target_link_libraries(storylab_tests PRIVATE storylab_engine)
  # One entry per test, so ctest can run them at the same time.
  foreach(name finds-end-card leaves-other-reels-alone frames-out-of-order removes-watermark brings-back-hidden-picture
          leaves-no-ghost late-swap keeps-bars-straight
          never-overwrites progress-and-cancel marked-by-hand biggest-free-part score many-at-once
          export text-and-music clear-errors command)
    add_test(NAME ${name} COMMAND storylab_tests $<TARGET_FILE:storylab> ${name})
  endforeach()

  if(Qt6Test_FOUND)
    add_executable(storylab_window_tests tests/window_tests.cpp)
    set_target_properties(storylab_window_tests PROPERTIES AUTOMOC ON)
    target_link_libraries(storylab_window_tests PRIVATE storylab_window Qt6::Test)
    add_test(NAME window COMMAND storylab_window_tests)
    if(NOT APPLE)  # a Mac needs a real window to play video
      set_tests_properties(window PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_MEDIA_BACKEND=ffmpeg")
    endif()
  endif()
endif()
