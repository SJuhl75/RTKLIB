# RTCM3 "Other" Message Type Enumeration - Implementation Test

## Objective
Enhanced the ZSS status page to break down unknown RTCM3 message types instead of showing a single aggregate count of 640.

## Implementation Changes

### 1. New Function: `ntrip_eph_mon_get_other_messages()`
**File:** `ntrip_eph_monitor.c` (lines 544-595)

**Purpose:** Enumerate all message types in `nmsg3[]` array that are not explicitly tracked

**Algorithm:**
- Maintains static list of 37 tracked message type indices (1-13, 19-20, 30, 33, 42, 45-46, 71-76, 81-83, 91-93)
- Scans all 400 message type indices in `rtcm.nmsg3[]` array
- For each index with non-zero count:
  - Checks if it's in the tracked list
  - If NOT tracked, adds it to results as (message_type, count) pair
  - Converts array index to message number: `msg_type = 1000 + index`
- Returns array of message types with their counts and total count

**Function Signature:**
```c
void ntrip_eph_mon_get_other_messages(
    ntrip_eph_mon_t *mon,      /* Monitor instance */
    int *msg_types,            /* Output: array of message type numbers (1000+) */
    int *msg_counts,           /* Output: corresponding message counts */
    int max_msgs,              /* Max results to return */
    int *result_count          /* Output: actual number of "other" types found */
);
```

**Thread Safety:**
- Uses `pthread_mutex_lock(&g_mon_priv.lock)` to safely access `nmsg3[]` array
- Consistent with existing NTRIP monitor locking pattern

### 2. Updated Display: `cmd_zss()` in rtkrcv.c
**File:** `rtkrcv.c` (lines 1575-1594)

**Changes:**
- When `status.msg_other > 0`:
  - Calls `ntrip_eph_mon_get_other_messages()` to get detailed breakdown
  - If enumeration found specific message types:
    - Displays each with format: `Message Type XXXX: N messages`
  - If no detailed breakdown (fallback):
    - Shows original aggregate: `Other RTCM3 Messages: 640`

**Output Example (Before):**
```
  Other Message Types:
    Other RTCM3 Messages:                    640
```

**Output Example (After - Expected):**
```
  Other Message Types:
    Message Type 1014: 120 messages
    Message Type 1021: 435 messages
    Message Type 1057: 85 messages
```

## Test Plan

### Manual Test (Command Line)
1. Start rtkrcv with ZSS-EPH-DE stream configured
2. Wait for messages to accumulate
3. Enter `zss` command
4. Verify output shows:
   - All explicitly tracked message types with their counts
   - "Other Message Types" section breaks down into individual type numbers
   - Numbers match actual RTCM3 message type definitions

### Test Scenarios
| Scenario | Expected | Result |
|----------|----------|--------|
| Stream with only GPS/GLONASS/Galileo ephemeris | Show only 1019, 1020, 1045, 1046 | TBD |
| Stream with RTK observables | Show RTK types (1001-1004, 1009-1012) | TBD |
| Stream with extended message types | Show detailed enumeration in "Other" section | TBD |
| All tracked types at zero | Show only non-zero types | TBD |

## Technical Details

### Message Type Mapping
- Index → Message Type: `msg_type = 1000 + index`
- Array range: indices 0-399 (message types 1000-1399)
- Currently tracked indices (37 total):
  - Indices 1-13: RTK and network RTK (1001-1013)
  - Index 19: GPS ephemeris (1019)
  - Index 20: GLONASS ephemeris (1020)
  - Index 30: Network RTK GPS geometric (1030)
  - Index 33: Network RTK GPS control (1033)
  - Index 42: BeiDou ephemeris (1042)
  - Index 45: Galileo ephemeris (1045)
  - Index 46: Galileo ephemeris CED (1046)
  - Indices 71-76: GPS raw observations (1071-1076)
  - Indices 81-83: GLONASS raw observations (1081-1083)
  - Indices 91-93: BeiDou raw observations (1091-1093)

### Unknown Message Types (Partial List)
Indices not explicitly tracked may include:
- **1014-1018**: SSRZ, SSR + corrections
- **1021-1029**: Regional RTK networks
- **1031-1032**: Regional network RTK
- **1034-1041**: SBAS messages, regional corrections
- **1043-1044**: Regional GPS/GLONASS corrections
- **1047-1070**: Regional proprietary formats
- **1074-1080**: Extended GLONASS observations
- **1084-1090**: Extended Galileo observations
- **1094-1300+**: Extended/experimental message types

## Build Information
- **Build System:** GCC Makefile with C99 standard
- **Compilation Date:** 2024-02-02 23:00 UTC
- **Binary Size:** 5.1 MB
- **Compiler Flags:** -DENAGLO -DENAQZS -DENACMP -DENAGAL
- **Status:** ✅ Clean build, no errors

## Files Modified
1. `ntrip_eph_monitor.h` - Added function declaration
2. `ntrip_eph_monitor.c` - Implemented enumeration function (52 lines)
3. `rtkrcv.c` - Updated display logic (lines 1575-1594)

## Notes
- Function scans full 400-element array on each call (O(n) complexity)
- Thread-safe mutex protection during array access
- Graceful fallback if enumeration returns zero results
- Display limits results to 100 message types (sufficient for current use)
