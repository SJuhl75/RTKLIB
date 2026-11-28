# rtknavi_qt Segmentation Fault Diagnostic Report

**Date**: January 18, 2026  
**Issue**: rtknavi_qt crashes with segfault in librtklib.so  
**Error Code**: Segmentation fault at address 0x30, error code 6

---

## Error Analysis

### Kernel Log Message
```
rtknavi_qt[219515]: segfault at 30 ip 00007d28386a7730 sp 00007ffdb470c1a0 error 6
Code: <48> c7 00 00 00 00 00  [movq $0x0, (%rax)]
```

### Breakdown
| Component | Meaning |
|-----------|---------|
| `at 30` | Fault address (0x30 = 48 decimal) |
| `error 6` | Write access to read-only/protected memory |
| `movq $0x0, (%rax)` | Attempting to write zero via pointer |
| `librtklib.so[...+100000]` | Inside RTKLIB shared library |

---

## Likely Root Causes

### 1. **Null or Invalid Pointer Dereference** (MOST LIKELY)
The instruction tries to write via an uninitialized pointer. This typically occurs in:

```c
// Uninitialized structure member
strsvr_t *svr;
svr->buff = NULL;           // ✓ OK
svr->stream[0].port = NULL; // ✗ May crash if stream not initialized
```

**Suspect Code Location**: `src/stream.c` or `src/streamsvr.c` initialization

### 2. **Thread Creation Race Condition**
```c
// streamsvr.c: strsvrstart()
if (!(svr->buff=(uint8_t *)malloc(...)) || !(svr->pbuf=(...))) {
    // What if thread accesses these before init?
}
```

### 3. **Memory Corruption in Stream Array**
The `strsvr_t` contains 16 stream objects. If one is accessed before initialization:
```c
stream_t stream[16];  // May have garbage if not memset to zero
```

### 4. **Qt Platform Plugin Issue** (Secondary)
```
qt.qpa.plugin: Could not find the Qt platform plugin "wayland" in ""
```
This could cause undefined behavior during GUI initialization.

---

## Diagnostic Steps

### Step 1: Rebuild with Debug Symbols
```bash
cd /home/stefan/DEV/RTKLIB
rm -rf build
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="-g3 -O0"
make -j4
sudo make install
```

### Step 2: Run with Valgrind (Memory Checker)
```bash
valgrind --leak-check=full --show-leak-kinds=all \
  --track-origins=yes --log-file=valgrind.log \
  /usr/local/bin/rtknavi_qt 2>&1 | head -100

# View results
cat valgrind.log
```

### Step 3: Run with GDB (Debugger)
```bash
gdb /usr/local/bin/rtknavi_qt
(gdb) run
# App crashes...
(gdb) bt full          # Full backtrace with local variables
(gdb) frame 0
(gdb) info registers   # Show RAX and other registers
(gdb) x/16x $rsp       # Dump stack memory
```

### Step 4: Check Qt Platform
```bash
# See available Qt platform plugins
find /usr -name "*qwayland*" 2>/dev/null

# Force XCB (X11) instead of Wayland
export QT_QPA_PLATFORM=xcb
rtknavi_qt
```

### Step 5: Check Library Installation
```bash
# Verify library loaded correctly
ldd /usr/local/bin/rtknavi_qt | grep rtklib

# Check library symbols
nm -D /usr/local/lib/librtklib.so | grep -i strsvr | head -5

# Run minimal test
/home/stefan/DEV/RTKLIB/build/test/ubx_fwquery /dev/null
```

---

## Quick Fixes to Try

### Fix #1: Set Qt Platform Explicitly
```bash
export QT_QPA_PLATFORM=xcb
rtknavi_qt
```

### Fix #2: Rebuild Everything
```bash
cd /home/stefan/DEV/RTKLIB/build
make clean
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j4
sudo make install
sudo ldconfig
rtknavi_qt
```

### Fix #3: Check System Libraries
```bash
# Verify no conflicting libraries
ldd /usr/local/bin/rtknavi_qt | grep -E "not found|=>  "

# Check for ABI issues
file /usr/local/lib/librtklib.so
file /usr/local/bin/rtknavi_qt
```

---

## Code Issues to Investigate

### File: src/streamsvr.c (Line 569)
```c
extern void strsvrinit(strsvr_t *svr, int nout)
{
    // ...
    svr->buff=svr->pbuf=NULL;  // ← These should be set
    // ...
    for (i=0;i<nout+1&&i<16;i++) strinit(svr->stream+i);  // ← Critical
    // ...
    rtklib_initlock(&svr->lock);  // ← Mutex init
}
```

**Potential Issue**: If `strinit()` fails or stream array is corrupted, subsequent access crashes.

### File: src/stream.c
```c
extern void strinit(stream_t *stream)
{
    // Must properly zero all fields
    memset(stream, 0, sizeof(stream_t));  // ← Is this present?
    // ...
}
```

**Check**: Does `strinit()` initialize all structure members?

---

## Recommended Actions (In Priority Order)

| Priority | Action | Time | Impact |
|----------|--------|------|--------|
| 🔴 **HIGH** | Rebuild with Debug symbols | 5 min | Get detailed backtrace |
| 🔴 **HIGH** | Try `QT_QPA_PLATFORM=xcb` | 1 min | Quick workaround test |
| 🟡 **MEDIUM** | Run valgrind | 10 min | Identify memory issues |
| 🟡 **MEDIUM** | Review strinit() function | 15 min | Check initialization |
| 🟢 **LOW** | Update Qt platform libs | 20 min | Full fix |

---

## Test Script

Run this to collect diagnostics:
```bash
chmod +x /home/stefan/DEV/RTKLIB/test/debug_rtknavi_segfault.sh
/home/stefan/DEV/RTKLIB/test/debug_rtknavi_segfault.sh
```

---

## References

- **Kernel Error Codes**: [Linux Kernel Error Handling](https://www.kernel.org/doc/Documentation/fault-injection/fault-injection.txt)
- **GDB Debugging**: `man gdb`
- **Valgrind Manual**: https://valgrind.org/docs/manual/quick-start.html
- **Qt Platform Issue**: May be Wayland vs XCB (X11) backend mismatch

---

## Next Steps

1. **Immediate**: Try setting `export QT_QPA_PLATFORM=xcb` before running rtknavi_qt
2. **Short-term**: Rebuild with debug symbols and run under valgrind
3. **Medium-term**: Review stream initialization code for missing memset/initialization
4. **Long-term**: Consider adding unit tests for strsvr_t and stream_t initialization

---

**Contact**: Issue appears to be in librtklib.so initialization, likely stream or mutex setup. Requires debug build to pinpoint exact line.
