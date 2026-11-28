# Quick Start: Test the Message Type Enumeration

## 🚀 Quick Test (5 minutes)

### Step 1: Start rtkrcv with ZSS Stream
```bash
cd /home/stefan/DEV/RTKLIB/app/consapp/rtkrcv/gcc
./rtkrcv -c ../../../../../../rtkrcv.conf.local
```

### Step 2: Wait for Connection
- Look for console output showing "Stream connected" or similar
- Allow 30-60 seconds for messages to accumulate
- You should see RTCM3 message counts increasing

### Step 3: Run ZSS Status Command
```
> zss
```

### Step 4: Observe Output

**You should see sections like:**

```
Connected: Yes

  Ephemeris Messages (RTCM 3 broadcast):
    1019 - GPS Ephemeris         :    132
    1020 - GLONASS Ephemeris     :     52
    1045 - Galileo Ephemeris     :    836
    1046 - Galileo Ephemeris CED :      0

  RTK Observables (RTCM 3.0):
    [details if present]

  Reference Station Info:
    [details if present]

  Raw Observations:
    [details if present]

  Other Message Types:
    Message Type 1014: 120 messages
    Message Type 1021: 435 messages
    Message Type 1057: 85 messages
```

**Key Improvement:**
- ✅ BEFORE: "Other RTCM3 Messages: 640" (no details)
- ✅ AFTER: Individual message type numbers with counts

---

## 🔍 What to Look For

### Success Indicators
- [ ] "Other Message Types:" section appears
- [ ] Individual message type numbers are shown (e.g., 1014, 1021, 1057)
- [ ] Each has a non-zero count
- [ ] Sum of individual types equals original "640" aggregate

### Example Expected Output
```
Other Message Types:
  Message Type 1014: 120 messages
  Message Type 1021: 435 messages
  Message Type 1057: 85 messages
```
(Total: 120 + 435 + 85 = 640 ✓)

---

## 📊 Interpreting Message Types

### Common Message Types You Might See

| Type | Name | Description |
|------|------|-------------|
| 1001-1004 | RTK Observables | GPS RTK positioning data |
| 1005-1008 | Reference Station | Base station coordinates |
| 1009-1012 | GLONASS RTK | GLONASS positioning data |
| 1013 | System Parameters | Network RTK parameters |
| 1014-1018 | SSR Corrections | State Space Representation |
| 1019 | GPS Ephemeris | GPS satellite orbits |
| 1020 | GLONASS Ephemeris | GLONASS satellite orbits |
| 1021-1029 | Network RTK | Regional network corrections |
| 1030 | Network Geometric | Geometric corrections |
| 1033 | Network Control | Network control message |
| 1042 | BeiDou Ephemeris | BeiDou satellite orbits |
| 1045 | Galileo Ephemeris | Galileo satellite orbits |
| 1046 | Galileo Ephemeris (CED) | Galileo CED data |
| 1057-1058 | SSR Messages | Atmospheric corrections |
| 1071-1076 | GPS Raw Data | Full GPS raw observations |
| 1081-1083 | Galileo Raw | Full Galileo observations |
| 1091-1093 | BeiDou Raw | Full BeiDou observations |

### Example Stream Composition
For the ZSS-EPH-DE stream from caster.gepos.sapos.de:

```
Message Type 1019 (GPS Eph)     :    132  ← GPS satellite orbits
Message Type 1020 (GLONASS Eph) :     52  ← GLONASS satellite orbits
Message Type 1045 (Galileo)     :    836  ← Galileo satellite orbits
Message Type 1046 (Galileo CED) :      0  ← Galileo correction data
Message Type 1057 (SSR)         :     85  ← Atmospheric corrections
[Total seen]
```

---

## ⚠️ Troubleshooting

