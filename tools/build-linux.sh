#!/bin/bash
# Baut die Linux-Pakete (Standalone-App, VST3-Plugin und optional .deb auf Debian/Ubuntu)
# und legt sie zusammen mit SHA256-Prüfsummen in dist/linux ab.
#
#   ./tools/build-linux.sh
set -euo pipefail
cd "$(dirname "$0")/.."

[ "$(uname -s)" = Linux ] || { echo "Dieses Skript baut nur unter Linux." >&2; exit 1; }

VERSION="$(sed -n 's/^ *packageVersion = "\(.*\)"$/\1/p' build.gradle.kts | head -n 1)"
[ -n "$VERSION" ] || { echo "Version nicht in build.gradle.kts gefunden." >&2; exit 1; }
ARCH="$(dpkg --print-architecture 2>/dev/null || uname -m)"
OUT_DIR="dist/linux"

echo "==> VST3-Plugin bauen & C++-Tests ausführen..."
cmake -S vst3 -B build-vst3 -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-vst3
./build-vst3/looper_engine_test

echo "==> Gradle-Tests und Standalone-App bauen..."
./gradlew test createDistributable

APP_DIR="build/compose/binaries/main/app"
[ -s "$APP_DIR/NicheLooper/bin/NicheLooper" ] || {
  echo "Build-Artefakt fehlt: $APP_DIR/NicheLooper/bin/NicheLooper" >&2
  exit 1
}

mkdir -p "$OUT_DIR"
rm -f "$OUT_DIR"/*

if command -v dpkg-deb >/dev/null 2>&1; then
  echo "==> DEB-Paket bauen..."
  ./gradlew packageDeb
  DEB="$(ls build/compose/binaries/main/deb/*.deb 2>/dev/null | head -n 1)"
  [ -s "$DEB" ] || { echo "DEB-Artefakt fehlt" >&2; exit 1; }
  cp "$DEB" "$OUT_DIR/NicheLooper_${VERSION}_linux-${ARCH}.deb"
else
  echo "==> Hinweis: dpkg-deb nicht gefunden — .deb übersprungen (nur .tar.gz + VST3)."
fi

tar -C "$APP_DIR" -czf "$OUT_DIR/NicheLooper_${VERSION}_linux-${ARCH}.tar.gz" NicheLooper
tar -C "build-vst3" -czf "$OUT_DIR/NicheLooper_${VERSION}_linux-${ARCH}_vst3.tar.gz" NicheLooper.vst3

(
  cd "$OUT_DIR"
  shopt -s nullglob
  files=( *.deb *.tar.gz )
  sha256sum "${files[@]}" > SHA256SUMS.txt
)

echo "==> Fertig:"
ls -la "$OUT_DIR"
