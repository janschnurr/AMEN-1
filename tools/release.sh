#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# AMEN-1: one command for a release. Builds the release package (build/amen1-VERSION.fwsc), runs
# every host test against it, builds the browser emulator and the GitHub Pages site (build/pages).
# Publishing is a separate, deliberate step: tools/publish_pages.sh VERSION (pushes gh-pages), and
# a git tag amen1-VERSION (X0X's own v1.0.1.. tags are in this repo too).
#   tools/release.sh 0.0.1
# Environment (see docs/DEV.md): JIELI_TOOLCHAIN, AC79_SDK, PYTHON (with Pillow), Emscripten on
# PATH (or ~/emsdk), and the test references next to the repository.
set -e
cd "$(dirname "$0")/.."
V="${1:?usage: tools/release.sh VERSION   (0.MILESTONE.PATCH, e.g. 0.0.1)}"
printf %s "$V" | grep -Eq '^[0-9]+\.[0-9]+\.[0-9]+$' || { echo "release.sh: VERSION must be X.Y.Z"; exit 1; }
if [ -z "${PYTHON:-}" ] && [ -x "$HOME/.venvs/amen1/bin/python" ]; then
    PATH="$HOME/.venvs/amen1/bin:$PATH"
    export PATH
fi
if ! command -v emcc >/dev/null 2>&1 && [ -x "$HOME/emsdk/upstream/emscripten/emcc" ]; then
    PATH="$HOME/emsdk/upstream/emscripten:$PATH"   # (emsdk_env.sh wants bash; emcc alone is enough)
    export PATH
fi
command -v emcc >/dev/null 2>&1 || { echo "release.sh: no Emscripten (emcc): see docs/DEV.md"; exit 1; }

echo "== 1/4 firmware $V"
./build.sh --release "$V"
PKG="build/amen1-$V.fwsc"
[ -f "$PKG" ] || { echo "release.sh: no $PKG"; exit 1; }
cp "$PKG" build/x0x.fwsc                  # the update-path tests read build/x0x.fwsc

echo "== 2/4 tests"
tests/run_tests.sh

echo "== 3/4 browser emulator"
X0X_VERSION="$V" sh web/emu/build.sh

echo "== 4/4 site"
python3 tools/make_pages.py "$PKG" "$V" build/pages
( cd build && sha256sum "amen1-$V.fwsc" > "amen1-$V.fwsc.sha256" )
echo
echo "release $V ready:"
echo "  package  $PKG  ($(wc -c < "$PKG") B)"
echo "  sha256   build/amen1-$V.fwsc.sha256"
echo "  site     build/pages  (try: cd build/pages && python3 -m http.server 8000)"
echo "next: git tag amen1-$V && git push origin amen1-$V; tools/publish_pages.sh $V"
