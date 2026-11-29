#!/usr/bin/env bash
# Baut str2str (optional selbstenthalten) fuer den lokalen Betrieb.
#
#   ./scripts/build-str2str.sh                  # dynamisch, Host-Toolchain
#   ./scripts/build-str2str.sh --static         # statische librtklib, Host-Toolchain
#   ./scripts/build-str2str.sh --static --jammy # im ubuntu:22.04-Container (glibc 2.35)
#   ./scripts/build-str2str.sh --rtkrcv         # rtkrcv_static, lokal (Dev-Umgebung)
#
# Optionen:
#   --static   baut str2str_static (BUILD_STATIC_STR2STR=ON)
#   --rtkrcv   baut rtkrcv_static (BUILD_STATIC_RTKRCV=ON), impliziert --static
#   --jammy    baut in Docker ubuntu:22.04 (fuer Hosts mit aelterer glibc)
#   -h|--help  diese Hilfe
#
# Umgebung: BUILD_DIR, JOBS, CMAKE, BLAS_LIBRARIES, LAPACK_LIBRARIES
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR_EXPLICIT="${BUILD_DIR:-}"
BUILD_DIR="${BUILD_DIR:-$ROOT/build-str2str}"
JOBS="${JOBS:-$(nproc)}"
STATIC=0
RTKRCV=0
JAMMY=0

usage() {
    sed -n '2,17p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
}

for arg in "$@"; do
    case "$arg" in
        --static) STATIC=1 ;;
        --rtkrcv) RTKRCV=1; STATIC=1 ;;
        --jammy)  JAMMY=1; STATIC=1 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "FEHLER: unbekannte Option '$arg'" >&2; usage; exit 2 ;;
    esac
done

TARGET="str2str"
[ "$STATIC" = 1 ] && TARGET="str2str_static"
[ "$RTKRCV" = 1 ] && TARGET="rtkrcv_static"
RTKRCV_FLAG="OFF"
[ "$RTKRCV" = 1 ] && RTKRCV_FLAG="ON"

# rtkrcv_static wird nur in der Entwicklungsumgebung gebraucht -> lokal bauen.
if [ "$RTKRCV" = 1 ] && [ "$JAMMY" = 1 ]; then
    echo "Hinweis: --rtkrcv wird lokal gebaut, --jammy wird ignoriert" >&2
    JAMMY=0
fi

# Docker-Build bekommt ein eigenes Verzeichnis: der CMake-Cache enthaelt
# absolute Pfade (/src im Container vs. /opt/GitHub/... auf dem Host).
if [ "$JAMMY" = 1 ] && [ -z "$BUILD_DIR_EXPLICIT" ]; then
    BUILD_DIR="$ROOT/build-jammy"
fi

