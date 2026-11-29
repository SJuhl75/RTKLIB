#!/bin/bash
# Deployt bin/str2str_static nach /usr/local/lib/str2str/<stamp>/,
# schaltet den current-Symlink atomar um und startet str2str.service neu.
#
# Testbar ohne systemd/echten Dienst:
#   DROP=/tmp/x/str2str_static STATEDIR=/tmp/state LOGDIR=/tmp/logs \
#   RESTART_CMD=true IS_ACTIVE_CMD=true JOURNAL_CMD=true SLEEP_SEC=0 \
#   ./str2str-deploy.sh
set -euo pipefail

DROP="${DROP:-/datastore22/GitHub/RTKLIB/bin/str2str_static}"
STATEDIR="${STATEDIR:-/usr/local/lib/str2str}"
LOGDIR="${LOGDIR:-/datastore22/GitHub/RTKLIB/logs}"
SERVICE="${SERVICE:-str2str.service}"
RESTART_CMD="${RESTART_CMD:-systemctl restart $SERVICE}"
IS_ACTIVE_CMD="${IS_ACTIVE_CMD:-systemctl is-active --quiet $SERVICE}"
JOURNAL_CMD="${JOURNAL_CMD:-journalctl -u $SERVICE --no-pager}"
SLEEP_SEC="${SLEEP_SEC:-30}"
STAMP="$(date -u +%Y%m%d-%H%M%S)"

log() { echo "[$(date -u +%FT%TZ)] $*"; }
die() { log "FEHLER: $*" >&2; exit 1; }

# --- Sperre gegen parallele Laeufe (Path + Timer koennen gleichzeitig feuern)
mkdir -p "$STATEDIR"
exec 9>"${LOCKFILE:-$STATEDIR/.deploy.lock}"
if ! flock -n 9; then
    log "Deploy laeuft bereits, uebersprungen"
    exit 0
fi

# Datei kann kurzzeitig fehlen (z. B. waehrend eines Builds) - kein Fehler.
if [ ! -f "$DROP" ]; then
    log "Drop-Datei fehlt ($DROP), warte auf naechsten Lauf"
    exit 0
fi

new_sha="$(sha256sum "$DROP" | awk '{print $1}')"
if [ -f "$STATEDIR/current.sha256" ] &&
   [ "$(cat "$STATEDIR/current.sha256")" = "$new_sha" ]; then
    log "unveraendert ($new_sha), nichts zu tun"
    exit 0
fi

# Validieren, bevor irgendetwas ersetzt wird. Waehrend eines Builds kann die
# Datei kurz fehlen oder unvollstaendig sein -> kein Fehler, naechster Lauf.
valid=0
for _ in 1 2 3; do
    if file "$DROP" | grep -q 'ELF' && timeout 10 "$DROP" -h >/dev/null 2>&1; then
        valid=1
        break
    fi
    sleep 1
done
if [ "$valid" != 1 ]; then
    log "Datei unvollstaendig/ungueltig (Build laeuft?), warte auf naechsten Lauf"
    exit 0
fi

mkdir -p "$STATEDIR/$STAMP" "$LOGDIR"
install -m 0755 "$DROP" "$STATEDIR/$STAMP/str2str"
log "neue Version abgelegt: $STATEDIR/$STAMP/str2str"

prev=""
if [ -L "$STATEDIR/current" ]; then
    prev="$(readlink -f "$STATEDIR/current")"
fi

switch_to() {
    ln -sfn "$1" "$STATEDIR/.current.new"
    mv -Tf "$STATEDIR/.current.new" "$STATEDIR/current"
}

rollback() {
    # Verworfene Version als "gesehen" markieren: sonst deployt der Timer
    # dieselbe kaputte Datei jede Minute erneut (Restart-/Rollback-Schleife).
    echo "$new_sha" > "$STATEDIR/current.sha256"
    if [ -n "$prev" ] && [ -d "$prev" ]; then
        log "Rollback auf $(basename "$prev")"
        switch_to "$(basename "$prev")"
        eval "$RESTART_CMD" || true
    else
        log "kein Rollback-Ziel vorhanden"
    fi
}

switch_to "$STAMP"
echo "$new_sha" > "$STATEDIR/current.sha256"

log "aktiviere $STAMP (vorher: ${prev:-keine}); restart $SERVICE"
if ! eval "$RESTART_CMD"; then
    log "Restart fehlgeschlagen"
    rollback
    exit 1
fi

sleep "$SLEEP_SEC"

if ! eval "$IS_ACTIVE_CMD"; then
    log "Dienst nach ${SLEEP_SEC}s nicht aktiv"
    rollback
    exit 1
fi

REPORT="$LOGDIR/${STAMP}_str2str.log"
{
    echo "# $SERVICE Start-Kontrolle, Version $STAMP, $(date -u +%FT%TZ)"
    eval "$JOURNAL_CMD" --since "@$(( $(date +%s) - SLEEP_SEC - 5 ))" 2>/dev/null || true
} > "$REPORT"

log "OK: $STAMP laeuft; Log: $REPORT"

# Alte Versionen aufraeumen (die letzten KEEP behalten, current nie loeschen)
KEEP="${KEEP:-5}"
current_target="$(readlink -f "$STATEDIR/current" 2>/dev/null || true)"
mapfile -t versions < <(ls -1dt "$STATEDIR"/[0-9]* 2>/dev/null || true)
for d in "${versions[@]:$KEEP}"; do
    [ "$d" = "$current_target" ] && continue
    log "entferne alte Version $(basename "$d")"
    rm -rf "$d"
done
