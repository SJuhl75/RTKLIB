# str2str-Deployment (Host R720)

Die vollständige Beschreibung – Architektur, Build, Logs, Versionen, Rollback und
Fehlersuche – steht in **`../DEPLOY_STR2STR_TO_HOST.md`**.

Der Container (`docker2`) baut `bin/str2str_static` in das gemountete
`/datastore22/GitHub/RTKLIB`. Auf dem Host aktiviert systemd die neue Datei.

## Dateien

| Datei | Ziel auf dem Host | Zweck |
|---|---|---|
| `str2str-run.sh` | `/usr/local/sbin/` | startet `current/str2str` mit Parametern |
| `str2str-deploy.sh` | `/usr/local/sbin/` | validiert, versioniert, schaltet um, restartet, protokolliert |
| `str2str.service` | `/etc/systemd/system/` | der Dienst (User `stefan`, `SupplementaryGroups=dialout`) |
| `str2str-deploy.service` | `/etc/systemd/system/` | oneshot-Deploy |
| `str2str-deploy.path` | `/etc/systemd/system/` | Trigger auf `bin/str2str_static` |
| `str2str-deploy.timer` | `/etc/systemd/system/` | Fallback jede Minute (Hash-Abgleich) |
| `str2str.env.example` | `/etc/rtklib/str2str.env` (0600) | Credentials |
| `99-u-blox.rules` | optional `/etc/udev/rules.d/` | `dialout`-Zugriff erzwingen |

## Installation

```bash
# im Container bauen
cd /opt/GitHub/RTKLIB
./scripts/build-str2str.sh --static --jammy

# auf dem Host (Dateien liegen im Mount /datastore22/GitHub/RTKLIB/deploy)
sudo /datastore22/GitHub/RTKLIB/deploy/install-str2str-deploy.sh
sudoedit /etc/rtklib/str2str.env        # Credentials eintragen
sudo systemctl restart str2str.service
```

Der Installer startet `str2str.service` nur, wenn beide Credentials gesetzt sind.
Den alten Start aus `rc.local` entfernen, sonst läuft eine zweite Instanz.

## Ablauf eines Deploys

1. Build im Container → `bin/str2str_static` (mtime ändert sich)
2. `str2str-deploy.path` (oder der Timer) startet `str2str-deploy.service`
3. `str2str-deploy.sh`:
   - `sha256sum` gegen `current.sha256` → unverändert: Ende
   - `file` = ELF und `str2str_static -h` = 0, sonst Abbruch
   - `install` nach `/usr/local/lib/str2str/<UTC-stamp>/str2str`
   - `current`-Symlink atomar umschalten
   - `systemctl restart str2str.service`
   - 30 s warten, `journalctl` nach `/datastore22/GitHub/RTKLIB/logs/<stamp>_str2str.log`
   - bei Fehlschlag: Rollback auf die vorherige Version

## Rollback von Hand

```bash
ls /usr/local/lib/str2str/                 # Versionen
sudo ln -sfn <alte-version> /usr/local/lib/str2str/.current.new
sudo mv -Tf /usr/local/lib/str2str/.current.new /usr/local/lib/str2str/current
sudo systemctl restart str2str.service
```

## Prüfen

```bash
systemctl status str2str.service
journalctl -u str2str.service -n 50 --no-pager
ss -ltnp | grep -E ':5001|:5003'
ls -l /usr/local/lib/str2str/current
```

## Test ohne echten Dienst

```bash
mkdir -p /tmp/deploy-test/{state,logs}
DROP=/opt/GitHub/RTKLIB/bin/str2str_static \
STATEDIR=/tmp/deploy-test/state LOGDIR=/tmp/deploy-test/logs \
RESTART_CMD=true IS_ACTIVE_CMD=true JOURNAL_CMD=true SLEEP_SEC=0 \
/opt/GitHub/RTKLIB/deploy/str2str-deploy.sh
```

## Hinweise

- `PathChanged=` über den LXC-Bind-Mount funktioniert meist, aber nicht
  garantiert. Der Timer ist der Sicherheitsnetz; `flock` verhindert Doppelläufe.
- `ProtectProc=invisible` verbirgt die Credentials in der Kommandozeile vor
  anderen lokalen Benutzern.
- Der Dienst braucht `dialout` (Gerät `root:dialout 0660`). Prüfen mit
  `ls -l /dev/ttyACM1`; sonst `99-u-blox.rules` installieren.
