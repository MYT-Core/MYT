#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 1 ]]; then
  echo "Usage: $0 <version> [source_dir] [depends_jobs] [build_jobs]"
  echo "Example: $0 v1.0.0-testnet.2 /home/max/projects/crypto/myt-base/myt"
  exit 1
fi

VERSION="$1"
SOURCE_DIR="${2:-$(pwd)}"
DEPENDS_JOBS="${3:-4}"
BUILD_JOBS="${4:-4}"

# The version ends up in file names that are deleted and recreated below, so only
# accept plain version strings such as v1.1.1-mainnet.
if [[ ! "${VERSION}" =~ ^v[0-9]+\.[0-9]+\.[0-9]+(-[A-Za-z0-9.]+)?$ ]]; then
  echo "Invalid version '${VERSION}' (expected e.g. v1.1.1-mainnet)"
  exit 1
fi
if [[ ! "${DEPENDS_JOBS}" =~ ^[0-9]+$ || ! "${BUILD_JOBS}" =~ ^[0-9]+$ ]]; then
  echo "Job counts must be numbers"
  exit 1
fi
SOURCE_DIR="$(cd "${SOURCE_DIR}" && pwd -P)"
if [[ ! -f "${SOURCE_DIR}/CMakeLists.txt" || ! -d "${SOURCE_DIR}/contrib/depends" ]]; then
  echo "Not a MYT source tree: ${SOURCE_DIR}"
  exit 1
fi

HOST="x86_64-w64-mingw32"
DEPENDS_DIR="${SOURCE_DIR}/contrib/depends"
BUILD_DIR="${SOURCE_DIR}/build-win64-release"
OUTPUT_DIR="${SOURCE_DIR}/release-win"
ARTIFACT_ROOT="${OUTPUT_DIR}/myt-${VERSION}-win64"
BIN_DIR="${ARTIFACT_ROOT}/bin"

ZIP_PATH="${OUTPUT_DIR}/myt-${VERSION}-win64.zip"

# Always package from a fresh staging folder into a new zip, so files from an earlier
# build of the same version can never end up in the release.
rm -rf "${ARTIFACT_ROOT}"
rm -f "${ZIP_PATH}"
mkdir -p "${OUTPUT_DIR}" "${BIN_DIR}"

cd "${DEPENDS_DIR}"
chmod +x config.guess config.sub
make HOST="${HOST}" -j"${DEPENDS_JOBS}"

cd "${SOURCE_DIR}"
cmake -S . -B "${BUILD_DIR}" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="${DEPENDS_DIR}/${HOST}/share/toolchain.cmake"

cmake --build "${BUILD_DIR}" --target daemon simplewallet wallet_rpc_server -j"${BUILD_JOBS}"

for f in mytd.exe myt-wallet-cli.exe myt-wallet-rpc.exe; do
  if [[ ! -f "${BUILD_DIR}/bin/${f}" ]]; then
    echo "Missing expected binary: ${BUILD_DIR}/bin/${f}"
    exit 1
  fi
done

cp "${BUILD_DIR}/bin/mytd.exe" "${BIN_DIR}/"
cp "${BUILD_DIR}/bin/myt-wallet-cli.exe" "${BIN_DIR}/"
cp "${BUILD_DIR}/bin/myt-wallet-rpc.exe" "${BIN_DIR}/"

LAUNCHER_EXE="${SOURCE_DIR}/scripts/windows/MYTLauncherExe/publish/MYTLauncher.exe"
if [[ ! -f "${LAUNCHER_EXE}" ]]; then
  echo "Missing launcher: ${LAUNCHER_EXE}"
  echo "Build it first with scripts/windows/MYTLauncherExe/build_launcher.bat (.NET 10)."
  exit 1
fi
# The launcher must be newer than every one of its source files (Program.cs, MainForm.cs,
# the project file and anything else outside the build output folders).
LAUNCHER_SRC="${SOURCE_DIR}/scripts/windows/MYTLauncherExe"
STALE_SOURCES="$(find "${LAUNCHER_SRC}" -type f -newer "${LAUNCHER_EXE}" \
  -not -path "${LAUNCHER_SRC}/publish/*" -not -path "${LAUNCHER_SRC}/bin/*" -not -path "${LAUNCHER_SRC}/obj/*")"
if [[ -n "${STALE_SOURCES}" ]]; then
  echo "Launcher is older than these source files; rebuild it before packaging:"
  echo "${STALE_SOURCES}"
  exit 1
fi
cp "${LAUNCHER_EXE}" "${BIN_DIR}/MYTLauncher.exe"
echo "Included launcher: ${LAUNCHER_EXE} ($(sha256sum "${LAUNCHER_EXE}" | cut -d' ' -f1))"

cat > "${ARTIFACT_ROOT}/README.txt" <<README
MYT ${VERSION} Windows x64 release artifacts.

Binaries:
- mytd.exe
- myt-wallet-cli.exe
- myt-wallet-rpc.exe
- MYTLauncher.exe

Verify integrity using SHA256SUMS.txt and signature file.
README

# zip -r adds to an existing archive, so make sure there is none.
rm -f "${ZIP_PATH}"
(
  cd "${OUTPUT_DIR}"
  zip -r "myt-${VERSION}-win64.zip" "myt-${VERSION}-win64" >/dev/null
)

echo "Windows release artifacts created in: ${OUTPUT_DIR}"
echo "Zip: ${ZIP_PATH} ($(sha256sum "${ZIP_PATH}" | cut -d' ' -f1))"
