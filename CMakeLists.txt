cmake_minimum_required(VERSION 3.21)
# The version comes from the VERSION file; changing it on main is what makes a release (docs/RELEASING.md).
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" MB_VERSION_FILE LIMIT_COUNT 1)
set(MB_RELEASE_VERSION "${MB_VERSION_FILE}" CACHE STRING "The version number this build reports and is packaged as")
project(MusicBrew VERSION ${MB_RELEASE_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick Network DBus)

# Dropbox sync needs the app key from Dropbox's developer site (see docs/BUILDING.md). Without one it can be typed into Settings.
set(MB_DROPBOX_APP_KEY "" CACHE STRING "The Dropbox app key for built-in sync")
find_package(PkgConfig REQUIRED)
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
pkg_check_modules(SNDFILE REQUIRED IMPORTED_TARGET sndfile)
pkg_check_modules(SAMPLERATE REQUIRED IMPORTED_TARGET samplerate)
pkg_check_modules(LILV REQUIRED IMPORTED_TARGET lilv-0)        # finds and loads other people's LV2 plugins
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)          # MIDI keyboards (the ALSA sequencer)
pkg_check_modules(X11 REQUIRED IMPORTED_TARGET x11)            # a plugin's own window

qt_standard_project_setup()

# SpaceBrew, VoxBrew, LevelBrew and TuneBrew are linked repositories (git submodules). Say so plainly if they are missing or out of date.
foreach(need engines/space-brew/src/core/SpaceBrew.hpp engines/vox-brew/src/dsp/Harmonizer.cpp engines/level-brew/src/LevelEngine.hpp engines/tune-brew/src/TuneEngine.hpp)
    if(NOT EXISTS ${CMAKE_SOURCE_DIR}/${need})
        message(FATAL_ERROR "\n${need} is missing.\nRun this in the MusicBrew folder, then build again:\n\n    git submodule update --init --recursive\n")
    endif()
endforeach()

