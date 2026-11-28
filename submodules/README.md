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
