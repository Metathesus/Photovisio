#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
cmake -S linux -B build/linux -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build/linux -j2
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
DESTDIR="$stage" cmake --install build/linux --strip
mkdir -p "$stage/DEBIAN" dist
install -d -m 1777 "$stage/mnt/photovisio"
arch=$(dpkg --print-architecture)
version=$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' build/linux/CMakeCache.txt)
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "Invalid project version" >&2; exit 1; }
name="Photovisio-Linux-$version"
cat > "$stage/DEBIAN/control" <<EOF
Package: photovisio
Version: $version
Architecture: $arch
Section: graphics
Priority: optional
Maintainer: Metathesus <Metathesus@users.noreply.github.com>
Depends: rclone (>= 1.60), fuse3, python3, libimage-exiftool-perl, libc6 (>= 2.35), libstdc++6 (>= 11), libqt6printsupport6 (>= 6.2), libqt6widgets6 (>= 6.2), libqt6gui6 (>= 6.2), libqt6core6 (>= 6.2), libqt6concurrent6 (>= 6.2), libmpv2 | libmpv1, qt6-qpa-plugins, libqt6openglwidgets6 (>= 6.2), libqt6opengl6 (>= 6.2)
Recommends: qt6-image-formats-plugins, qt6-wayland
Description: Photovisio photo and video browser (Linux preview)
EOF
dpkg-deb --build --root-owner-group "$stage" "dist/$name-$arch.deb"
tar --owner=0 --group=0 -czf "dist/$name-source.tar.gz" \
    linux/{CMakeLists.txt,*.cpp,*.h,*.inc,*.py,*.sh,*.desktop,README.md} \
    common/*.h common/*.cpp Sources/CMpv/include/mpv/*.h \
    docs/branding/photovisio.png LICENSE AUTHORS.md THIRD-PARTY-NOTICES.md
(cd dist && sha256sum "$name-$arch.deb" "$name-source.tar.gz" > "$name-$arch.sha256")
