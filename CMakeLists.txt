cmake_minimum_required(VERSION 3.16)
project(FlorinTrust VERSION 1.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(FLORIN_SANITIZE "Build with address and undefined-behaviour checks (GCC/Clang)" OFF)

# On Windows, the program needs no extra runtime from Microsoft.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

find_package(Threads REQUIRED)

add_library(warnings INTERFACE)
if(MSVC)
  target_compile_options(warnings INTERFACE /W4 /utf-8)
  target_compile_definitions(warnings INTERFACE _CRT_SECURE_NO_WARNINGS)  # std::getenv
else()
  target_compile_options(warnings INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
endif()

if(FLORIN_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

# Game rules. No input, output or networking in here.
add_library(engine STATIC src/random.cpp src/board.cpp src/cards.cpp src/game.cpp src/cpu.cpp
                          src/moves.cpp src/event_text.cpp src/statistics.cpp)
target_include_directories(engine PUBLIC src)
target_link_libraries(engine PRIVATE warnings)

# The web page is compiled into the program, so it runs from any folder.
set(WEB_FILES web/index.html web/style.css web/app.js)
set(WEB_SOURCE ${CMAKE_CURRENT_BINARY_DIR}/web_files.cpp)
add_custom_command(
  OUTPUT ${WEB_SOURCE}
  COMMAND ${CMAKE_COMMAND} -DOUTPUT=${WEB_SOURCE} -DWEB_DIR=${CMAKE_CURRENT_SOURCE_DIR}/web
          -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_web.cmake
  DEPENDS ${WEB_FILES} cmake/embed_web.cmake
  VERBATIM)

add_library(webapp STATIC src/json.cpp src/logger.cpp src/saves.cpp src/session.cpp src/web_server.cpp ${WEB_SOURCE})
target_include_directories(webapp SYSTEM PUBLIC third_party/httplib)
target_link_libraries(webapp PUBLIC engine Threads::Threads PRIVATE warnings)
if(WIN32)
  target_compile_definitions(webapp PUBLIC _WIN32_WINNT=0x0A00 NOMINMAX)
  target_link_libraries(webapp PUBLIC ws2_32)
endif()

add_executable(florin-trust src/main.cpp)
target_link_libraries(florin-trust PRIVATE webapp warnings)

include(CTest)
if(BUILD_TESTING)
  add_executable(florin-tests tests/main.cpp tests/engine_tests.cpp tests/standard_tests.cpp tests/turn_tests.cpp
                               tests/money_tests.cpp tests/save_tests.cpp tests/people_tests.cpp
                               tests/full_game_tests.cpp tests/web_tests.cpp)
  target_include_directories(florin-tests SYSTEM PRIVATE third_party/doctest)
  target_link_libraries(florin-tests PRIVATE webapp warnings)
  foreach(suite engine random-moves full-games balance standard-easy standard-normal standard-hard standard-balance web saves people)
    add_test(NAME ${suite} COMMAND florin-tests --test-suite=${suite})
  endforeach()
endif()

# "cmake --build build --config Release --target package" makes the file for players.
install(TARGETS florin-trust DESTINATION .)
install(FILES packaging/HOW_TO_PLAY.txt packaging/THIRD_PARTY.txt DESTINATION .)
install(FILES LICENSE DESTINATION . RENAME LICENSE.txt)
if(WIN32)
  set(PLATFORM windows)
elseif(APPLE)
  set(PLATFORM macos)
else()
  set(PLATFORM linux)
endif()
set(CPACK_PACKAGE_FILE_NAME florin-trust-${PROJECT_VERSION}-${PLATFORM})
if(PLATFORM STREQUAL linux)
  set(CPACK_GENERATOR TGZ)
else()
  set(CPACK_GENERATOR ZIP)
endif()
include(CPack)