### Issue: Still Seeing Aggregate Count
**Problem:** Output shows "Other RTCM3 Messages: 640" without enumeration
**Solution:**
1. Verify the binary was rebuilt: `ls -lh /home/stefan/DEV/RTKLIB/app/consapp/rtkrcv/gcc/rtkrcv`
2. Check the date: Should be Feb 2, 2024, 23:00+
3. Rebuild if needed:
   ```bash
   cd /home/stefan/DEV/RTKLIB/app/consapp/rtkrcv/gcc
   make clean && make
   ```

### Issue: No "Other Message Types" Section
**Problem:** ZSS output ends without "Other Message Types" section
**Solution:**
- This is normal if there are no untracked message types
- Check that the stream is sending diverse message types
- Try a different NTRIP stream or location

### Issue: "Permission denied" Running rtkrcv
**Problem:** Cannot run binary
**Solution:**
```bash
chmod +x /home/stefan/DEV/RTKLIB/app/consapp/rtkrcv/gcc/rtkrcv
```

### Issue: Stream Never Connects
**Problem:** "Stream connected: No" after waiting
**Solution:**
1. Verify internet connection
2. Check NTRIP caster is reachable:
   ```bash
   ping caster.gepos.sapos.de
   ```
3. Verify credentials in rtkrcv.conf.local
4. Try alternative stream or caster

---

## 🎯 Expected Files & Locations

| File | Location | Status |
|------|----------|--------|
| Binary | `/home/stefan/DEV/RTKLIB/app/consapp/rtkrcv/gcc/rtkrcv` | ✅ Ready |
| Config | `/home/stefan/DEV/RTKLIB/rtkrcv.conf.local` | ✅ Configured |
| Source | `/home/stefan/DEV/RTKLIB/app/consapp/rtkrcv/ntrip_eph_monitor.c` | ✅ Updated |
| Header | `/home/stefan/DEV/RTKLIB/app/consapp/rtkrcv/ntrip_eph_monitor.h` | ✅ Updated |
| Display | `/home/stefan/DEV/RTKLIB/app/consapp/rtkrcv/rtkrcv.c` | ✅ Updated |

---

## 📝 Recording Test Results

### Test Checklist
```
Date/Time: ___________________
Stream: ZSS-EPH-DE from caster.gepos.sapos.de:2101
Connection: ☐ Connected  ☐ Failed
Stream Duration: _______ seconds

Output Verification:
☐ Ephemeris messages shown with counts
☐ RTK observables section (if present)
☐ Reference station info (if present)
☐ Raw observations (if present)
☐ "Other Message Types" section present
☐ Individual message type numbers visible
☐ Counts are positive integers

Message Types Found in "Other":
  Type: ______  Count: ______
  Type: ______  Count: ______
  Type: ______  Count: ______

Test Result: ☐ PASS  ☐ FAIL

Notes:
___________________________________________
```

---

## 🔧 Configuration Notes

### Current rtkrcv.conf.local Settings
```
# NTRIP caster configuration
ntrip  1  caster.gepos.sapos.de:2101
ntrip-stream  ZSS-EPH-DE
ntrip-user  <credentials>

# Message display
format  1  # Standard format
```

### To Use Different Stream
Edit `/home/stefan/DEV/RTKLIB/rtkrcv.conf.local` and modify:
```
ntrip-stream  <STREAM_NAME>
```

### Common Alternative Streams
- `SAPOS-REAL` - Real-time correction stream
- `EPH-DE` - German ephemeris only
- `CLK-DE` - Clock correction stream

---

## 📚 Related Documentation

For detailed information, see:
- [Code Changes](RTCM3_CODE_CHANGES.md) - Exact modifications
- [Implementation Details](RTCM3_ENUMERATION_IMPLEMENTATION.md) - Technical architecture
- [Quick Reference](RTCM3_MESSAGE_QUICK_REFERENCE.md) - Message type catalog
- [Completion Summary](RTCM3_PROJECT_COMPLETION.md) - Full status report

---

**Last Updated:** February 2, 2024, 23:02 UTC  
**Status:** ✅ Ready for Testing  
**Binary Version:** rtkrcv v2.4.3 (5.1 MB)
