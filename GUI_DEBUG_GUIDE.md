# Qt GUI Debug Guide - Trace Output

## Summary
**16 comprehensive trace statements** have been added to the Qt GUI (`rtknavi_qt`) to help diagnose why the server doesn't start gathering position data.

## What Was Added

### Initialization & User Interactions
1. **GUI: showEvent - MainWindow displayed** - When window appears
2. **GUI: showInputStreamDialog - user configuring input stream** - When user clicks input stream button
3. **GUI: showOutputStreamDialog - user configuring output streams** - When user clicks output stream button  
4. **GUI: showLogStreamDialog - user configuring log streams** - When user clicks log stream button
5. **GUI: showOptionsDialog - user opening options dialog** - When user clicks options

### Start/Stop Operations
6. **GUI: startServer button clicked** - User clicked Start button
7. **GUI: Input stream type=%d, path=%s, format=%d** - Shows stream configuration
8. **GUI: Calling serverStart()...** - About to initialize server
9. **GUI: stopServer button clicked** - User clicked Stop button

### Server Initialization Details
10. **GUI: serverStart() - preparing RTK server initialization** - Server initialization phase starting
11. **GUI: Stream configuration: rover_enabled=%d type=%d, base_enabled=%d type=%d, corr_enabled=%d type=%d** - Shows enabled streams
12. **GUI: Stream[%d] type=%d path=%s** - Details for each of 8 streams (8 trace points)

### Critical Server Start Point
13. **GUI: Calling rtksvrstart with cycle=%d, buffsize=%d, navSelect=%d** - Just before calling library function
14. **GUI: SUCCESS - RTK server started successfully** - Server started (should see this!)
15. **GUI: ERROR - rtksvrstart failed: %s** - Server start failed with error message

### Running Server Monitoring
16. **GUI: updateServer - state=%d, nsol=%d, nb_rov=%d, nb_base=%d, sat=%d** - Periodic updates (every 10 cycles)

## How to Debug

### Step 1: Enable Tracing in Qt App
Open the Qt app and go to **Options → Trace**:
- Set **Trace Level** to `2` or higher (2=info, 3=debug, 4=verbose)
- Set **Trace File** to e.g. `/tmp/rtknavi_qt.trace`
- Click **OK**

### Step 2: Reproduce the Issue
1. Click **Streams** → **Input Streams**
2. Configure your input stream (e.g., TCP client to 192.168.178.48:5001, UBX format)
3. Click **OK**
4. Click **Start** button

### Step 3: Check the Trace File
```bash
# Watch trace file in real-time
tail -f /tmp/rtknavi_qt.trace | grep "GUI:"

# Or after running, check full file
grep "GUI:" /tmp/rtknavi_qt.trace
```

## Expected Output - Success Case

```
GUI: startServer button clicked
GUI: Input stream type=2, path=192.168.178.48:5001, format=4
GUI: Calling serverStart()...
GUI: serverStart() - preparing RTK server initialization
GUI: Stream configuration: rover_enabled=1 type=2, base_enabled=0 type=0, corr_enabled=0 type=0
GUI: Stream[0] type=4 path=192.168.178.48:5001
GUI: Stream[1] type=0 path=
GUI: Stream[2] type=0 path=
...
GUI: Calling rtksvrstart with cycle=100, buffsize=32768, navSelect=0
GUI: SUCCESS - RTK server started successfully
GUI: updateServer - state=1, nsol=0, nb_rov=0, nb_base=0, sat=0
GUI: updateServer - state=1, nsol=0, nb_rov=240, nb_base=0, sat=24
GUI: updateServer - state=1, nsol=1, nb_rov=480, nb_base=0, sat=24
```

## Expected Output - Failure Case

```
GUI: startServer button clicked
GUI: Input stream type=2, path=192.168.178.48:5001, format=4
GUI: Calling serverStart()...
GUI: serverStart() - preparing RTK server initialization
...
GUI: Calling rtksvrstart with cycle=100, buffsize=32768, navSelect=0
GUI: ERROR - rtksvrstart failed: connection timeout
```

## Comparison with Console App

Console app also has these traces (subset shown):
```bash
printf "set inpstr1-type tcpcli\nset inpstr1-path 192.168.178.48:5001\nset inpstr1-format ubx\nrestart\nexit\n" | \
  /home/stefan/DEV/RTKLIB/bin/rtkrcv -p 0 2>&1 | grep -E "init_raw|init_rtcm|rtk server"
```

## Trace Levels Reference

| Level | Description | Use For |
|-------|-------------|---------|
| 0 | Off | Production (no output) |
| 1 | Error | Only critical errors + success messages |
| 2 | Warning | GUI interactions + errors (recommended for debugging) |
| 3 | Info | Server state + GUI interactions |
| 4 | Debug | Everything including loops |

## Files Modified

- `/home/stefan/DEV/RTKLIB/app/qtapp/rtknavi_qt/navimain.cpp` - Added 16 trace points
- Binary rebuilt: `/home/stefan/DEV/RTKLIB/bin/rtknavi_qt`

## Quick Diagnostic Commands

```bash
# Verify traces are in the binary
strings /home/stefan/DEV/RTKLIB/bin/rtknavi_qt | grep "GUI:" | wc -l

# List all GUI traces
strings /home/stefan/DEV/RTKLIB/bin/rtknavi_qt | grep "GUI:"

# Check binary size/timestamp
ls -lh /home/stefan/DEV/RTKLIB/bin/rtknavi_qt

# Compare with console app
/home/stefan/DEV/RTKLIB/bin/rtkrcv -h 2>&1 | head -5
```

## Interpretation Guide

| Observation | Meaning | Next Step |
|-------------|---------|-----------|
| No traces appear | Trace level not set high enough | Increase trace level in Options |
| Stops at "Calling serverStart()..." | Function not being called | Check GUI threading |
| Stops at "Calling rtksvrstart..." | Library call blocked | Check network connectivity |
| "ERROR - rtksvrstart failed" | Library returned error | Check error message in trace |
| "SUCCESS - RTK server started" but no data | Server running but no input | Check stream path/connectivity |
| "updateServer" shows state=0 | Server stopped | Check why it stopped (status command?) |
| "updateServer" shows state=1 but nsol=0 | No solutions yet | Normal, wait for convergence |
| "updateServer" shows ns=0 satellites | No position lock | Check receiver signal quality |

## Contact Points in Code

If traces don't appear where expected, check:
1. **startServer()** (line ~455) - Button click handler
2. **serverStart()** (line ~1122) - Initialization logic
3. **rtksvrstart()** call (line ~1243) - Library interface
4. **updateServer()** (line ~1364) - Periodic callback

## Next Steps

Run the Qt app with these traces enabled and share the output showing what happens when you click **Start**. This will reveal:
- Whether the start button is being clicked
- What stream configuration is being used
- Whether rtksvrstart succeeds or fails
- If server is running but getting no data

---
Build Date: 2026-01-18
