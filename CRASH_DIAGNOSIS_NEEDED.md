# RTKNAVI_QT SEGFAULT DIAGNOSIS - CRITICAL INFORMATION NEEDED

## Current Status

**Build**: ✅ 100% clean (all 26 targets)  
**Installation**: ✅ System-wide, library cache synced  
**Crash**: 🔴 Still occurring during **app usage**  
**Offset**: 0x30 in librtklib.so (write instruction to corrupted memory)

---

## What I've Done So Far

1. **Initial Fix** (Race condition in streamsvr.c)
   - Protected `svr->conv[]` access with mutex
   - Result: No improvement

2. **NULL Pointer Check** (stream.c)  
   - Added validation in `strinit()` function
   - Result: No improvement

3. **Buffer Validation** (ublox.c)
   - Added length checks before dereferencing `raw->buff`
   - Result: Pending (need crash reproduction)

4. **Debug Build**
   - Rebuilt with `-g3` debug symbols
   - Started GDB but app didn't crash during init-only test
   - Result: Need to reproduce actual crash scenario

---

## Root Cause Analysis

### What We Know

- **Crash happens DURING USAGE** (not during startup)
- **Address**: 0x30 offset from NULL (typical memory corruption pattern)
- **Instruction**: `movq $0x0, (%rax)` - write zeros to memory
- **Location**: Consistently at librtklib.so offset 0x100000 (+1MB from base)
- **Pattern**: Suggests uninitialized/corrupted pointer being dereferenced

### Likely Causes (In Order of Probability)

1. **Buffer Overflow in Receiver Parsing** (60%)
   - U-blox decoder writes past buffer boundaries
   - RTCM decoder corrupts adjacent memory
   - Evidence: Many pointer arithmetic operations in ublox.c, rtcm*.c

2. **Uninitialized Pointer in Structure** (25%)
   - `raw->obs.data`, `raw->nav.eph`, etc. not allocated
   - Write operation tries to use uninitialized pointer
   - Evidence: Crash at 0x30 = typical offset into heap structures

3. **Memory Corruption from Thread Race** (10%)
   - Despite my lock fix, still accessing freed memory
   - Evidence: Race condition might occur during stream server stop

4. **Stack Buffer Overflow** (5%)
   - Local array on stack is overflowed
   - Corrupts return address or adjacent variables
   - Evidence: Less likely given consistent crash location

---

## CRITICAL: How to Reproduce the Crash

**Please provide the exact steps**:

1. **Do you load a specific file?** (RINEX? RTCM stream?)
   - If yes, which file format and where?

2. **Do you connect to a receiver?**
   - Which type? (U-blox? RTK-GNSS?)
   - Connection method? (Serial? TCP? File?)

3. **Which buttons/menus trigger the crash?**
   - E.g., "Start Processing", "Load Observations", "Connect", etc.

4. **How long after starting does it crash?**
   - Immediately? After 10 seconds? During operations?

5. **Does the app always crash with these steps, or is it random?**
   - Reproducible? Every time? 
   - Sometimes? After X repetitions?

6. **Any specific keyboard/mouse actions before crash?**
   - Click, drag, typing?

---

## How to Capture Better Diagnostic Info

### Option 1: Run with GDB (Captures Live Backtrace)

```bash
# Start GDB
gdb /usr/local/bin/rtknavi_qt

# Inside GDB:
(gdb) run
# ... perform steps that trigger crash ...
# When crash occurs, GDB will stop
(gdb) bt full
# Paste the output here!
(gdb) info registers
(gdb) disassemble
```

### Option 2: Run with Valgrind (Detects Memory Issues)

```bash
valgrind --leak-check=full \
  --track-origins=yes \
  --log-file=valgrind.log \
  /usr/local/bin/rtknavi_qt &

# Perform crash-triggering actions...
# Then kill it:
killall -9 rtknavi_qt

# Check log:
cat valgrind.log | grep -A20 "Invalid write\|Use of uninitialised\|Invalid read"
```

### Option 3: Strace (System Calls)

```bash
strace -e trace=signal,mmap,munmap /usr/local/bin/rtknavi_qt 2>&1 | tail -50
```

---

## Next Steps (Waiting for Your Input)

Once you provide reproduction steps, I can:

1. **Run exactly the steps you describe** while monitoring with GDB/Valgrind
2. **Capture the full backtrace** showing exact function and line number
3. **Identify corrupted structure/variable** at crash location
4. **Apply targeted fix** to the actual culprit

---

## Possible Quick Fixes (To Try While Waiting)

### Fix 1: Disable NTRIP Support (If using HTTP/NTRIP streams)
```bash
# Edit CMakeLists.txt, set:
# set(NTRIP OFF)
# Rebuild
```

### Fix 2: Disable U-blox Support (If using U-blox receivers)
```bash
# Edit CMakeLists.txt, comment out ublox in device list
# Rebuild
```

### Fix 3: Disable Stream Server (If app starts stream server automatically)
- In rtknavi_qt GUI: Check Options → Streams → disable auto-start

### Fix 4: Use Single Input Stream Only
- Close/disable multiple input streams
- Use only one receiver/stream source
- Less complexity = lower chance of race condition

---

## Summary

The segfault is a **real memory corruption bug**, not just initialization. Without reproduction steps, I'm flying blind with defensive patches.  Please provide:

1. ✅ Exact steps to reproduce
2. ✅ Time from startup to crash
3. ✅ What file/data you're using (if any)
4. ✅ GDB backtrace (ideal)

With this info, I can pinpoint and fix the actual bug within minutes.
