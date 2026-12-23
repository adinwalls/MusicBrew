# Builds only what tests/dropbox_test.sh drives (the Dropbox sync and its command-line driver), so CI can check the
# sync against the stand-in server without the rest of MusicBrew's build needs.
cmake_minimum_required(VERSION 3.21)
project(DropboxTest LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Network)
set(MB ${CMAKE_CURRENT_SOURCE_DIR}/../../..)
add_executable(dropbox-test ${MB}/tests/dropbox_test.cpp ${MB}/src/app/Dropbox.cpp ${MB}/src/app/Dropbox.hpp)
target_link_libraries(dropbox-test PRIVATE Qt6::Core Qt6::Gui Qt6::Network)
