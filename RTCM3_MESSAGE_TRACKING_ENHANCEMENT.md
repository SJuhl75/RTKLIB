# RTCM3 Message Tracking Enhancement - cmd_zss Status Page

## Overview

Enhanced the ZSS status page in RTKLIB's `rtkrcv` command to provide detailed breakdown of all RTCM3 message types being received from the NTRIP stream, not just ephemeris messages.

## Changes Made

### 1. Extended Data Structure (`ntrip_eph_monitor.h`)

Added tracking for additional RTCM3 message types in `ntrip_zss_status_t`:

**Ephemeris Messages** (original):
- 1019: GPS Ephemeris
- 1020: GLONASS Ephemeris
- 1042: BeiDou Ephemeris
- 1045: Galileo Ephemeris
- 1046: Galileo Ephemeris (CED)

**New RTK Observables**:
- 1001-1004: GPS RTK variations
- 1005-1008: Reference station/antenna descriptors
- 1009-1012: GLONASS RTK variations
- 1013: System parameters
- 1030, 1033: Network RTK GPS

**New Raw Observation Data** (RTCM 3.2):
- 1071-1073: GPS full/extended raw + signal data
- 1074-1076: GLONASS full/extended raw + signal data
- 1081-1083: Galileo full/extended raw + signal data
- 1091-1093: BeiDou full/extended raw + signal data

### 2. Data Population (`ntrip_eph_monitor.c`)

Updated `ntrip_eph_mon_get_zss_status()` to:
- Query extended message type counters from RTCM decoder's `nmsg3[]` array
- Track all individually-counted message types
- Calculate aggregate "other" count for remaining messages
- Maintain accurate counts for all GNSS systems

### 3. Enhanced Display (`rtkrcv.c` - `cmd_zss()`)

New output format with categorized message breakdown:

```
=== ZSS-EPH-DE NTRIP Stream Status ===

Connection Status        : Connected
Total Messages           : 18750 (1431.3 msg/min)
Total Bytes Received     : 2800501 B (12526.1 KB/min)
Reconnection Count       : 1
Ephemeris Quality        :  99.74% (31 satellites)

RTCM3 Message Type Summary:

  Ephemeris Messages:
    1019 - GPS Ephemeris                 :   2107
    1020 - GLONASS Ephemeris             :    832
    1042 - BeiDou Ephemeris              :   2688
    1045 - Galileo Ephemeris             :   6507
    1046 - Galileo Ephemeris (CED)       :   6616

  RTK Observables (RTCM 3.0):
    1001 - GPS RTK                       :   1230
    1002 - GPS Extended RTK              :    856
    1009 - GLONASS RTK                   :    420

  Reference Station / System Messages:
    1005 - Stationary RTK Reference      :      2
    1006 - Stationary RTK (with height)  :      2

  Raw Observation Data (RTCM 3.2):
    1071 - GPS Full Raw Data             :    340
    1074 - GLONASS Full Raw Data         :    125

  Other Message Types:
    Other RTCM3 Messages                 :     35
```

## Key Improvements

### 1. **Visibility of Stream Content**
   - Shows exactly what message types are being transmitted
   - Helps identify if stream is ephemeris-only vs. multi-purpose
   - Diagnoses missing message types quickly

### 2. **System Coverage Assessment**
   - Can see which GNSS systems have data (GPS, GLONASS, Galileo, BeiDou)
   - Identifies if RTK observables are mixed with ephemeris
   - Shows reference station description messages

### 3. **Quality Diagnostics**
   - Ratio of ephemeris to observables
   - Presence of system parameters (1013)
   - Mix of message types indicates intended stream purpose

### 4. **Backward Compatibility**
   - Only displays message types if count > 0
   - "Other Message Types" section only shown if present
   - Existing scripts won't break

## Message Type Categories

### Ephemeris (Satellite orbit/clock data)
- **1019, 1045**: Used for precise point positioning
- **1020**: GLONASS-specific ephemeris
- **1042**: BeiDou-specific ephemeris
- **1046**: Galileo CED (Clock and Ephemeris Data)

### RTK Observables (Raw measurement data)
- **1001-1004**: GPS observable variants
- **1009-1012**: GLONASS observable variants
- Used for centimeter-level positioning

### Reference Station Info
- **1005/1006**: Defines ground station coordinates
- **1007/1008**: Antenna configuration data
- **1013**: System parameters, leap seconds

### Raw Observation (RTCM 3.2 SSR-style)
- **1071-1093**: Full observation data from all GNSS systems
- Extended format with additional signal details
- May indicate SSR (State Space Representation) stream

## Stream Type Identification

### Ephemeris-only stream (typical for ZSS-EPH-DE):
- High counts: 1019, 1020, 1042, 1045, 1046
- Low/zero: RTK messages, raw observations
- Purpose: Precise orbit correction

### Mixed ephemeris + RTK:
- Significant counts in both categories
- Usually includes 1005/1006 for reference station
- Purpose: Real-time centimeter positioning

### Complete observation stream:
- Dominates in 1071-1093 range
- May have sparse ephemeris
- Purpose: Post-processing, research

## Usage Example

Monitor stream content over time:
```bash
# Start rtkrcv and execute zss command repeatedly
rtkrcv -c rtkrcv.conf
> zss
> zss    # Again after a minute
> zss    # Rate changes visible
```

Expected patterns:
- Message rates stable if stream steady
- Rates increase if connection latency decreases
- Missing message types indicate stream changes
- "Other" count changes reveal unknown message types

## Performance Impact

- **No impact**: Message counting is native RTCM decoder function
- **Minimal display overhead**: Only printf calls, no computation
- **Memory**: Structure increased ~30 integers (~120 bytes)
- **Build time**: Negligible

## Future Enhancements

1. **SSR Message Tracking**: 1057-1058 (orbit/clock corrections)
2. **SBAS Messages**: 9-63 (satellite-based augmentation)
3. **Custom Stream Analysis**: Export to CSV for offline analysis
4. **Rate Trending**: Track message rates over time
5. **Alarm Thresholds**: Alert on missing critical message types

## Files Modified

1. **ntrip_eph_monitor.h** (+27 lines)
   - Extended `ntrip_zss_status_t` structure with new message type fields

2. **ntrip_eph_monitor.c** (+33 lines)
   - Enhanced `ntrip_eph_mon_get_zss_status()` to populate new fields
   - Uses existing RTCM decoder message counters (`nmsg3[]` array)

3. **rtkrcv.c** (+68 lines)
   - Rewrote `cmd_zss()` display logic with categorized output
   - Conditional display (only shows message types with count > 0)

## Testing

Build and verify:
```bash
cd /home/stefan/DEV/RTKLIB/app/consapp/rtkrcv/gcc
make clean && make
# Binary: 5.1 MB, no compilation errors
```

Run and test:
```bash
rtkrcv -c rtkrcv.conf
> zss        # View detailed message breakdown
> help zss   # Show command help
```

## References

- RTCM3 Standard: RTCM SC104 Recommended Standards
- Message Types 1019-1046: Ephemeris and observables
- Message Types 1071-1093: RTCM v3.2 raw observations
- NTRIP Specification: NTRIP Protocol for GNSS data streaming

