#!/bin/bash
# PV_SMOKE only. Never open a real album or load the desktop user's settings.
set -eu
ulimit -c 0
binary=$(realpath "${1:?expected a PV_SMOKE executable}")
profile=$(mktemp -d)
trap 'rm -rf -- "$profile"' EXIT
export HOME="$profile" PV_TEST_HOME="$profile" QT_QPA_PLATFORM=xcb
export XDG_CONFIG_HOME="$profile/.config" XDG_CACHE_HOME="$profile/.cache"
export XDG_DATA_HOME="$profile/.local/share"
mkdir "$profile/Album"
ffmpeg -nostdin -loglevel error -f lavfi -i smptebars=size=720x480 -frames:v 1 -f image2pipe -vcodec mjpeg - > "$profile/Album/01.jpg"
PV_EDITS=1 timeout 30 "$binary" "$profile/Album"
PV_ALBUMS=1 timeout 30 "$binary" "$profile/Album"
