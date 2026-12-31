#!/usr/bin/env bash
# Build, test, install and start one distribution package. Meant for a
# disposable container, as root: it installs the build requirements and the
# finished package. .github/workflows/packages.yml runs it; the same locally:
#   podman run --rm -v "$PWD":/src:ro -v "$PWD/build-packages":/out debian:13 \
#       bash /src/packaging/build-package.sh deb /out
# Usage: packaging/build-package.sh deb|rpm|arch|appimage OUTPUT_DIR

set -Eeuo pipefail

usage() { echo "Usage: build-package.sh deb|rpm|arch|appimage OUTPUT_DIR" >&2; exit 2; }
(($# == 2)) || usage
format=$1
[[ $format =~ ^(deb|rpm|arch|appimage)$ ]] || usage
if [[ ! -e /run/.containerenv && ! -e /.dockerenv && ${GITHUB_ACTIONS:-} != true ]]; then
    echo "build-package.sh: installs packages as root, run it in a container" >&2
    exit 1
fi

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
mkdir -p -- "$2"
out=$(cd -- "$2" && pwd)
work=$(mktemp -d)
. /etc/os-release
version=$(sed -n 's/^ *VERSION \([0-9][0-9.]*\)$/\1/p' "$root/CMakeLists.txt" | head -n1)
jobs=${JOBS:-$(nproc)}

# The installed or bundled programs start and report the packaged version.
smoke() {
    local program
    for program in "$@"; do
        QT_QPA_PLATFORM=offscreen "$program" --version | tee "$work/version"
        grep -qF "$version" "$work/version"
    done
}

# Build and test as a normal user: makepkg refuses root, and root can read
# the files that some tests make unreadable.
as_builder() {
    id builder >/dev/null 2>&1 || useradd --create-home builder
    chown -R builder "$work"
    runuser -u builder -- env HOME=/home/builder "$@"
}

apt_install() {
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -q
    apt-get install -qy --no-install-recommends "$@"
}

build_deb() {
    apt_install build-essential devscripts equivs
    "$root/packaging/make-source-tarball.sh" "$work"
    tar -xf "$work/aqtruncat-$version.tar.gz" -C "$work"
    cd "$work/aqtruncat-$version"
    cp -r packaging/debian debian
    apt-get build-dep -qy --no-install-recommends ./
    as_builder env DEB_BUILD_OPTIONS="parallel=$jobs" dpkg-buildpackage -us -uc -b
    local package
    package=$(find "$work" -maxdepth 1 -name 'aqtruncat_*.deb')
    apt-get install -qy --no-install-recommends "$package"
    smoke aqtruncat aqtruncatd
    # Debian and Ubuntu packages would otherwise have the same file name.
    cp "$package" "$out/aqtruncat_${version}_$ID${VERSION_ID}_$(dpkg --print-architecture).deb"
}

build_rpm() {
    dnf install -qy rpm-build dnf5-plugins tar gzip
    "$root/packaging/make-source-tarball.sh" "$work/SOURCES"
    local spec=$root/packaging/rpm/aqtruncat.spec
    dnf builddep -qy "$spec"
    cp "$spec" "$work/"
    spec=$work/aqtruncat.spec
    as_builder rpmbuild -bb --define "_topdir $work" --define "_smp_build_ncpus $jobs" "$spec"
    local package
    package=$(find "$work/RPMS" -name "aqtruncat-$version-*.rpm")
    dnf install -qy "$package"
    smoke aqtruncat aqtruncatd
    cp "$package" "$out/"
}

build_arch() {
    pacman -Syu --noconfirm --needed base-devel
    "$root/packaging/make-source-tarball.sh" "$work"
    cp "$root/packaging/arch/PKGBUILD" "$work/"
    # makepkg --syncdeps would need sudo.
    (
        . "$work/PKGBUILD"
        requirements=("${depends[@]}" "${makedepends[@]}" "${checkdepends[@]}")
        pacman -S --noconfirm --needed --asdeps "${requirements[@]%%[<>=]*}"
    )
    cd "$work"
    as_builder env MAKEFLAGS="-j$jobs" CMAKE_BUILD_PARALLEL_LEVEL="$jobs" makepkg
    local package
    package=$(find "$work" -maxdepth 1 -name "aqtruncat-$version-*.pkg.tar.*")
    pacman -U --noconfirm "$package"
    smoke aqtruncat aqtruncatd
    cp "$package" "$out/"
}

# Debian 13 is the base on purpose: the AppImage needs a C library at least
# as recent as the one it was built with.
build_appimage() {
    apt_install cmake ninja-build g++ qt6-base-dev qt6-wayland qt6-svg-plugins \
        libarchive-dev libgl-dev libglib2.0-bin fonts-dejavu-core \
        patchelf squashfs-tools curl ca-certificates
    cmake -S "$root" -B "$work/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=OFF
    cmake --build "$work/build" -j "$jobs"
    DESTDIR=$work/AppDir cmake --install "$work/build"
    local image=$out/AQTRunCat-$version-x86_64.AppImage
    "$root/packaging/appimage/bundle.sh" "$work/AppDir" "$image"
    # Containers have no FUSE: unpack instead of mounting.
    APPIMAGE_EXTRACT_AND_RUN=1 smoke "$image"
    smoke "$work/AppDir/usr/bin/aqtruncatd"
}

"build_$format"
ls -l "$out"
