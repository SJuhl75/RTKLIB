# RTCM3 Message Categories - Quick Reference

## Ephemeris Messages (Satellite Position/Clock)

| Message | Type | Count | Purpose |
|---------|------|-------|---------|
| 1019 | GPS | Variable | GPS orbit and clock corrections |
| 1020 | GLONASS | Variable | GLONASS-specific ephemeris |
| 1042 | BeiDou | Variable | BeiDou constellation data |
| 1045 | Galileo | Variable | Galileo orbit and clock |
| 1046 | Galileo CED | Variable | Galileo Clock & Ephemeris Data |

**Typical Rate**: 1-10 messages/satellite/minute  
**Use**: PPP (Precise Point Positioning), precise navigation

---

## RTK Observables (Raw Measurements)

### GPS
| Message | Type | Use |
|---------|------|-----|
| 1001 | GPS RTK | Basic raw observation data |
| 1002 | GPS Extended RTK | Enhanced observation data |
| 1003 | GPS Network RTK | Multiple reference stations |
| 1004 | GPS Network Extended | Multiple refs + enhanced |

### GLONASS
| Message | Type | Use |
|---------|------|-----|
| 1009 | GLONASS RTK | Basic GLONASS observations |
| 1010 | GLONASS Extended RTK | Enhanced GLONASS data |
| 1011 | GLONASS Network RTK | Network GLONASS observables |
| 1012 | GLONASS Network Extended | Network enhanced GLONASS |

**Typical Rate**: 1-10 Hz (frequency varies)  
**Use**: Centimeter-level RTK positioning

---

## Reference Station Information

| Message | Type | Frequency | Purpose |
|---------|------|-----------|---------|
| 1005 | Station Position | Periodic (1/min typical) | Reference station coordinates |
| 1006 | Station Pos + Height | Periodic | Station position with ellipsoid height |
| 1007 | Antenna Descriptor | Periodic | Physical antenna type/model |
| 1008 | Antenna Record | Periodic | Extended antenna information |
| 1013 | System Parameters | Periodic | Leap seconds, system info |
| 1030 | Network RTK GPS | Periodic | Network correction parameters |
| 1033 | Network RTK GPS Control | Periodic | Network control message |

**Typical Rate**: 1-2 messages/hour (updated infrequently)  
**Essential For**: RTK to work (1005/1006 must be present)

---

## Raw Observation Data (RTCM 3.2)

### GPS Raw Data
| Message | Type | Data |
|---------|------|------|
| 1071 | GPS Full Raw | Complete raw observations |
| 1072 | GPS Extended | Extended observation data |
| 1073 | GPS Signal | Signal-specific data |

### GLONASS Raw Data
| Message | Type | Data |
|---------|------|------|
| 1074 | GLONASS Full Raw | Complete GLONASS observations |
| 1075 | GLONASS Extended | Extended GLONASS observations |
| 1076 | GLONASS Signal | GLONASS signal data |

### Galileo Raw Data
| Message | Type | Data |
|---------|------|------|
| 1081 | Galileo Full Raw | Complete Galileo observations |
| 1082 | Galileo Extended | Extended Galileo observations |
| 1083 | Galileo Signal | Galileo signal data |

### BeiDou Raw Data
| Message | Type | Data |
|---------|------|------|
| 1091 | BeiDou Full Raw | Complete BeiDou observations |
| 1092 | BeiDou Extended | Extended BeiDou observations |
| 1093 | BeiDou Signal | BeiDou signal data |

**Typical Rate**: Variable (may be sparse if not primary)  
**Use**: Research, post-processing, multi-constellation analysis

---

## Stream Type Identification

### Pure Ephemeris Stream (ZSS-EPH-DE Typical)
```
Ephemeris Messages:    ✓ HIGH (thousands/min)
RTK Observables:       ✗ ZERO
Reference Station:     ✗ ZERO
Raw Observation:       ✗ ZERO
Other:                 ? Minimal

→ Stream Purpose: Precise Point Positioning
→ Message Mix: ~100% ephemeris
```

### Mixed Ephemeris + RTK
```
Ephemeris Messages:    ✓ MEDIUM (hundreds/min)
RTK Observables:       ✓ MEDIUM (hundreds/min)
Reference Station:     ✓ YES (1005/1006)
Raw Observation:       ✗ ZERO
Other:                 ? Minimal

→ Stream Purpose: Real-time RTK + PPP Backup
→ Message Mix: 50% eph, 50% obs, ~1% ref
```

### Complete Observation Stream
```
Ephemeris Messages:    ✓ LOW or ZERO
RTK Observables:       ✗ ZERO
Reference Station:     ✓ YES (reference info)
Raw Observation:       ✓ HIGH (dominant)
Other:                 ? Variable

→ Stream Purpose: Full Observation Archive
→ Message Mix: 80%+ raw obs, ~20% support
```

