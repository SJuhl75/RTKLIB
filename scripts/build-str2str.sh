#!/usr/bin/env bash
# Baut nur str2str + librtklib.so (ohne Qt) fuer den lokalen Betrieb.
#
#   ./scripts/build-str2str.sh
#   BUILD_DIR=/tmp/rtk-build JOBS=4 ./scripts/build-str2str.sh
#
# Benoetigt: gcc/make, cmake, json-c-Header (libjson-c-dev oder ~/.local),
#            BLAS/LAPACK (Dev-Paket oder Runtime-lib*.so.3), NeQuickJRC-Submodul.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build-str2str}"
JOBS="${JOBS:-$(nproc)}"

# --- cmake finden (System, venv oder ~/.venvs) -------------------------------
CMAKE="${CMAKE:-}"
if [ -z "$CMAKE" ]; then
    for c in "$HOME/.venvs/cmake/bin/cmake" /usr/bin/cmake /usr/local/bin/cmake; do
        if [ -x "$c" ]; then CMAKE="$c"; break; fi
    done
fi
if [ -z "$CMAKE" ] && command -v cmake >/dev/null 2>&1; then
    CMAKE="$(command -v cmake)"
fi
[ -n "$CMAKE" ] || { echo "FEHLER: cmake nicht gefunden" >&2; exit 1; }

# --- json-c-Header finden (System oder ~/.local) -----------------------------
EXTRA_INCLUDE=""
EXTRA_LIB=""
if [ ! -f /usr/include/json-c/json.h ]; then
    if [ -f "$HOME/.local/include/json-c/json.h" ]; then
        EXTRA_INCLUDE="$HOME/.local/include"
        EXTRA_LIB="$HOME/.local/lib"
    else
        echo "FEHLER: json-c-Header fehlt (libjson-c-dev installieren)" >&2
        exit 1
    fi
fi

# --- BLAS/LAPACK: Dev-Symlink bevorzugt, sonst Runtime-.so.3 -----------------
pick_lib() {
    local name="$1" p
    for p in /usr/lib/x86_64-linux-gnu/lib$name.so /usr/lib/aarch64-linux-gnu/lib$name.so /usr/lib/lib$name.so \
             /usr/lib/x86_64-linux-gnu/lib$name.so.3 /usr/lib/aarch64-linux-gnu/lib$name.so.3; do
        if [ -e "$p" ]; then echo "$p"; return; fi
    done
}
BLAS_LIB="${BLAS_LIBRARIES:-$(pick_lib blas)}"
LAPACK_LIB="${LAPACK_LIBRARIES:-$(pick_lib lapack)}"

# --- konfigurieren -----------------------------------------------------------
export CPATH="${EXTRA_INCLUDE:+$EXTRA_INCLUDE:}${CPATH:-}"
export LIBRARY_PATH="${EXTRA_LIB:+$EXTRA_LIB:}${LIBRARY_PATH:-}"

"$CMAKE" -S "$ROOT" -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="${EXTRA_LIB%/lib}" \
    -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON \
    -DCMAKE_INSTALL_RPATH="$ROOT/lib${EXTRA_LIB:+;$EXTRA_LIB}" \
    ${BLAS_LIB:+-DBLAS_LIBRARIES="$BLAS_LIB"} \
    ${LAPACK_LIB:+-DLAPACK_LIBRARIES="$LAPACK_LIB"}

# --- bauen -------------------------------------------------------------------
"$CMAKE" --build "$BUILD_DIR" --target str2str -j"$JOBS"

echo
echo "fertig: $ROOT/bin/str2str"
echo
echo "Beispiel (M8T ueber USB, UBX-Rohdaten als TCP-Server):"
echo "  $ROOT/bin/str2str -in serial://ttyACM0:115200:8:n:1:off#ubx \\"
echo "                    -out tcpsvr://:2101#ubx"
