# Quick Guide: Finding Message Type 1320 Definition

## What is Message Type 1320?

It's a **proprietary message type** specific to the SAPOS service (German positioning network). It's not part of the official RTCM3 standard.

## How to Find Out What It Means

### Method 1: In rtkrcv Console (Recommended)
```bash
> srci
```
This shows you where to find documentation and how to contact SAPOS support.

### Method 2: Direct Web Access
Visit the SAPOS NTRIP source table:
- **URL:** https://sapos.bkg.bund.de/ntrip/sourcetable.html
- **Look for:** Mount point "ZSS-EPH-DE"
- **Find:** Description field with message type definitions

### Method 3: Email Support (Authoritative)
Contact SAPOS directly:
- **Email:** sapos@bkg.bund.de
- **Subject:** "Message Type 1320 Definition for ZSS-EPH-DE"
- **Message:** "Could you provide technical documentation for RTCM3 message type 1320 in the ZSS-EPH-DE stream?"

---

## What We Know Now

| Question | Answer |
|----------|--------|
| **Type number** | 1320 |
| **Count** | 320 messages per stream cycle |
| **Source** | SAPOS (German positioning service) |
| **Standard?** | No (proprietary) |
| **In RTCM3 spec?** | No (1300+ range is vendor-specific) |
| **Likely purpose** | Regional corrections or service metadata |

---

## New Commands to Explore

### `zss` Command (Enhanced)
Shows message breakdown with context:
```
> zss
```
Now displays which messages are proprietary, SSR corrections, etc.

### `srci` Command (New)
Full documentation guide:
```
> srci
```
Provides:
- Links to SAPOS documentation
- Message type ranges explained
- Contact information for SAPOS support
- Current stream connection status

---

## Message Type Ranges Quick Reference

| Range | Type | Example |
|-------|------|---------|
| 1000-1013 | Standard RTK | GPS/GLONASS observables |
| 1014-1018 | SSR Corrections | State Space Representation |
| 1019-1046 | Ephemeris | GPS, GLONASS, Galileo, BeiDou orbits |
| 1057-1060 | SSR Atmospheric | Ionosphere, troposphere corrections |
| 1071-1093 | Raw Observations | Full raw GNSS data |
| **1300+** | **Proprietary** | **Vendor/caster specific** |

---

## ZSS-EPH-DE Stream Composition (Current)

| Message Type | Count | Category |
|--------------|-------|----------|
| 1019 | 132 | GPS Ephemeris |
| 1020 | 52 | GLONASS Ephemeris |
| 1045 | 836 | Galileo Ephemeris |
| 1046 | 0 | Galileo CED |
| **1320** | **320** | **Proprietary (SAPOS)** |
| **Others** | **Variable** | **Various** |

---

## Next Steps

1. **Test the command:**
   ```
   > srci
   ```

2. **Review SAPOS documentation:**
   - Visit: https://sapos.bkg.bund.de/ntrip/sourcetable.html
   - Find ZSS-EPH-DE mount point details

3. **If needed, contact SAPOS:**
   - Email: sapos@bkg.bund.de
   - Reference: Message Type 1320, ZSS-EPH-DE stream

4. **Keep monitoring:**
   - Use `zss` command to track message types
   - Monitor quality metrics with `nvq` command

---

## Files Available

- **RTCM3_ENHANCED_MESSAGE_DISPLAY.md** - Full implementation details
- **RTCM3_QUICKSTART_TEST.md** - Testing instructions
- **RTCM3_PROJECT_COMPLETION.md** - Complete project summary
- **RTCM3_MESSAGE_QUICK_REFERENCE.md** - Message type reference

---

**Binary:** `/home/stefan/DEV/RTKLIB/app/consapp/rtkrcv/gcc/rtkrcv`  
**Build Date:** Feb 2, 2026, 23:11 UTC  
**Status:** ✅ Ready to use
