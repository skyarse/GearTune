#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
export PYTHONDONTWRITEBYTECODE=1

# actionlint 1.7.12 predates the ubuntu-26.04 runner.
SHELLCHECK_OPTS='--severity=warning' actionlint -ignore '^label "ubuntu-26\.04" is unknown\.'

runner=()
if command -v utaru-dev >/dev/null; then
    runner=(utaru-dev)
    export CMAKE_PREFIX_PATH="/utilities/devtools/sys/usr${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
fi

"${runner[@]}" cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DGEARTUNE_BUILD_GUI=ON -DGEARTUNE_BUILD_TESTS=ON
"${runner[@]}" cmake --build build --parallel 2
"${runner[@]}" ctest --test-dir build --output-on-failure --no-tests=error
"${runner[@]}" ./build/geartune --version
"${runner[@]}" ./build/geartune-probe --json | python3 -m json.tool >/dev/null
"${runner[@]}" ./build/geartune --probe --json | python3 -m json.tool >/dev/null
"${runner[@]}" python3 tests/test_cli.py build

desktop-file-validate packaging/io.github.skyarse.GearTune.desktop
appstreamcli validate --no-net packaging/io.github.skyarse.GearTune.metainfo.xml
python3 - <<'PY'
import json
from pathlib import Path
import re

en, ru = (json.loads(Path(f"locales/{lang}.json").read_text(encoding="utf-8"))
          for lang in ("en", "ru"))
if en.keys() != ru.keys():
    raise SystemExit(f"Locale mismatch: {sorted(en.keys() ^ ru.keys())}")
qml = Path("qml/Main.qml").read_text(encoding="utf-8")
for key in re.findall(r'\bt\("([^"]+)"\)', qml):
    if key not in en:
        raise SystemExit(f"Missing QML translation key: {key}")
PY
