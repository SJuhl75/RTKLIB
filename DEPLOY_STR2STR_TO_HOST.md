# Deploy: `str2str_static` vom Container auf den Host

Stand: 2026-11-29

## Architektur

```
┌─ LXC-Container "docker2" (Ubuntu 24.04, glibc 2.39) ──────────────┐
│  /opt/GitHub/RTKLIB            (= Host: /datastore22/GitHub/RTKLIB)│
│    ├─ Quellen, CMake, Skripte                                      │
│    ├─ Docker: ubuntu:22.04 (glibc 2.35) -> build-str2str           │
│    └─ bin/str2str_static  ──┐  (gemountet, sichtbar auf dem Host)  │
└─────────────────────────────┼─────────────────────────────────────┘
                              │  Bind-Mount (kein scp noetig)
┌─ Host "R720" (Ubuntu 22.04, glibc 2.35, systemd) ────────────────┐
│  /datastore22/GitHub/RTKLIB/bin/str2str_static                    │
│        │  Path-Unit (PathChanged) + Timer (1 min, Fallback)       │
│        ▼                                                          │
│  str2str-deploy.service (oneshot, root)                           │
│    → validiert, versioniert, current-Symlink, restart, 30-s-Log    │
│        ▼                                                          │
│  str2str.service (User stefan, SupplementaryGroups=dialout)       │
│    → /usr/local/lib/str2str/current/str2str ...                    │
└──────────────────────────────────────────────────────────────────┘
```

Warum Docker im Container? Der Container hat glibc 2.39, der Host 2.35.
Ein dort gelinktes Binary würde auf dem Host mit `GLIBC_2.38 not found`
scheitern. Der Build laeuft daher in `ubuntu:22.04` (glibc 2.35).

## Voraussetzungen

| Ort | Voraussetzung |
|---|---|
| Container | Docker-Daemon, `docker` in der eigenen Gruppe, Mount `/opt/GitHub` |
| Host | systemd, `stefan` als Dienst-User, `dialout` fuer `/dev/ttyACM*` |
| Gerät | `/dev/serial/by-id/usb-u-blox_*` (UBS), `crw-rw---- root dialout` |
| Host | `rc.local`-Eintrag fuer str2str entfernt (sonst Doppelstart) |

## Build (im Container)

```bash
cd /opt/GitHub/RTKLIB
./scripts/build-str2str.sh --static --jammy
```

Ablauf:
1. Beim ersten Lauf wird das Build-Image `rtklib-jammy-build:22.04`
   einmalig gebaut (~3 min, `deploy/Dockerfile.jammy-build`).
   Danach entfaellt die apt-Installation; ein Build dauert nur Sekunden.
2. CMake konfiguriert `build-jammy` und baut `bin/str2str_static`.
3. Das Ziel wird vorher entfernt, damit CMake sicher neu linkt.

Optionen: `--static` (statische librtklib), `--jammy` (Docker 22.04),
`JAMMY_IMAGE=...`, `DOCKER_DNS=<resolver>`, `JOBS=<n>`.
Ohne `--jammy` baut das Skript lokal (dann glibc des Containers!).

## Wo liegen was? (Host)

| Pfad | Inhalt |
|---|---|
| `/datastore22/GitHub/RTKLIB/bin/str2str_static` | **Drop-Datei**: was der Container baut (Container: `/opt/GitHub/RTKLIB/bin/…`) |
| `/usr/local/lib/str2str/<stamp>/str2str` | **Versionen**, unveraenderlich (`YYYYMMDD-HHMMSS`, UTC) |
| `/usr/local/lib/str2str/current` | Symlink auf die aktive Version |
| `/usr/local/lib/str2str/current.sha256` | SHA256 der zuletzt verarbeiteten Drop-Datei |
| `/usr/local/lib/str2str/.deploy.lock` | `flock`-Datei gegen parallele Deploys |
| `/usr/local/sbin/str2str-run.sh` | Wrapper (Parameter, Env, `exec`) |
| `/usr/local/sbin/str2str-deploy.sh` | Deploy-Logik |
| `/etc/systemd/system/str2str.service` | Dienst (User `stefan`, `dialout`) |
| `/etc/systemd/system/str2str-deploy.{service,path,timer}` | Deploy-Trigger |
| `/etc/rtklib/str2str.env` | Credentials (0640 `root:stefan`) |
| `/datastore22/GitHub/RTKLIB/logs/<stamp>_str2str.log` | **30-s-Log** nach jedem Deploy |
| `/datastore22/GitHub/RTKLIB/logs/str2str_*.trace` | Trace-Dateien (nur bei `-t`) |
| `journalctl -u str2str.service` | laufender Dienst |
| `journalctl -u str2str-deploy.service` | Deploy-Historie |

Alte Versionen: standardmaessig werden die letzten **5** behalten
(`KEEP=5` im Deploy-Skript). Manuell aufraeumen:

