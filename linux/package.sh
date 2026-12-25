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
cat > "$stage/DEBIAN/control" <<EOF
Package: photovisio
Version: 0.7.1
Architecture: $arch
Section: graphics
Priority: optional
Maintainer: Metathesus <Metathesus@users.noreply.github.com>
Depends: rclone (>= 1.60), fuse3, python3, libimage-exiftool-perl, libc6 (>= 2.35), libstdc++6 (>= 11), libqt6printsupport6 (>= 6.2), libqt6widgets6 (>= 6.2), libqt6gui6 (>= 6.2), libqt6core6 (>= 6.2), libqt6concurrent6 (>= 6.2), libmpv2 | libmpv1, qt6-qpa-plugins, libqt6openglwidgets6 (>= 6.2), libqt6opengl6 (>= 6.2)
Recommends: qt6-image-formats-plugins, qt6-wayland
Description: Photovisio photo and video browser (Linux preview)
EOF
dpkg-deb --build --root-owner-group "$stage" "dist/Photovisio-Linux-0.7.1-$arch.deb"
tar --exclude='__pycache__' --exclude='*.pyc' --owner=0 --group=0 -czf dist/Photovisio-Linux-0.7.1-source.tar.gz linux docs/branding/photovisio.png LICENSE AUTHORS.md THIRD-PARTY-NOTICES.md