# The DSP that comes from Airwindows (MIT, compiled unmodified, warnings off) and SpaceBrew's engine.
file(GLOB MB_SPACE_SOURCES engines/space-brew/src/spaces/*.cpp)
file(GLOB MB_ANALOG_SOURCES src/engine/analog/*.cpp)
file(GLOB MB_VOX_SOURCES engines/vox-brew/src/dsp/*.cpp)
add_library(mbdsp STATIC ${MB_SPACE_SOURCES} ${MB_ANALOG_SOURCES} ${MB_VOX_SOURCES} src/engine/Analog.cpp src/engine/VoxInsert.cpp src/engine/Tempo.cpp src/engine/TrackEffects.cpp src/engine/Amp.cpp src/engine/Align.cpp src/engine/Guess.cpp src/engine/Suno.cpp src/engine/MidiFile.cpp)
target_compile_options(mbdsp PRIVATE -w)
set_target_properties(mbdsp PROPERTIES AUTOMOC OFF POSITION_INDEPENDENT_CODE ON)

qt_add_executable(musicbrew
    src/app/main.cpp
    src/app/AppController.cpp src/app/AppController.hpp src/app/ChordRow.cpp
    src/app/ImportFiles.cpp src/app/ConvertAudio.cpp src/app/ConvertAudio.hpp src/app/FileChooser.cpp src/app/FileChooser.hpp
    src/audio/MidiInput.cpp src/audio/MidiInput.hpp
    src/app/Dropbox.cpp src/app/Dropbox.hpp
    src/app/Updater.cpp src/app/Updater.hpp
    src/app/SunoInbox.cpp src/app/SunoInbox.hpp
    src/plugins/Lv2Host.cpp src/plugins/Lv2Host.hpp
    src/audio/PipeWireOutput.cpp src/audio/PipeWireOutput.hpp
    src/engine/AudioClip.cpp src/engine/AudioClip.hpp
    src/engine/DrumKit.cpp src/engine/DrumKit.hpp
    src/engine/Drummer.cpp src/engine/Drummer.hpp
    src/engine/Instrument.cpp src/engine/Instrument.hpp
    src/engine/Engine.hpp src/engine/Session.hpp src/engine/Chords.hpp)

set(MB_QML Main.qml Theme.qml Song.qml SideStrip.qml RoundButton.qml RecordButton.qml Knob.qml LevelMeter.qml Segment.qml
    TrackHeader.qml UpdateBar.qml AutoLine.qml AutoMenu.qml SoundMenu.qml ArpMenu.qml SmallToggle.qml RegionItem.qml ClipBar.qml InstrumentPanel.qml PianoRoll.qml DrumGrid.qml PillButton.qml DrummerEditor.qml SongMenu.qml PickList.qml ChordRow.qml ChordMenu.qml ChordPut.qml SettingsMenu.qml AboutScreen.qml MixerView.qml Fader.qml VuMeter.qml TapeReels.qml MiniKnob.qml DriveTube.qml EffectRack.qml PluginStrip.qml PluginSheet.qml SunoCard.qml ShareSheet.qml)
set(MB_QML_FILES "")
foreach(f ${MB_QML})
    set_source_files_properties(src/ui/${f} PROPERTIES QT_RESOURCE_ALIAS ${f})
    list(APPEND MB_QML_FILES src/ui/${f})
endforeach()
set_source_files_properties(src/ui/Theme.qml src/ui/Song.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

set(MB_FONTS RedHatDisplay-Regular.ttf RedHatDisplay-Bold.ttf ShareTechMono-Regular.ttf MusicBrewSymbols.ttf)
set(MB_FONT_FILES "")
foreach(f ${MB_FONTS})
    set_source_files_properties(resources/fonts/${f} PROPERTIES QT_RESOURCE_ALIAS fonts/${f})
    list(APPEND MB_FONT_FILES resources/fonts/${f})
endforeach()

set(MB_TEXTURES ash-left.png ash-right.png copper-left.png copper-right.png tweed.png grille.png grille-stripe.png grille-silver.png tolex.png)
foreach(f ${MB_TEXTURES})
    set_source_files_properties(resources/textures/${f} PROPERTIES QT_RESOURCE_ALIAS textures/${f})
    list(APPEND MB_FONT_FILES resources/textures/${f})
endforeach()

qt_add_qml_module(musicbrew
    URI MusicBrew
    VERSION 1.0
    RESOURCE_PREFIX /
    QML_FILES ${MB_QML_FILES}
    RESOURCES ${MB_FONT_FILES})

target_compile_definitions(musicbrew PRIVATE MB_VERSION="${PROJECT_VERSION}")
target_compile_definitions(musicbrew PRIVATE MB_DROPBOX_APP_KEY="${MB_DROPBOX_APP_KEY}")
target_link_libraries(musicbrew PRIVATE mbdsp Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network Qt6::DBus PkgConfig::PIPEWIRE PkgConfig::SNDFILE PkgConfig::SAMPLERATE PkgConfig::LILV PkgConfig::ALSA PkgConfig::X11 ${CMAKE_DL_LIBS})
target_compile_definitions(musicbrew PRIVATE MB_DEMO_DIR="${CMAKE_SOURCE_DIR}/resources/demo" MB_KITS_DIR="${CMAKE_SOURCE_DIR}/resources/kits" MB_DRUMMER_DIR="${CMAKE_SOURCE_DIR}/resources/drummer" MB_INSTRUMENTS_DIR="${CMAKE_SOURCE_DIR}/resources/instruments")

# Headless engine test (no Qt, no audio device).
add_executable(engine-test tests/engine_test.cpp src/engine/AudioClip.cpp src/engine/DrumKit.cpp src/engine/Drummer.cpp src/engine/Instrument.cpp)
target_compile_definitions(engine-test PRIVATE MB_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(engine-test PRIVATE mbdsp PkgConfig::SNDFILE PkgConfig::SAMPLERATE pthread)
enable_testing()
add_test(NAME engine COMMAND engine-test)

# The plugin host with a real LV2 instrument: a tiny test synth, built into build/lv2 where only this test looks.
add_library(mb-test-synth MODULE tests/lv2/test-synth.cpp)
set_target_properties(mb-test-synth PROPERTIES PREFIX "" OUTPUT_NAME test-synth AUTOMOC OFF LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lv2/mb-test-synth.lv2)
configure_file(tests/lv2/manifest.ttl ${CMAKE_BINARY_DIR}/lv2/mb-test-synth.lv2/manifest.ttl COPYONLY)
configure_file(tests/lv2/test-synth.ttl ${CMAKE_BINARY_DIR}/lv2/mb-test-synth.lv2/test-synth.ttl COPYONLY)
add_executable(lv2-test tests/lv2_test.cpp src/plugins/Lv2Host.cpp)
set_target_properties(lv2-test PROPERTIES AUTOMOC OFF)
add_dependencies(lv2-test mb-test-synth)
target_compile_definitions(lv2-test PRIVATE MB_TEST_LV2_DIR="${CMAKE_BINARY_DIR}/lv2")
target_link_libraries(lv2-test PRIVATE PkgConfig::LILV PkgConfig::X11 ${CMAKE_DL_LIBS})
add_test(NAME lv2 COMMAND lv2-test)

# Reading Suno's stem names and placing the stems (no Qt, no audio).
add_executable(suno-test tests/suno_test.cpp src/engine/Suno.cpp)
add_test(NAME suno COMMAND suno-test)

# Dropbox sync, driven from the command line against tests/mock_dropbox.py (see tests/dropbox_test.sh).
qt_add_executable(dropbox-test tests/dropbox_test.cpp src/app/Dropbox.cpp src/app/Dropbox.hpp)
set_target_properties(dropbox-test PROPERTIES AUTOMOC ON)
target_link_libraries(dropbox-test PRIVATE Qt6::Core Qt6::Gui Qt6::Network)
add_test(NAME dropbox COMMAND ${CMAKE_SOURCE_DIR}/tests/dropbox_test.sh ${CMAKE_BINARY_DIR})

# ---- Installing and packaging (see docs/RELEASING.md) ----
# "cmake --install" lays the program out the way Linux expects; "cpack" in the build folder wraps that into a .deb.
include(GNUInstallDirs)
install(TARGETS musicbrew RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY resources/kits resources/drummer resources/demo resources/instruments DESTINATION ${CMAKE_INSTALL_DATADIR}/musicbrew)
install(FILES packaging/musicbrew.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
foreach(size 16 24 32 48 64 128 256 512)
    install(FILES packaging/icons/musicbrew-${size}.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps RENAME musicbrew.png)
endforeach()
install(FILES packaging/icons/musicbrew.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES THIRD_PARTY.md packaging/copyright DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/musicbrew)

# Automatic updates (see docs/RELEASING.md): once packaging/updates holds the address updates are published at
# and the public half of the key they are signed with, the package tells Pop!_OS where to look for new versions.
# MB_POP_VERSION says which Pop!_OS this package is built for ("24.04"), as each has its own list.
set(MB_POP_VERSION "" CACHE STRING "The Pop!_OS version this package is built for")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/updates/url" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/updates/key.asc" AND MB_POP_VERSION)
    file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/updates/url" MB_UPDATES_URL LIMIT_COUNT 1)
    string(STRIP "${MB_UPDATES_URL}" MB_UPDATES_URL)
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/musicbrew.sources"
        "# Where Pop!_OS looks for new versions of MusicBrew. Delete this file to stop automatic updates.\n"
        "Types: deb\nURIs: ${MB_UPDATES_URL}\nSuites: ${MB_POP_VERSION}\nComponents: main\nArchitectures: amd64\n"
        "Signed-By: /usr/share/keyrings/musicbrew.asc\n")
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/musicbrew.sources" DESTINATION /etc/apt/sources.list.d)
    install(FILES packaging/updates/key.asc DESTINATION /usr/share/keyrings RENAME musicbrew.asc)
    message(STATUS "Automatic updates: ${MB_UPDATES_URL} (Pop!_OS ${MB_POP_VERSION})")
endif()

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME musicbrew)
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_CONTACT "Adin Walls")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "A recording studio that is fun to use")
set(CPACK_PACKAGE_DESCRIPTION "MusicBrew records and mixes songs: audio tracks, a Drummer, vocal tuning and harmonies, a guitar amp, and an analog-style mixer.")
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SECTION sound)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)      # works out the libraries it needs from the program itself
# What that cannot see: the pieces Qt loads while running, and PipeWire itself.
set(CPACK_DEBIAN_PACKAGE_DEPENDS "python3, qml6-module-qtquick, qml6-module-qtquick-window, qml6-module-qtquick-shapes, qml6-module-qtqml-workerscript, qt6-qpa-plugins, qt6-wayland, pipewire")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "ffmpeg")      # reads M4A and other kinds libsndfile does not
set(CPACK_STRIP_FILES ON)
include(CPack)
