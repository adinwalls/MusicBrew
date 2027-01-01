# MusicBrew for Android: the studio of the Pop!_OS app, from the same files, and an instrument to play. What differs is
# here: the sound output, reading audio files, no plugins, and sounds that are unpacked from the .apk. Built for a computer instead, it opens in a window without sound, for testing.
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

# The sounds, kits and grooves go into the .apk as files, next to the Android package's own.
set(MB_PACKAGE ${CMAKE_CURRENT_BINARY_DIR}/package)
file(REMOVE_RECURSE ${CMAKE_CURRENT_BINARY_DIR}/package)
file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/package/ DESTINATION ${MB_PACKAGE})
foreach(part instruments kits drummer)
    file(COPY ${MB_ROOT}/resources/${part} DESTINATION ${MB_PACKAGE}/assets)
endforeach()

file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/check DESTINATION ${MB_PACKAGE}/assets)       # one second of a tone, for the self-check on simulated devices

# The sound engine, the same files the Pop!_OS app is made from.
include(Airwindows.cmake)
set(MB_ARM ${CMAKE_CURRENT_BINARY_DIR}/airwindows)
mb_airwindows_for_arm(${MB_ARM})
file(GLOB MB_SPACE_SOURCES ${MB_ARM}/engines/space-brew/src/spaces/*.cpp)
file(GLOB MB_ANALOG_SOURCES ${MB_ARM}/src/engine/analog/*.cpp)
set_source_files_properties(${MB_SPACE_SOURCES} ${MB_ANALOG_SOURCES} PROPERTIES COMPILE_OPTIONS "-include;${MB_ARM}/two.hpp")
file(GLOB MB_VOX_SOURCES ${MB_ROOT}/engines/vox-brew/src/dsp/*.cpp)
add_library(mbdsp STATIC ${MB_SPACE_SOURCES} ${MB_ANALOG_SOURCES} ${MB_VOX_SOURCES}
    ${MB_ROOT}/vendor/stb/stb_vorbis.c ${MB_ROOT}/vendor/dr/readers.c ${MB_ROOT}/vendor/miniz/miniz.c
    ${MB_ROOT}/vendor/libsamplerate/samplerate.c ${MB_ROOT}/vendor/libsamplerate/src_sinc.c ${MB_ROOT}/vendor/libsamplerate/src_linear.c ${MB_ROOT}/vendor/libsamplerate/src_zoh.c
    ReadAudio.cpp)
foreach(f Analog VoxInsert Tempo TrackEffects Amp Align Guess Suno MidiFile AudioClip DrumKit Drummer Instrument)
    target_sources(mbdsp PRIVATE ${MB_ROOT}/src/engine/${f}.cpp)
endforeach()
target_include_directories(mbdsp PUBLIC ${MB_ROOT}/src/engine PRIVATE ${MB_ROOT}/vendor/libsamplerate)
target_compile_definitions(mbdsp PUBLIC MB_TABLET
    PRIVATE PACKAGE="libsamplerate" VERSION="0.2.2" ENABLE_SINC_FAST_CONVERTER ENABLE_SINC_MEDIUM_CONVERTER HAVE_STDBOOL_H)      # its 9 MB table for the best converter is left out: MusicBrew uses the medium one
target_compile_options(mbdsp PRIVATE -w -fsigned-char)      # signed, as on a computer: ARM's own habit is the other one
set_target_properties(mbdsp PROPERTIES AUTOMOC OFF POSITION_INDEPENDENT_CODE ON)

# The studio, without its own main(): the app and song-test are both made from it.
set(MB_STUDIO
    ${MB_SRC}/app/AppController.cpp ${MB_SRC}/app/AppController.hpp ${MB_SRC}/app/ChordRow.cpp ${MB_SRC}/app/ImportFiles.cpp ${MB_SRC}/app/ConvertAudio.cpp ${MB_SRC}/app/ConvertAudio.hpp ${MB_SRC}/app/Dropbox.cpp ${MB_SRC}/app/Dropbox.hpp
    ${MB_SRC}/app/Updater.cpp ${MB_SRC}/app/Updater.hpp ${MB_SRC}/app/SunoInbox.cpp ${MB_SRC}/app/SunoInbox.hpp
    Shelf.cpp TabletAudio.cpp AudioOut.cpp AudioIn.cpp Microphone.cpp NoPlugins.cpp BringSong.cpp Share.cpp Keyboards.cpp)
set(MB_DROPBOX_APP_KEY "" CACHE STRING "The Dropbox app key for built-in sync")
qt_add_executable(musicbrew main.cpp Player.cpp Player.hpp ${MB_STUDIO})
# Loaded by its resource path, as the Pop!_OS app does: on Android, looking it up by module name finds no Main.
file(GLOB MB_UI CONFIGURE_DEPENDS ${MB_SRC}/ui/*.qml)
foreach(f ${MB_UI})
    get_filename_component(name ${f} NAME)
    set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()
set_source_files_properties(${MB_SRC}/ui/Theme.qml ${MB_SRC}/ui/Song.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set(MB_FILES "")
file(GLOB MB_ART RELATIVE ${MB_ROOT}/resources ${MB_ROOT}/resources/textures/*.png ${MB_ROOT}/resources/fonts/RedHatDisplay-Regular.ttf ${MB_ROOT}/resources/fonts/RedHatDisplay-Bold.ttf ${MB_ROOT}/resources/fonts/ShareTechMono-Regular.ttf ${MB_ROOT}/resources/fonts/MusicBrewSymbols.ttf)
foreach(f ${MB_ART})
    set_source_files_properties(${MB_ROOT}/resources/${f} PROPERTIES QT_RESOURCE_ALIAS ${f})
    list(APPEND MB_FILES ${MB_ROOT}/resources/${f})
endforeach()
qt_add_qml_module(musicbrew URI MusicBrew VERSION 1.0 RESOURCE_PREFIX / QML_FILES PlayScreen.qml Keyboard.qml SongPicker.qml ${MB_UI} RESOURCES ${MB_FILES})

# Android's own version number must go up with every release, or the update is refused.
# 0.0.1 -> 100, 0.6.3 -> 60300: room for the Pop!_OS numbering when the two meet.
set(MB_VERSION_CODE 0)
math(EXPR MB_VERSION_CODE "${PROJECT_VERSION_MAJOR} * 1000000 + ${PROJECT_VERSION_MINOR} * 10000 + ${PROJECT_VERSION_PATCH} * 100")

add_library(mbstudio INTERFACE)
target_compile_definitions(mbstudio INTERFACE MB_VERSION="${PROJECT_VERSION}" MB_DROPBOX_APP_KEY="${MB_DROPBOX_APP_KEY}"
    MB_LIBRARY="${MB_PACKAGE}/assets" MB_KITS_DIR="" MB_DRUMMER_DIR="" MB_DEMO_DIR="" MB_INSTRUMENTS_DIR="")
target_include_directories(mbstudio INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/compat ${CMAKE_CURRENT_SOURCE_DIR} ${MB_SRC}/app)
target_compile_options(mbstudio INTERFACE -fsigned-char)
target_link_libraries(mbstudio INTERFACE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Network mbdsp)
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
target_link_libraries(musicbrew PRIVATE mbstudio Qt6::Quick)
if(ANDROID)
    target_link_libraries(musicbrew PRIVATE aaudio mediandk)
else()
    # Plays every sound through the same code as the tablet, without a screen or a speaker.
    qt_add_executable(player-test player_test.cpp Player.cpp Player.hpp ${MB_STUDIO})
    target_link_libraries(player-test PRIVATE mbstudio)
    # Opens, saves and brings in songs as the tablet does.
    qt_add_executable(song-test song_test.cpp ${MB_STUDIO})
    target_link_libraries(song-test PRIVATE mbstudio)
    # Records what the stand-in speaker plays, and checks that it lands where it was heard.
    qt_add_executable(record-test record_test.cpp ${MB_STUDIO})
    target_link_libraries(record-test PRIVATE mbstudio)
endif()
set_target_properties(musicbrew PROPERTIES
    QT_ANDROID_PACKAGE_SOURCE_DIR ${MB_PACKAGE}
    QT_ANDROID_PACKAGE_NAME org.musicbrew.app
    QT_ANDROID_APP_NAME MusicBrew
    QT_ANDROID_VERSION_NAME ${PROJECT_VERSION}
    QT_ANDROID_VERSION_CODE ${MB_VERSION_CODE}
    QT_ANDROID_MIN_SDK_VERSION 29
    QT_ANDROID_TARGET_SDK_VERSION 34)
