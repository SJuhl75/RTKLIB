#!/bin/bash
# Installiert Units und Skripte fuer den str2str-Betrieb auf dem Host.
# Als root ausfuehren (z. B. sudo ./install-str2str-deploy.sh).
set -euo pipefail

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
[ "$(id -u)" = 0 ] || { echo "FEHLER: als root ausfuehren" >&2; exit 1; }

echo "==> Skripte nach /usr/local/sbin"
install -m 0755 "$SRC/str2str-run.sh"    /usr/local/sbin/str2str-run.sh
install -m 0755 "$SRC/str2str-deploy.sh" /usr/local/sbin/str2str-deploy.sh

echo "==> Units nach /etc/systemd/system"
for u in str2str.service str2str-deploy.service str2str-deploy.path str2str-deploy.timer; do
    install -m 0644 "$SRC/$u" "/etc/systemd/system/$u"
done

echo "==> Konfiguration /etc/rtklib/str2str.env"
install -d -m 0755 /etc/rtklib
if [ ! -f /etc/rtklib/str2str.env ]; then
    install -m 0600 "$SRC/str2str.env.example" /etc/rtklib/str2str.env
    echo "    angelegt - BITTE Credentials eintragen!"
else
    echo "    existiert bereits, unveraendert"
fi
# Windows-Zeilenenden entfernen (sonst passen die Variablennamen nicht)
sed -i 's/\r$//' /etc/rtklib/str2str.env
# Dienst laeuft als stefan: Datei fuer ihn lesbar machen (sonst nur systemd als root)
chown root:stefan /etc/rtklib/str2str.env
chmod 0640 /etc/rtklib/str2str.env

echo "==> Verzeichnisse"
install -d -m 0755 /usr/local/lib/str2str
install -d -m 0755 /datastore22/GitHub/RTKLIB/logs

systemctl daemon-reload
systemctl enable --now str2str-deploy.path str2str-deploy.timer

if grep -qE '^NTRIPC_CRED=.+:' /etc/rtklib/str2str.env &&
   grep -qE '^RTK2GO_CRED=.+:' /etc/rtklib/str2str.env; then
    systemctl enable --now str2str.service
    echo "==> str2str.service gestartet"
else
    echo "==> str2str.service NICHT gestartet: Credentials in /etc/rtklib/str2str.env fehlen"
fi

echo
echo "Status:"
systemctl --no-pager --lines=0 status str2str.service 2>/dev/null || true
systemctl list-timers --no-pager str2str-deploy.timer 2>/dev/null || true
echo
echo "Hinweis: rc.local-Eintrag fuer str2str entfernen, sonst Doppelstart."
