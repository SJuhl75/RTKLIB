# TODO – RTKLIB precision fork

Stand: **2026-11-28**
Basis: `precision` @ `74a94e3f`, Upstream `rtklibexplorer/main` `3887538` vollständig enthalten.

## Erledigt

### 2026-11-28
- [x] Altbestände gesichtet, gesichert und aufgeräumt
      (Bundles in `/opt/GitHub/_sicherung`, ~1,5 GB freigegeben)
- [x] Upstream-Merge `rtklibexplorer/main` (264 Commits) → `b81f951b`
      - `precision` war an mehreren Stellen defekt: Platzhalter-Stubs in `rtksvr.c`,
        doppelte Deklarationen, fehlendes `#endif`, undeklariertes `stdpb`,
        `goto done` ohne Label in `rtkrcv.c` → repariert
      - `svr->nav.geph`-Allokation ist upstream vorhanden (NULL-Deref dort bereits gefixt)
- [x] `convbin`-SegFault behoben: `raw->nav.geph` fehlte in `init_raw()` → `8b47ff5a`
      (ASAN: 0 Fehler; 8 convbin-Tests wieder grün)
- [x] `str2str`-Only-Buildskript → `03062b65` (`scripts/build-str2str.sh`)
- [x] NeQuickJRC `unit_test` lauffähig, `ctest` **73/73** → `6cd4bc69`
- [x] SSRZ-Spezifikation v1.1.3 abgelegt (Geopp-Repo, `cf4c324`)
- [x] Upstream-PR `mgfernan/NeQuickJRC#1` geöffnet (2026-11-28), `mergeable: clean`
- [x] **`str2str_static`**: statische `librtklib` (`BUILD_STATIC_STR2STR`),
      Build via `scripts/build-str2str.sh --static --jammy` (Docker `ubuntu:22.04`);
      `bin/str2str_static` 1,2 MB, max. `GLIBC_2.34` → `a32f7941`
- [x] **Deploy-Setup** `deploy/`: `str2str.service` (User `stefan`,
      `SupplementaryGroups=dialout`, `ProtectProc=invisible`), Path-Unit + Timer,
      Deploy-Skript mit Hash-Check/Validierung/Rollback/30-s-Log, Installer, udev-Regel

### 2026-11-29
- [x] **UBX-Ausfall** (`rtkrcv`: `# of valid satellites 0`, `nav(0)`,
      `bytes in input buffer 32768,32768`, `sbs()` wächst dauerhaft)
      - Ursache 1: `decoderaw()` gab den dekodierten Anteil des Eingabepuffers
        nicht frei – `svr->nb[index]=0;` ging beim Merge `3c0c2e59` verloren.
        Der Puffer lief voll; danach wurden in **jedem** Server-Zyklus dieselben
        Bytes erneut dekodiert (Desync → `err` steigt, `obs/ion/sbs`-Zähler
        aufgebläht, Ephemeriden werden nie vollständig). Fix in `src/rtksvr.c`,
        Regressionstest `test/utest/t_ubx.c` (`ubx_test`).
      - Ursache 2: `decode_snav()` (RXM-SFRBX) übernahm jeden SBAS-Block
        ungeprüft als SBAS-Meldung. Im Referenzmitschnitt `data/ubx.bin` tragen
        3 von 6 Blöcken keine gültige SBAS-Präambel (0x53). Jetzt wird die
        Präambel geprüft, ungültige Blöcke werden verworfen.
      - Verifikation mit 90-s-Mitschnitt `data/ubx_90.bin` (R720, `str2str -c`):
        `nb=0 obs=89 nav=16 gnav=5 err=0 ion=9 sbs=0`,
        Ephemeriden G=9 / E=7 / R=5, Lösung `single`, `ns=19`
        (vorher: Puffer 32768/32768, `nav(0)`, `# of valid satellites 0`).
        Die Cmd-Datei wirkt (16 ACK, kein SBAS-SFRBX mehr, GPS/GAL/GLO aktiv).

## Offen

