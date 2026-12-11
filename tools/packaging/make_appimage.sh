#!/bin/bash
# Makes MusicBrew's AppImage: one file that runs on Linux systems a .deb does not install on (Bazzite and other
# Fedora-based systems, the Steam Deck, the Ayaneo). It carries Qt and everything else MusicBrew needs except
# PipeWire, which it takes from the system so that it matches the sound server that is running.
# usage: tools/packaging/make_appimage.sh <build folder> <version>     (run on the oldest system to support: Ubuntu 24.04)
set -e
BUILD=$(realpath "${1:-build}"); VERSION=${2:-0.0.0}; SRC=$(realpath "$(dirname "$0")/../..")
WORK="$BUILD/appimage"; rm -rf "$WORK"; mkdir -p "$WORK"; cd "$WORK"
DESTDIR="$WORK/AppDir" cmake --install "$BUILD" --prefix /usr > /dev/null
for tool in linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage \
            linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage; do
    curl -sSfL -o "$(basename $tool)" "https://github.com/$tool"; chmod +x "$(basename $tool)"
done
export APPIMAGE_EXTRACT_AND_RUN=1      # build machines have no FUSE
export QMAKE=$(command -v qmake6) QML_SOURCES_PATHS="$SRC/src/ui" LINUXDEPLOY_OUTPUT_VERSION="$VERSION"
export EXTRA_PLATFORM_PLUGINS="libqwayland-egl.so;libqwayland-generic.so;libqoffscreen.so" EXTRA_QT_MODULES="waylandcompositor"
./linuxdeploy-x86_64.AppImage --appdir AppDir --plugin qt --exclude-library "libpipewire*" --exclude-library "libjack*" --output appimage > linuxdeploy.log 2>&1 \
    || { tail -40 linuxdeploy.log; exit 1; }
mv MusicBrew-*.AppImage "$BUILD/MusicBrew-$VERSION-x86_64.AppImage"
echo "$BUILD/MusicBrew-$VERSION-x86_64.AppImage"
