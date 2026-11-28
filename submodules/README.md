# NeQuickJRC-Submodul: lokale Fixes

Das Submodul `NeQuickJRC` (mgfernan/NeQuickJRC, Commit `eefa921`) wird unverändert
eingebunden. Zwei lokale Korrekturen sind nötig und als Patch abgelegt
(`NeQuickJRC-local-fixes.patch`):

| Fix | Problem | Wirkung |
|---|---|---|
| `lib/CMakeLists.txt`: `POSITION_INDEPENDENT_CODE ON` | statische `libnequick.a` ohne `-fPIC` | Link in `librtklib.so` (ARM/NanoPi, PIE-Distributionen) |
| `test/unit_test/test.c` | `main()` verlangte zwei Argumente, CTest ruft ohne auf (`argc != 3` → sofort exit 1); keine Ergebnisausgabe | `unit_test` läuft ohne Argumente, wenn `FTR_MODIP_CCIR_AS_CONSTANTS` gesetzt ist (RTKLIB-Default) und meldet pro Testfall `ok`/`FAIL` |

## Anwenden

Nach `git submodule update --init submodules/NeQuickJRC`:

```bash
cd submodules/NeQuickJRC
git apply ../NeQuickJRC-local-fixes.patch
```

## Prüfen

```bash
cmake --build build-merge --target test_unit_test.e
ctest --test-dir build-merge -R '^unit_test$' --output-on-failure
```

Erwartung: elf Zeilen `ok`, Exit-Code 0, `100% tests passed`.

## Hinweis

Der Patch ist bewusst **nicht** als Submodul-Commit eingetragen, damit der
Hauptzweig auf einen öffentlich vorhandenen Submodul-Commit zeigt. Ein
Upstream-PR an `mgfernan/NeQuickJRC` ist sinnvoll; danach kann der Patch
entfallen und der Submodul-Zeiger aktualisiert werden.

## Upstream-PR einreichen

Basis ist `mgfernan/NeQuickJRC` **`master` (`30dc364`, Tag 1.0.0)** – beide Fixes
fehlen dort noch (der `argc`-Fehler ist dort sogar `return 2`). Der gegen
`master` geprüfte Patch liegt als **`NeQuickJRC-upstream.patch`** daneben
(`git apply --check` verifiziert, Build + Test auf master: PASSED).

```bash
# 1. Fork auf GitHub erstellen: https://github.com/mgfernan/NeQuickJRC -> "Fork"
# 2. Klonen und Branch anlegen
git clone https://github.com/<DEIN-USER>/NeQuickJRC.git
cd NeQuickJRC
git checkout -b fix/unit-test-args origin/master

# 3. Patch anwenden und als ZWEI Commits ablegen
git apply /pfad/zu/NeQuickJRC-upstream.patch
git add test/unit_test/test.c
git commit -m "test: run unit_test without args when MODIP/CCIR are compiled in"
git add lib/CMakeLists.txt
git commit -m "build: build static library as position independent code"

# 4. Pushen, dann auf GitHub "Compare & pull request"
git push -u origin fix/unit-test-args
```

PR-Text (kopierbar):

```text
The unit test requires two command line arguments, but CTest registers it
without any, so it exits immediately (argc != 3). The build defines
FTR_MODIP_CCIR_AS_CONSTANTS, therefore the MODIP grid and CCIR data are
compiled in and the paths are not needed. Only check argc when they are not.

The second commit marks the static library as POSITION_INDEPENDENT_CODE so it
can be linked into shared libraries (e.g. librtklib.so) on PIE/ARM targets.

Verified:
  cmake -S . -B build && cmake --build build --target test_unit_test.e
  ./build/test/unit_test/test_unit_test.e   -> PASSED, exit 0
```

Nach dem Merge: Submodul auf den neuen Upstream-Commit ziehen

```bash
git -C submodules/NeQuickJRC fetch origin master
git -C submodules/NeQuickJRC checkout <neuer-commit>
git add submodules/NeQuickJRC && git commit -m "deps: NeQuickJRC auf <commit>"
# Patch-Dateien koennen dann entfallen
```

Falls upstream nicht reagiert: eigenen Fork als Submodul-Quelle eintragen

```bash
git submodule set-url submodules/NeQuickJRC https://github.com/<DEIN-USER>/NeQuickJRC.git
git submodule sync submodules/NeQuickJRC
git add .gitmodules && git commit -m "deps: NeQuickJRC auf eigenen Fork zeigen"
```