### RTKLIB / Upstream
- [ ] **2026-12-08**: PR #1 nachfassen, falls bis dahin keine Reaktion
- [ ] Nach Merge von PR #1: Submodul-Zeiger aktualisieren, Patch-Dateien entfernen
- [ ] Fallback, falls PR nicht angenommen wird: `.gitmodules` auf `SJuhl75/NeQuickJRC` umstellen
- [ ] IONO-SSR (RTCM 4076/201) als PR an `rtklibexplorer` (Upstream hat `ssr_ion` nicht)
- [ ] GitHub Actions: x86_64 + arm64 (qemu), `cmake` + `ctest`
- [ ] `NFREQ` prüfen: reicht 3 für SSRZ (Galileo E6/E5b, BDS-3)?
- [ ] Qt-GUI bauen (rtknavi/rtkpost) – Pakete siehe Umgebung

### SSRZ / VRS
- [ ] C++-Prototyp sichten: `~/stemonline/dab-cmdline/example-sj-1/ssrzrcv.cpp`, `main.cpp`
- [ ] Python-Referenz vs. C++-Ausgabe: bit-exakte Testvektoren aus denselben Captures
- [ ] **MT1005/1006 (ARP-Koordinaten)** im VRS/NTRIP-Stream ergänzen – sonst kann RTKLIB
      die virtuelle Basis nicht verankern
- [ ] VRS-Performance: 269 s/Frame → Ziel < 100 ms (Profil: `ssr2osr()`)
- [ ] Epochen-/Orts-Mismatch der Testdaten klären (`FRA1060i_ssr.txt` vs. VRS-Position)
- [ ] DAB+-Empfangskette (rtl_tcp → Demod → SSRZ) – zurückgestellt
- [ ] M8T-Anbindung: `str2str -in serial://ttyACM0:115200:8:n:1:off#ubx -out tcpsvr://:2101#ubx`

### Deployment (R720)
- [x] Deploy-Kette live getestet: `str2str-deploy.path`/`.timer` → Versionierung
      (`/usr/local/lib/str2str/<stamp>`), `current`-Symlink, Restart, 30-s-Log, Rollback
- [x] `ttyACM1` ist `root:dialout 660` → `SupplementaryGroups=dialout` genügt
- [x] `rc.local`-Eintrag entfernt (durch Nutzer)
- [x] Build-Image `rtklib-jammy-build:22.04` (docker create/commit wegen DNS im LXC)
- [x] Dokumentation `DEPLOY_STR2STR_TO_HOST.md` (Architektur, Logs, Versionen, Rollback, Fehlersuche)
- [x] Paket 1: #66/#770/#166 gefixt, getestet, gepusht (`3948b486`, `2289b925`)
- [x] Upstream-PRs erstellt: #66 → rtklibexplorer#967, #166 → rtklibexplorer#968,
      #770 → rtklibexplorer#966 (alle `mergeable`)
- [x] Deploy: unvollständige Drop-Datei während eines Builds = „warte" statt systemd-Failed
- [ ] `deploy/str2str-deploy.sh` auf dem Host aktualisieren (Commit `a31467db`)
- [ ] `NTRIPC_CRED=` leeren, solange kein lokaler Caster auf 5003 läuft
- [ ] Rollback-Test auf dem Host mit absichtlich kaputter Drop-Datei

### Umgebung
- [x] apt-Pakete installiert (2026-11-28): cmake 3.28, ninja, pkg-config, libjson-c-dev,
      libblas-dev, liblapack-dev, gdb, valgrind, ccache, clang-format, shellcheck,
      poppler-utils, Qt6, gh
- [x] `gh` eingeloggt (SJuhl75); PR #1 via `gh pr view` geprüft (`MERGEABLE`/`CLEAN`)
- [x] Clean-Build ohne Fallbacks verifiziert:
      `CMAKE=/usr/bin/cmake BUILD_DIR=build-clean ./scripts/build-str2str.sh`
      (System-json-c/-BLAS, Qt erkannt, `RUNPATH=/opt/GitHub/RTKLIB/lib`)
- [ ] alte Fallbacks entfernen, sobald nicht mehr gebraucht:
      `~/.venvs/cmake`, `/tmp/cmake-venv`, `/tmp/json-c*`, `~/.local/{lib,include}/json-c*`
- [ ] ARM-Cross-Toolchain (aarch64, qemu) – bewusst zurückgestellt
- [ ] `socat` für PTY-/TCP-Tests ohne Hardware – bewusst zurückgestellt
