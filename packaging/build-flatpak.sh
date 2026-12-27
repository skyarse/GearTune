#!/usr/bin/env bash
set -euo pipefail

project_dir=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
app=io.github.skyarse.GearTune
runtime=org.kde.Platform
sdk=org.kde.Sdk
runtime_version=6.11
channel=${GEARTUNE_CHANNEL:-dev}
version=${GEARTUNE_VERSION:-$(sed -n 's/^project(GearTune VERSION \([0-9.]*\).*/\1/p' "$project_dir/CMakeLists.txt")}
output=${1:-}
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT HUP INT TERM

if [[ -z "$output" ]]; then
    if [[ "$channel" == stable ]]; then
        output="$project_dir/GearTune-${version}-x86_64.flatpak"
    else
        output="$project_dir/GearTune-${version}-${channel}-x86_64.flatpak"
    fi
fi

test "$(uname -m)" = x86_64
case "$channel" in
    dev|stable) ;;
    *) exit 2 ;;
esac

desktop-file-validate "$project_dir/packaging/$app.desktop"
appstreamcli validate --no-net "$project_dir/packaging/$app.metainfo.xml"

src_stage="$build/src"
mkdir -p "$src_stage"
for item in CMakeLists.txt LICENSE resources.qrc src qml locales packaging tests; do
    cp -a "$project_dir/$item" "$src_stage/$item"
done

python3 - "$build/manifest.json" "$app" "$runtime" "$sdk" "$runtime_version" "$src_stage" <<'PY'
import json, pathlib, sys
manifest_path, app, runtime, sdk, runtime_version, src_stage = sys.argv[1:]
manifest = {
    "app-id": app,
    "runtime": runtime,
    "runtime-version": runtime_version,
    "sdk": sdk,
    "command": "geartune",
    "separate-locales": False,
    "finish-args": [
        "--socket=wayland",
        "--socket=fallback-x11",
        "--share=ipc",
        "--device=all",
        "--filesystem=xdg-config/kdeglobals:ro",
        "--filesystem=xdg-config/plasmarc:ro",
        "--talk-name=org.freedesktop.portal.Desktop",
    ],
    "build-options": {
        "no-debuginfo": True,
    },
    "modules": [
        {
            "name": "geartune",
            "buildsystem": "cmake-ninja",
            "config-opts": [
                "-DCMAKE_BUILD_TYPE=Release",
                "-DGEARTUNE_BUILD_GUI=ON",
                "-DGEARTUNE_BUILD_TESTS=OFF",
            ],
            "sources": [
                {
                    "type": "dir",
                    "path": src_stage,
                }
            ],
        }
    ],
}
pathlib.Path(manifest_path).write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
PY

flatpak --user remote-add --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo
flatpak --user install -y --no-related --no-deps flathub \
    "$runtime//$runtime_version" \
    "$sdk//$runtime_version"

flatpak-builder --user --force-clean --disable-rofiles-fuse \
    --state-dir="$build/state" \
    --repo="$build/repo" \
    --default-branch="$channel" \
    "$build/app" \
    "$build/manifest.json"

flatpak build-bundle --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo \
    "$build/repo" "$output" "$app" "$channel"
