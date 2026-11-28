#!/bin/bash
# Startet str2str aus der aktuell aktiven Version.
# Wird von str2str.service aufgerufen; Variablen kommen aus
# /etc/rtklib/str2str.env (oder aus der systemd-Environment).
# Zusaetzliche Argumente werden an str2str durchgereicht (z. B. "-t 3").
set -euo pipefail

ENVF="${STR2STR_ENV:-/etc/rtklib/str2str.env}"
if [ -r "$ENVF" ]; then
    set -a
    # CRLF-tolerant: Windows-Zeilenenden wuerden sonst den Variablennamen verfaelschen
    . <(sed 's/\r$//' "$ENVF")
    set +a
fi

BASE="${RTKLIB_BASE:-/datastore22/GitHub/RTKLIB}"
# RTKLIB praefixiert bei serial:// selbst "/dev/" - daher relativer Geraetepfad
DEV="${M8T_DEVICE:-serial/by-id/usb-u-blox_AG_-_www.u-blox.com_u-blox_GNSS_receiver-if00}"
DEV="${DEV#/dev/}"
BIN=/usr/local/lib/str2str/current/str2str

if [ ! -x "$BIN" ]; then
    echo "FEHLER: $BIN fehlt oder ist nicht ausfuehrbar - Deploy noetig" >&2
    exit 1
fi

# TCP-Server ist Pflicht; NTRIP-Ausgaenge nur, wenn Credentials gesetzt sind.
OUTS=(-out tcpsvr://:5001)
if [ -n "${NTRIPC_CRED:-}" ]; then
    OUTS+=(-out "ntripc_c://${NTRIPC_CRED}@${NTRIPC_HOST:-localhost}:5003/B35OD#rtcm3")
fi
if [ -n "${RTK2GO_CRED:-}" ]; then
    OUTS+=(-out "ntrips://${RTK2GO_CRED}@rtk2go.com:2101/B35OD#rtcm3")
fi

exec "$BIN" \
  -c "$BASE/data/cmd/ubx_m8t_5hz_usb.cmd" \
  -in "serial://${DEV}:115200:8:n:1:off#ubx" \
  "${OUTS[@]}" \
  -msg 1002,1005,1006,1013,1019,1032,1075,1033,1045,1046,1077,1097 \
  -opt -STD_SLIP=4 \
  "$@"