```bash
cd /usr/local/lib/str2str
ls -1dt 2026* | tail -n +6 | xargs -r rm -rf
```

## Deploy-Ablauf

1. Container baut `bin/str2str_static` (Drop-Datei aendert sich).
2. `str2str-deploy.path` (`PathChanged`) oder `str2str-deploy.timer`
   (jede Minute) startet `str2str-deploy.service`.
3. `str2str-deploy.sh`:
   - `flock` (kein paralleler Lauf)
   - Datei fehlt → „warte" und Ende (kein Fehler)
   - `sha256sum` gegen `current.sha256` → unveraendert: Ende
   - `file` = ELF und `<datei> -h` = 0, sonst Abbruch
   - `install` nach `/usr/local/lib/str2str/<stamp>/str2str`
   - `current`-Symlink atomar umschalten (`ln -sfn` + `mv -T`)
   - `systemctl restart str2str.service`
   - 30 s warten, `journalctl` nach `logs/<stamp>_str2str.log`
   - Fehler → Rollback auf vorherige Version; verworfener Hash wird
     gemerkt (keine Deploy-Schleife)
   - Aufraeumen auf `KEEP` Versionen

Der Dienst wird beim Deploy kurz neu gestartet (ca. 1 s Unterbrechung).

## Rollback

Automatisch: schlaegt der Restart fehl oder ist der Dienst nach 30 s nicht
aktiv, schaltet das Deploy-Skript auf die vorherige Version zurueck.

Manuell:

```bash
ls -1dt /usr/local/lib/str2str/2026*
sudo ln -sfn <alte-version> /usr/local/lib/str2str/.current.new
sudo mv -Tf /usr/local/lib/str2str/.current.new /usr/local/lib/str2str/current
sudo systemctl restart str2str.service
```

## Fehlersuche

| Symptom | Ursache | Loesung |
|---|---|---|
| `openserial: /dev//dev/…` | absoluter Pfad bei `serial://` | relativ zu `/dev` angeben (`serial/by-id/…`) |
| `address error ()` | leerer Host in `ntripc_c://user:pass@:5003` | `NTRIPC_HOST=localhost` setzen oder `NTRIPC_CRED=` leeren |
| `send error (111)` | Caster auf Port 5003 laeuft nicht | Caster starten oder Zweig deaktivieren |
| `stream server start error` | mind. ein Stream oeffnet nicht | Trace: `sudo -u stefan /usr/local/sbin/str2str-run.sh -t 3`, dann `logs/str2str_*.trace` |
| `start-limit-hit` | Dienst crasht in Schleife | Ursache beheben, `systemctl reset-failed str2str` |
| `NTRIPC_CRED fehlt` | Env nicht lesbar / CRLF | `0640 root:stefan`, `sed -i 's/\r$//' /etc/rtklib/str2str.env` |
| Binary startet auf Host nicht | glibc-Mismatch | mit `--jammy` bauen, `objdump -T … \| grep GLIBC_ \| tail -1` |
| Deploy sagt „unveraendert" | reproduzierbarer Build, gleicher Hash | korrekt; fuer Umschalt-Test Inhalt aendern |

Nuetzliche Befehle:

```bash
systemctl status str2str.service str2str-deploy.path str2str-deploy.timer
journalctl -u str2str.service -n 30 -l --no-pager
journalctl -u str2str-deploy --since "-30 min" --no-pager
readlink -f /usr/local/lib/str2str/current
ls -lt /datastore22/GitHub/RTKLIB/logs/ | head
ss -ltnp | grep -E ':5001|:5003'
ps -o args= -p "$(systemctl show -p MainPID --value str2str.service)"
```

## Sicherheit

- Credentials nur in `/etc/rtklib/str2str.env` (0640 `root:stefan`), nicht in
  Units oder im Repo.
- `ProtectProc=invisible` im Dienst verbirgt die Kommandozeile (mit den
  NTRIP-URLs) vor anderen lokalen Benutzern.
- `NoNewPrivileges=true`, `ProtectSystem=strict`, `ProtectHome=true`,
  `PrivateTmp=true` in der Unit.
- `tcpsvr://:5001` lauscht auf allen Interfaces – nicht ungeschuetzt ins
  Internet stellen.

## Checkliste Erstinstallation (Host)

```bash
# 1. Dateien/Units installieren
sudo /datastore22/GitHub/RTKLIB/deploy/install-str2str-deploy.sh

# 2. Credentials eintragen (NTRIPC_CRED/RTK2GO_CRED; leer = deaktiviert)
sudoedit /etc/rtklib/str2str.env

# 3. Erststart
sudo systemctl restart str2str.service
systemctl status str2str.service --no-pager --lines=5

# 4. Pruefen
ss -ltnp | grep ':5001'
journalctl -u str2str.service -n 10 -l --no-pager

# 5. rc.local-Eintrag fuer str2str entfernen (sonst Doppelstart)
```


