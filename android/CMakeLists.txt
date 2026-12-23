# MusicBrew for Android, Milestone 1: an instrument to play. It shares the sounds, the sound engine, the look and the
# updater with the Pop!_OS app. Built for a computer instead, it opens in a window without sound, for testing.
# Built by .github/workflows/android.yml; see README.md in this folder.
cmake_minimum_required(VERSION 3.21)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" MB_ANDROID_VERSION LIMIT_COUNT 1)
project(MusicBrewAndroid VERSION ${MB_ANDROID_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick Network)
if(ANDROID AND Qt6_VERSION VERSION_LESS 6.9)
    message(FATAL_ERROR "The Android build needs Qt 6.9 or newer: older ones are not laid out for 16 KB pages.")
endif()
qt_standard_project_setup()

set(MB_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set(MB_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
foreach(need space-brew/src/core/SpaceBrew.hpp vox-brew/src/dsp/Harmonizer.cpp level-brew/src/LevelEngine.hpp tune-brew/src/TuneEngine.hpp)
    if(NOT EXISTS ${MB_ROOT}/engines/${need})
        message(FATAL_ERROR "engines/${need} is missing. Run: git submodule update --init --recursive")
    endif()
endforeach()

# The sounds that come with the tablet app. To add one, add its name here (a folder in resources/instruments).
set(MB_SOUNDS felt epiano chapel-organ string-cloud strings harp kalimba sequence-bass super-pluck strum-plate chords-strum glide-lead)
# They go into the .apk as files, next to the Android package's own.
set(MB_PACKAGE ${CMAKE_CURRENT_BINARY_DIR}/package)
set(MB_FROM ${MB_ROOT}/resources/instruments)
file(REMOVE_RECURSE ${CMAKE_CURRENT_BINARY_DIR}/package)
file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/package/ DESTINATION ${MB_PACKAGE})
file(COPY ${MB_FROM}/sounds.txt DESTINATION ${MB_PACKAGE}/assets/instruments)
foreach(sound ${MB_SOUNDS})
    file(COPY ${MB_FROM}/${sound} DESTINATION ${MB_PACKAGE}/assets/instruments)
    file(STRINGS ${MB_FROM}/${sound}/instrument.txt lines REGEX "^(samples|strum) ")
    foreach(line ${lines})
        string(REGEX REPLACE "^(samples|strum) +" "" folder "${line}")
        file(COPY ${MB_FROM}/${folder} DESTINATION ${MB_PACKAGE}/assets/instruments/samples)
    endforeach()
endforeach()

# The sound engine, the same files the Pop!_OS app is made from.
file(GLOB MB_SPACE_SOURCES ${MB_ROOT}/engines/space-brew/src/spaces/*.cpp)
file(GLOB MB_ANALOG_SOURCES ${MB_ROOT}/src/engine/analog/*.cpp)
file(GLOB MB_VOX_SOURCES ${MB_ROOT}/engines/vox-brew/src/dsp/*.cpp)
add_library(mbdsp STATIC ${MB_SPACE_SOURCES} ${MB_ANALOG_SOURCES} ${MB_VOX_SOURCES}
    ${MB_ROOT}/src/engine/Analog.cpp ${MB_ROOT}/src/engine/VoxInsert.cpp ${MB_ROOT}/src/engine/TrackEffects.cpp ${MB_ROOT}/src/engine/Amp.cpp
    ${MB_ROOT}/src/engine/Instrument.cpp AudioClipOgg.cpp ${MB_ROOT}/vendor/stb/stb_vorbis.c)
target_include_directories(mbdsp PUBLIC ${MB_ROOT}/src/engine)
target_compile_options(mbdsp PRIVATE -w -fsigned-char)      # signed, as on a computer: ARM's own habit is the other one
set_target_properties(mbdsp PROPERTIES AUTOMOC OFF POSITION_INDEPENDENT_CODE ON)

qt_add_executable(musicbrew
    main.cpp Player.cpp Player.hpp AudioOut.cpp AudioOut.hpp
    ${MB_SRC}/app/Updater.cpp ${MB_SRC}/app/Updater.hpp)
# Loaded by its resource path, as the Pop!_OS app does: on Android, looking it up by module name finds no Main.
set(MB_SHARED_QML "")
foreach(f Theme.qml SideStrip.qml)
    set_source_files_properties(${MB_SRC}/ui/${f} PROPERTIES QT_RESOURCE_ALIAS ${f})
    list(APPEND MB_SHARED_QML ${MB_SRC}/ui/${f})
endforeach()
set_source_files_properties(${MB_SRC}/ui/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set(MB_FILES "")
foreach(f fonts/RedHatDisplay-Regular.ttf fonts/RedHatDisplay-Bold.ttf fonts/ShareTechMono-Regular.ttf textures/copper-left.png textures/copper-right.png)
    set_source_files_properties(${MB_ROOT}/resources/${f} PROPERTIES QT_RESOURCE_ALIAS ${f})
    list(APPEND MB_FILES ${MB_ROOT}/resources/${f})
endforeach()
qt_add_qml_module(musicbrew URI MusicBrew VERSION 1.0 RESOURCE_PREFIX / QML_FILES Main.qml Keyboard.qml ${MB_SHARED_QML} RESOURCES ${MB_FILES})

# Android's own version number must go up with every release, or the update is refused.
# 0.0.1 -> 100, 0.6.3 -> 60300: room for the Pop!_OS numbering when the two meet.
set(MB_VERSION_CODE 0)
math(EXPR MB_VERSION_CODE "${PROJECT_VERSION_MAJOR} * 1000000 + ${PROJECT_VERSION_MINOR} * 10000 + ${PROJECT_VERSION_PATCH} * 100")

target_compile_definitions(musicbrew PRIVATE MB_VERSION="${PROJECT_VERSION}" MB_LIBRARY="${MB_PACKAGE}/assets/instruments")
target_include_directories(musicbrew PRIVATE ${MB_SRC}/app)
# Android has no OpenSSL of its own, and Qt needs it for https (the updater talks to GitHub that way).
# The build fetches KDAB's prebuilt OpenSSL for Android (the copy Qt's documentation points to) and passes its folder here.
set(MB_ANDROID_OPENSSL_DIR "" CACHE PATH "A checkout of https://github.com/KDAB/android_openssl")
if(ANDROID)
    if(NOT EXISTS "${MB_ANDROID_OPENSSL_DIR}/android_openssl.cmake")
        message(FATAL_ERROR "MB_ANDROID_OPENSSL_DIR must point to a checkout of KDAB's android_openssl (see android/README.md).")
    endif()
    include(${MB_ANDROID_OPENSSL_DIR}/android_openssl.cmake)
    add_android_openssl_libraries(musicbrew)
endif()

# Laid out for 16 KB memory pages, which newer Android devices need; 4 KB devices load it too.
if(ANDROID)
    target_link_options(musicbrew PRIVATE -Wl,-z,max-page-size=16384)
endif()
target_link_libraries(musicbrew PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network mbdsp)
if(ANDROID)
    target_link_libraries(musicbrew PRIVATE aaudio)
else()
    # Plays every sound through the same code as the tablet, without a screen or a speaker.
    qt_add_executable(player-test player_test.cpp Player.cpp Player.hpp AudioOut.cpp AudioOut.hpp)
    target_compile_definitions(player-test PRIVATE MB_LIBRARY="${MB_PACKAGE}/assets/instruments")
    target_link_libraries(player-test PRIVATE Qt6::Core Qt6::Gui mbdsp)
endif()
set_target_properties(musicbrew PROPERTIES
    QT_ANDROID_PACKAGE_SOURCE_DIR ${MB_PACKAGE}
    QT_ANDROID_PACKAGE_NAME org.musicbrew.app
    QT_ANDROID_APP_NAME MusicBrew
    QT_ANDROID_VERSION_NAME ${PROJECT_VERSION}
    QT_ANDROID_VERSION_CODE ${MB_VERSION_CODE}
    QT_ANDROID_MIN_SDK_VERSION 29
    QT_ANDROID_TARGET_SDK_VERSION 34)
