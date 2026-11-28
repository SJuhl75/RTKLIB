# Qt GUI Trace Additions for Debugging

## Overview
Comprehensive trace statements have been added to the Qt GUI (rtknavi_qt) to help debug why the server doesn't start gathering position data after entering input stream details.

## Trace Levels
- Level 1: Errors and critical success messages (e.g., "GUI: SUCCESS - RTK server started successfully")
- Level 2: GUI button clicks and stream configuration  
- Level 3: Server state updates and data flow
- Level 4: Detailed loop operations

## Added Trace Points

### GUI Initialization & Dialogs
- **showEvent()**: "GUI: showEvent - MainWindow displayed"
- **startServer()**: "GUI: startServer button clicked" + stream type/path/format info
- **stopServer()**: "GUI: stopServer button clicked"
- **showInputStreamDialog()**: "GUI: showInputStreamDialog - user configuring input stream"
- **showOutputStreamDialog()**: "GUI: showOutputStreamDialog - user configuring output streams"
- **showLogStreamDialog()**: "GUI: showLogStreamDialog - user configuring log streams"
- **showOptionsDialog()**: "GUI: showOptionsDialog - user opening options dialog"

### Server Initialization
- **serverStart() setup phase**: 
  - "GUI: serverStart() - preparing RTK server initialization"
  - "GUI: Stream configuration: rover_enabled=%d type=%d, base_enabled=%d type=%d, corr_enabled=%d type=%d"
  - "GUI: Stream[%d] type=%d path=%s" (for each of 8 streams)

### Server Start
- **Before rtksvrstart**: "GUI: Calling rtksvrstart with cycle=%d, buffsize=%d, navSelect=%d"
- **On Success**: "GUI: SUCCESS - RTK server started successfully"
- **On Failure**: "GUI: ERROR - rtksvrstart failed: %s" (with error message)

### Running Server
- **updateServer() periodic**: "GUI: updateServer - state=%d, nsol=%d, nb_rov=%d, nb_base=%d, sat=%d"
  - Printed every 10 cycles to avoid spam

## How to Use

### Option 1: Via Console
Run the console app to see initialization traces:
```bash
printf "restart\nexit\n" | /home/stefan/DEV/RTKLIB/bin/rtkrcv -p 0 2>&1 | grep "GUI:"
```

### Option 2: Via Qt App with Log File
The Qt app will write traces to a file specified in its options dialog. You can monitor:
```bash
tail -f rtknavi_qt_*.trace | grep "GUI:"
```

### Option 3: Check Built Binary
```bash
strings /home/stefan/DEV/RTKLIB/bin/rtknavi_qt | grep "GUI:" | head -20
```

## Expected Trace Flow

When user starts the server, you should see:
1. "GUI: startServer button clicked"
2. "GUI: serverStart() - preparing RTK server initialization"
3. "GUI: Stream configuration: ..." (showing what was configured)
4. "GUI: Stream[0] type=..." for each stream
5. "GUI: Calling rtksvrstart with ..."
6. Either:
   - "GUI: SUCCESS - RTK server started successfully" (good!)
   - "GUI: ERROR - rtksvrstart failed: [error message]" (problem!)
7. If successful: "GUI: updateServer - state=1, ..." (periodic updates)

## Build Date
Qt app rebuilt: 2026-01-18 at compilation time
