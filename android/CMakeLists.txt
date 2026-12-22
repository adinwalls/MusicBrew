# MusicBrew for Android, Milestone 0: a small placeholder app whose job is to prove updates work.
# It shares the updater with the Pop!_OS app (src/app/Updater.cpp). The real app moves over from Milestone 1.
# Built by .github/workflows/android.yml; see README.md in this folder.
cmake_minimum_required(VERSION 3.21)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" MB_ANDROID_VERSION LIMIT_COUNT 1)
project(MusicBrewAndroid VERSION ${MB_ANDROID_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.9 REQUIRED COMPONENTS Core Gui Qml Quick Network)
qt_standard_project_setup()

set(MB_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../src)
qt_add_executable(musicbrew
    main.cpp
    ${MB_SRC}/app/Updater.cpp ${MB_SRC}/app/Updater.hpp)
# Loaded by its resource path, as the Pop!_OS app does: on Android, looking it up by module name finds no Main.
qt_add_qml_module(musicbrew URI MusicBrewAndroid VERSION 1.0 RESOURCE_PREFIX / QML_FILES Main.qml)

# Android's own version number must go up with every release, or the update is refused.
# 0.0.1 -> 100, 0.6.3 -> 60300: room for the Pop!_OS numbering when the two meet.
set(MB_VERSION_CODE 0)
math(EXPR MB_VERSION_CODE "${PROJECT_VERSION_MAJOR} * 1000000 + ${PROJECT_VERSION_MINOR} * 10000 + ${PROJECT_VERSION_PATCH} * 100")

target_compile_definitions(musicbrew PRIVATE MB_VERSION="${PROJECT_VERSION}")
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
target_link_libraries(musicbrew PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network)
set_target_properties(musicbrew PROPERTIES
    QT_ANDROID_PACKAGE_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/package
    QT_ANDROID_PACKAGE_NAME org.musicbrew.app
    QT_ANDROID_APP_NAME MusicBrew
    QT_ANDROID_VERSION_NAME ${PROJECT_VERSION}
    QT_ANDROID_VERSION_CODE ${MB_VERSION_CODE}
    QT_ANDROID_MIN_SDK_VERSION 29
    QT_ANDROID_TARGET_SDK_VERSION 34)
