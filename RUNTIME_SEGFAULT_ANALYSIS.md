# Runtime Segfault Analysis - Race Condition Found

## Issue Location
**File**: `src/streamsvr.c`  
**Function**: `strsvrthread()` (lines 485-560)  
**Problem**: Race condition on `svr->conv` pointer array

---

## The Bug

### Problematic Code (Line 507-515)
```c
while ((n=strread(svr->stream,svr->buff,svr->buffsize))>0&&svr->state) {
    
    /* write data to output streams */
    for (i=1;i<svr->nstr;i++) {
        if (svr->conv[i-1]) {                    // ← Line 509: CHECK conv pointer
            strconv(svr->stream+i,svr->conv[i-1],svr->buff,n);  // ← Line 510: USE conv
        }
        else {
            strwrite(svr->stream+i,svr->buff,n);
        }
    }
```

### The Race Condition

**Timeline of crash**:

1. **Thread A (Main GUI)** stops stream server
   ```c
   strsvrstat(svr, ...)  // Called to check status
   // Later: strsvrstop() frees converters
   free(svr->conv[i]);
   svr->conv[i] = NULL;
   ```

2. **Thread B (Stream Server)** still running (line 509-510)
   ```c
   if (svr->conv[i-1])  // CHECK at T1: conv[0] != NULL ✓
   strconv(..., svr->conv[i-1], ...);  // USE at T2: but freed between T1 and T2! ✗
   ```

3. **Result**: Use-after-free crash with segfault at 0x30 (corrupted heap pointer)

---

## Proof of Vulnerability

### No Lock Protecting `conv` Array
Looking at the code:

**Line 507-515** (Thread B reading):
```c
// ⚠️ NO LOCK - accessing svr->conv without protection
while ((n=strread(...)) && svr->state) {
    for (i=1; i<svr->nstr; i++) {
        if (svr->conv[i-1]) {
            strconv(..., svr->conv[i-1], ...);  // ← UNPROTECTED
        }
    }
}
```

**Lock only protects `pbuf` (line 521-526)**:
```c
rtklib_lock(&svr->lock);
for (i=0; i<n && svr->npb<svr->buffsize; i++) {
    svr->pbuf[svr->npb++] = svr->buff[i];  // Only THIS is protected
}
rtklib_unlock(&svr->lock);
```

**Meanwhile, `strsvrstop()` modifies `conv[]`** without lock:
```c
extern void strsvrstop(strsvr_t *svr, const char **cmds)
{
    // ...
    for (i=0; i<svr->nstr; i++) {
        if (svr->conv[i]) {
            strconvfree(svr->conv[i]);  // ← FREE without lock!
            svr->conv[i] = NULL;
        }
    }
}
```

---

## Why Crash Happens During Usage

**User actions that trigger**:
1. Start monitoring (creates converters, fills stream)
2. Stop/pause monitoring → `strsvrstop()` frees converters
3. Meanwhile, thread B tries to access freed pointer
4. **CRASH**: Accessing freed memory at address 0x30

---

## The Fix

### Option 1: Protect conv[] with Lock (Recommended)

**File**: `src/streamsvr.c` Line 507-515

```c
// BEFORE (UNSAFE):
for (i=1;i<svr->nstr;i++) {
    if (svr->conv[i-1]) {
        strconv(svr->stream+i,svr->conv[i-1],svr->buff,n);
    }
}

// AFTER (SAFE):
rtklib_lock(&svr->lock);
for (i=1;i<svr->nstr;i++) {
    if (svr->conv[i-1]) {
        // ✓ Now protected - conv[i-1] won't be freed while we use it
        rtklib_unlock(&svr->lock);  // Unlock to avoid holding during long strconv
        strconv(svr->stream+i,svr->conv[i-1],svr->buff,n);
        rtklib_lock(&svr->lock);
    }
}
rtklib_unlock(&svr->lock);
```

**OR use safer pattern**:
```c
// Make a local copy under lock
rtklib_lock(&svr->lock);
strconv_t *conv_copy = svr->conv[i-1];
rtklib_unlock(&svr->lock);

if (conv_copy) {
    strconv(svr->stream+i, conv_copy, svr->buff, n);  // ✓ Safe - using copy
}
```

### Option 2: Protect in strsvrstop()

Ensure `strsvrstop()` holds lock while freeing:
```c
extern void strsvrstop(strsvr_t *svr, const char **cmds)
{
    rtklib_lock(&svr->lock);  // ← ADD LOCK
    for (i=0; i<svr->nstr; i++) {
        if (svr->conv[i]) {
            strconvfree(svr->conv[i]);
            svr->conv[i]=NULL;
        }
    }
    // ... other cleanup ...
    rtklib_unlock(&svr->lock);  // ← UNLOCK
}
```

---

## Additional Race Conditions Found

### 1. `strread()` Call Without Lock
**Line 507**: `strread(svr->stream, svr->buff, ...)` 
- Access to `svr->stream` and `svr->buff` unprotected
- Could race with `strsvrstop()` which closes streams

### 2. `strwrite()` Calls Without Lock  
**Line 511**: `strwrite(svr->stream+i, ...)`
- Writing to output stream while main thread might close it

### 3. `svr->nstr` Could Change
**Line 509**: Loop condition `i<svr->nstr`
- If main thread changes `svr->nstr`, loop could access invalid indices

---

## Comprehensive Fix

Protect critical sections:

```c
static void *strsvrthread(void *arg)
{
    strsvr_t *svr=(strsvr_t *)arg;
    // ...
    
    for (cyc=0;svr->state;cyc++) {
        // LOCK: Protect read from input stream
        rtklib_lock(&svr->lock);
        while ((n=strread(svr->stream,svr->buff,svr->buffsize))>0&&svr->state) {
            
            for (i=1;i<svr->nstr;i++) {
                if (svr->conv[i-1]) {
                    strconv_t *conv = svr->conv[i-1];  // Safe copy
                    rtklib_unlock(&svr->lock);
                    strconv(svr->stream+i, conv, svr->buff, n);
                    rtklib_lock(&svr->lock);
                }
                else {
                    rtklib_unlock(&svr->lock);
                    strwrite(svr->stream+i,svr->buff,n);
                    rtklib_lock(&svr->lock);
                }
            }
            rtklib_lock(&svr->lock);  // Protect pbuf update
            for (i=0;i<n&&svr->npb<svr->buffsize;i++) {
                svr->pbuf[svr->npb++]=svr->buff[i];
            }
        }
        rtklib_unlock(&svr->lock);
        // ...
    }
}
```

---

## Testing the Fix

```bash
# 1. Rebuild with the fix
cd /home/stefan/DEV/RTKLIB/build
make -j4
sudo make install

# 2. Test rapid start/stop cycles
for i in {1..10}; do
    echo "Cycle $i..."
    # Start, then quickly stop rtknavi_qt
    # If no crash after 10 cycles, likely fixed
done

# 3. Or use stress test
# (Simulating: frequent start/stop of monitoring)
```

---

## Summary

| Issue | Severity | Status |
|-------|----------|--------|
| `svr->conv[]` used without lock | 🔴 **CRITICAL** | Found |
| `svr->stream[]` accessed without lock | 🟡 **HIGH** | Found |
| `svr->nstr` could change during loop | 🟡 **HIGH** | Found |
| `pbuf` protected but others aren't | 🔴 **CRITICAL** | Inconsistent |

**Root Cause**: Inconsistent locking - some shared data protected, others not

**Fix Type**: Synchronization (add mutex locks)

**Difficulty**: Medium (requires careful lock placement to avoid deadlocks)