---

## Diagnostic Guide

### Problem: "No RTK corrections"
**Check**:
- 1001-1004 (GPS RTK): Present? Non-zero?
- 1009-1012 (GLONASS RTK): Present? Non-zero?
- 1005/1006 (Reference Station): Present and non-zero?

**If**:
- ✓ All present → Check receiver configuration
- ✗ Missing 1005/1006 → Stream doesn't include reference → Can't do RTK
- ✗ Missing observables → Stream is ephemeris-only → Switch to PPP mode

### Problem: "Positioning quality poor"
**Check**:
- 1019/1020/1045/1046: Counts increasing?
- Ephemeris Quality: Percentage stable?

**If**:
- ✓ Increasing, stable → Issue elsewhere
- ✗ Stalled or decreasing → Ephemeris stream interrupted
- ✗ Quality drops → Outdated ephemeris being received

### Problem: "Specific GNSS system missing"
**Check**:
- GPS: 1019 present?
- GLONASS: 1020 present?
- Galileo: 1045 or 1046 present?
- BeiDou: 1042 present?

**If**:
- ✗ Missing: Check if satellite system in service at your location
- ✗ Zero count: NTRIP stream may not include that system

### Problem: "Stream data usage unexpectedly high"
**Check**:
- Are 1071-1093 (raw obs) present?
- Message counts for each type

**If**:
- ✓ 1071-1093 present → Raw obs significantly larger than ephemeris
- ✗ Check if intentional (research) or misconfiguration

---

## Message Statistics

### Typical ZSS-EPH-DE Stream (30-minute sample)
```
Ephemeris:            13,500 messages  (99.8%)
Other:                   20 messages   (0.2%)

Breakdown by system:
  GPS (1019):         ~4,000 messages
  GLONASS (1020):     ~1,500 messages
  Galileo (1045/46):  ~8,000 messages
  BeiDou (1042):      ~0 (may not be included)
```

### Typical Mixed RTK Stream (30-minute sample)
```
Ephemeris:             3,000 messages  (20%)
RTK Observables:      12,000 messages  (80%)
Reference Station:        50 messages  (<1%)
Raw Observation:           0 messages  (0%)
Other:                    10 messages  (<1%)
```

### Typical Archive/Research Stream (1-hour sample)
```
Ephemeris:              500 messages   (2%)
RTK Observables:          0 messages   (0%)
Reference Station:       50 messages   (<1%)
Raw Observation:      24,000 messages  (97%)
Other:                  100 messages   (1%)
```

---

## Performance Implications

### Bandwidth Per System Per Second

| Message | Typical Size | Rate (Hz) | Bandwidth |
|---------|--------------|-----------|-----------|
| 1019 (GPS) | ~80 bytes | 0.1 | 8 bps |
| 1020 (GLONASS) | ~80 bytes | 0.1 | 8 bps |
| 1045 (Galileo) | ~80 bytes | 0.1 | 8 bps |
| 1001-1004 (RTK GPS) | ~100 bytes | 1 | 100-800 bps |
| 1009-1012 (RTK GLONASS) | ~100 bytes | 1 | 100-800 bps |
| 1071-1073 (GPS Raw) | ~400 bytes | 1 | 400-3200 bps |

**Estimates**: Rough, actual varies by configuration

---

## Monitoring Command

```bash
# Get current ZSS status with message breakdown
rtkrcv -c config.conf
> zss

# Expected output shows:
# - Message type counts
# - Organized by category
# - Only non-zero types displayed
# - "Other" count for unknown types
```

---

## Integration Examples

### Check if RTK data available
```bash
zss_output=$(echo "> zss" | nc localhost 18001)
grep -q "1005.*[0-9]" <<< "$zss_output" && echo "RTK ready" || echo "RTK not ready"
```

### Get ephemeris message count
```bash
zss_output=$(echo "> zss" | nc localhost 18001)
eph_count=$(grep "1019" <<< "$zss_output" | awk '{print $NF}')
```

### Monitor stream health (trending)
```bash
#!/bin/bash
while true; do
    zss_output=$(echo "> zss" | nc localhost 18001)
    timestamp=$(date '+%Y-%m-%d %H:%M:%S')
    total=$(grep "Total Messages" <<< "$zss_output" | awk '{print $NF}')
    echo "$timestamp: $total total messages"
    sleep 60
done
```

---

## References

- **RTCM SC104**: Radio Technical Commission for Maritime Services
- **NTRIP Caster**: Standards for streaming GNSS corrections
- **Message Format Details**: RTCM 3.0 and 3.2 specifications
- **System Documentation**: Consult stream provider for exact message set