case "$BUILD_DIR" in
    "$ROOT"/*) REL_BUILD="${BUILD_DIR#"$ROOT"/}" ;;
    *) echo "FEHLER: BUILD_DIR muss unter $ROOT liegen" >&2; exit 2 ;;
esac

# Ziel entfernen: sonst haelt CMake ein vorhandenes (evtl. manipuliertes)
# Binary fuer aktuell und linkt nicht neu.
rm -f "$ROOT/bin/$TARGET"

# --- Variante 1: Build im ubuntu:22.04-Container (glibc 2.35) ----------------
if [ "$JAMMY" = 1 ]; then
    command -v docker >/dev/null 2>&1 || { echo "FEHLER: docker nicht gefunden" >&2; exit 1; }
    # Docker im LXC hat oft kein DNS; Gateway als Resolver + IPv4 erzwingen.
    DOCKER_DNS="${DOCKER_DNS:-$(ip route 2>/dev/null | awk '/^default/{print $3; exit}')}"
    DNS_ARG=""
    [ -n "$DOCKER_DNS" ] && DNS_ARG="--dns $DOCKER_DNS"
    IMAGE="${JAMMY_IMAGE:-rtklib-jammy-build:22.04}"
    HOST_UID="$(id -u)"
    HOST_GID="$(id -g)"

    if ! docker image inspect "$IMAGE" >/dev/null 2>&1; then
        echo "==> baue Build-Image $IMAGE (einmalig, ca. 3 min)"
        # `docker build` kennt kein --dns; im LXC liefert der Build-Container
        # keinen Resolver. Daher: Container mit --dns erzeugen, Setup laufen
        # lassen und als Image committen.
        SETUP="$ROOT/deploy/jammy-build-setup.sh"
        cid="$(docker create --dns "${DOCKER_DNS:-8.8.8.8}" \
               -v "$SETUP:/setup.sh:ro" ubuntu:22.04 bash /setup.sh)" || exit 1
        if ! docker start -a "$cid"; then
            docker rm -f "$cid" >/dev/null 2>&1 || true
            echo "FEHLER: Setup des Build-Images fehlgeschlagen" >&2
            exit 1
        fi
        docker commit "$cid" "$IMAGE" >/dev/null
        docker rm -f "$cid" >/dev/null 2>&1 || true
        echo "==> Image fertig: $IMAGE"
    fi

    echo "==> Docker $IMAGE, Ziel $TARGET, Build-Verzeichnis $REL_BUILD"
    docker run --rm $DNS_ARG -v "$ROOT:/src" -w /src "$IMAGE" bash -c "
        set -e
        cmake -S . -B '$REL_BUILD' -DCMAKE_BUILD_TYPE=Release -DBUILD_STATIC_STR2STR=ON -DBUILD_STATIC_RTKRCV='$RTKRCV_FLAG'
        cmake --build '$REL_BUILD' --target '$TARGET' -j\$(nproc)
        # Artefakte dem aufrufenden Benutzer ueberlassen (Container laeuft als root)
        chown -R $HOST_UID:$HOST_GID '/src/$REL_BUILD' '/src/bin/$TARGET' 2>/dev/null || true
        echo '--- ldd:'; ldd './bin/$TARGET'
        './bin/$TARGET' -h >/dev/null && echo '--- Hilfe: OK'
    "
    echo
    echo "fertig: $ROOT/bin/$TARGET"
    exit 0
fi

# --- Variante 2: lokaler Build ----------------------------------------------
CMAKE="${CMAKE:-}"
if [ -z "$CMAKE" ]; then
    for c in /usr/bin/cmake /usr/local/bin/cmake "$HOME/.venvs/cmake/bin/cmake"; do
        if [ -x "$c" ]; then CMAKE="$c"; break; fi
    done
fi
if [ -z "$CMAKE" ] && command -v cmake >/dev/null 2>&1; then
    CMAKE="$(command -v cmake)"
fi
[ -n "$CMAKE" ] || { echo "FEHLER: cmake nicht gefunden" >&2; exit 1; }

# json-c: System-Header oder lokaler Build in ~/.local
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

pick_lib() {
    local name="$1" p
    for p in /usr/lib/x86_64-linux-gnu/lib$name.so /usr/lib/aarch64-linux-gnu/lib$name.so /usr/lib/lib$name.so \
             /usr/lib/x86_64-linux-gnu/lib$name.so.3 /usr/lib/aarch64-linux-gnu/lib$name.so.3; do
        if [ -e "$p" ]; then echo "$p"; return; fi
    done
}
BLAS_LIB="${BLAS_LIBRARIES:-$(pick_lib blas)}"
LAPACK_LIB="${LAPACK_LIBRARIES:-$(pick_lib lapack)}"

export CPATH="${EXTRA_INCLUDE:+$EXTRA_INCLUDE:}${CPATH:-}"
export LIBRARY_PATH="${EXTRA_LIB:+$EXTRA_LIB:}${LIBRARY_PATH:-}"

STATIC_FLAG="OFF"
[ "$STATIC" = 1 ] && STATIC_FLAG="ON"

"$CMAKE" -S "$ROOT" -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_STATIC_STR2STR="$STATIC_FLAG" \
    -DBUILD_STATIC_RTKRCV="$RTKRCV_FLAG" \
    -DCMAKE_PREFIX_PATH="${EXTRA_LIB%/lib}" \
    -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON \
    -DCMAKE_INSTALL_RPATH="$ROOT/lib${EXTRA_LIB:+;$EXTRA_LIB}" \
    ${BLAS_LIB:+-DBLAS_LIBRARIES="$BLAS_LIB"} \
    ${LAPACK_LIB:+-DLAPACK_LIBRARIES="$LAPACK_LIB"}

"$CMAKE" --build "$BUILD_DIR" --target "$TARGET" -j"$JOBS"

echo
echo "fertig: $ROOT/bin/$TARGET"
ldd "$ROOT/bin/$TARGET" 2>/dev/null | grep -E 'rtklib|not found' || true
echo
if [ "$RTKRCV" = 1 ]; then
    echo "Beispiel (Konsole auf Port 5002, Optionen aus Datei):"
    echo "  $ROOT/bin/$TARGET -p 5002 -o rtkrcv.conf"
    echo "  (im Konsole-Fenster: 'start' startet den RTK-Server)"
else
    echo "Beispiel (M8T ueber USB, UBX-Rohdaten als TCP-Server):"
    echo "  $ROOT/bin/$TARGET -in serial://ttyACM0:115200:8:n:1:off#ubx \\"
    echo "                     -out tcpsvr://:2101"
fi
