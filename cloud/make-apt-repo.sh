#!/usr/bin/env bash
# Writes the signed lists Pop!_OS reads to find MusicBrew updates.
#
#   cloud/make-apt-repo.sh <tag> <key id> <package.deb>...
#
# Each package is named musicbrew_<version>_pop-os-<pop version>_amd64.deb, and each Pop!_OS version gets
# its own list (a package built for one will not install on the other). The lists go to cloud/public/apt;
# the packages are not copied: the list points at /apt/pool/<tag>/<file>, which the Worker passes on to
# the release on GitHub. Needs apt-ftparchive (apt-utils) and gpg with the signing key already imported.
set -euo pipefail
tag="$1"; key="$2"; shift 2
here="$(cd "$(dirname "$0")" && pwd)"
out="$here/public/apt"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
rm -rf "$out"; mkdir -p "$out"

for deb in "$@"; do
  file="$(basename "$deb")"
  pop="$(sed -n 's/^musicbrew_.*_pop-os-\([0-9.]*\)_amd64\.deb$/\1/p' <<< "$file")"
  [ -n "$pop" ] || { echo "Cannot tell which Pop!_OS version $file is for." >&2; exit 1; }
  mkdir -p "$work/$pop/pool/$tag" "$out/dists/$pop/main/binary-amd64"
  cp "$deb" "$work/$pop/pool/$tag/$file"
  (cd "$work/$pop" && apt-ftparchive packages pool) > "$out/dists/$pop/main/binary-amd64/Packages"
  gzip -9 -k -n "$out/dists/$pop/main/binary-amd64/Packages"
  (cd "$out/dists/$pop" && apt-ftparchive \
      -o APT::FTPArchive::Release::Origin=MusicBrew -o APT::FTPArchive::Release::Label=MusicBrew \
      -o APT::FTPArchive::Release::Suite="$pop" -o APT::FTPArchive::Release::Codename="$pop" \
      -o APT::FTPArchive::Release::Architectures=amd64 -o APT::FTPArchive::Release::Components=main \
      release . > "$work/Release-$pop")
  mv "$work/Release-$pop" "$out/dists/$pop/Release"
  gpg --batch --yes --local-user "$key" --clearsign --output "$out/dists/$pop/InRelease" "$out/dists/$pop/Release"
  gpg --batch --yes --local-user "$key" --armor --detach-sign --output "$out/dists/$pop/Release.gpg" "$out/dists/$pop/Release"
  echo "Pop!_OS $pop: $file"
done
gpg --batch --yes --armor --export "$key" > "$out/key.asc"
