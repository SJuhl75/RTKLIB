# RTKLIB Built Binaries Reference

All executables are built with `make -j4` in the `build/` directory:
- **Console apps**: `build/app/consapp/`
- **Qt GUI apps**: `build/app/qtapp/`
- **Shared library**: `build/lib/librtklib.so`
- **Unit tests**: `build/test/utest/`

**Note**: After building, run `sudo make install` to install binaries to system paths (`/usr/local/bin/`) and access them directly from any terminal or VS Code task.

---

## Shared Library

**librtklib.so** (1.7MB)
- Core GNSS positioning library with full symbol exports
- Includes NeQuickG ionospheric model, SSR corrections, precise ephemeris
- Installed to `/usr/local/lib/` via `sudo make install`
- C API defined in [dab-api.h](dab-api.h) with callback model

---

## Console Applications

### rtkrcv
**Real-time GNSS Receiver & RTK Processing**

Main server for real-time positioning. Connects to GNSS receivers, processes corrections, outputs position/attitude in real-time.

```bash
rtkrcv -h                  # Show help
rtkrcv -c config.conf      # Run with configuration file
rtkrcv -o pos-out.pos      # Output positions
```

**Features**:
- Multi-constellation support (GPS, GLONASS, Galileo, BeiDou, etc.)
- Real-time RTK/PPP processing
- Chrony socket support for timing synchronization
- SSR corrections support

---

### rnx2rtkp
**RINEX to RTK Post-Processing**

Post-process RINEX observation and navigation files to generate precise positions.

```bash
rnx2rtkp -h                                    # Show help
rnx2rtkp -o result.pos rover.rnx nav.rnx      # Basic processing
rnx2rtkp -k config.ini -o result.pos *.rnx    # With config file
rnx2rtkp -m 1 -f 1 rover.rnx nav.rnx          # Fix-and-hold mode
```

**Common Flags**:
- `-m` : Positioning mode (0=single, 1=dgps, 2=kinematic, 3=static, 4=moving-baseline, 5=fixed, 6=ppp-kinematic, 7=ppp-static, 8=ppp-fixed)
- `-f` : Solution format (0=llh, 1=xyz, 2=enu)
- `-o` : Output file
- `-k` : Config file

---

### convbin
**Binary Observation Data Format Converter**

Converts between binary receiver formats (SEPT, UBIQX, SkyTraq, etc.) and RINEX.

```bash
convbin -h                          # Show help
convbin -r septentrio raw.bin       # SEPTENTRIO format to RINEX
convbin -d out/ binary.ubx          # u-blox UBX format
```

**Supported Formats**:
- Septentrio (SEPT)
- u-blox (UBX)
- Novatel (OEM)
- Trimble (DAT)
- Ashtech (STD)
- SkyTraq (SKY)
- And many others

---

### pos2kml
**Position to Google Earth KML Converter**

Converts position files (.pos, .out) to KML format for visualization in Google Earth.

```bash
pos2kml pos_file.pos               # Convert position file to KML
pos2kml -o output.kml pos_in.pos   # Specify output filename
```

**Usage**: Open resulting .kml file in Google Earth for trajectory/position visualization.

---

### str2str
**Stream Format Converter & NTRIP Distributor**

Real-time stream processing: receive corrections, convert formats, relay to multiple destinations.

```bash
str2str -h                                              # Show help
str2str -in ntrip://:Pass@caster.example.com:2101/MP0  # NTRIP client
str2str -out file://correction.out                     # Save to file
str2str -in rtcm3://localhost:10000 -out ntrip://:Pass@relay:2101/STREAM
```

**Protocol Support**:
- NTRIP (caster, client, relay)
- File-based (serial, network)
- TCP/UDP streams
- RTCM format conversion
- Raw observation/navigation data

---

## Qt GUI Applications

These can be launched from VS Code tasks or from the command line:

### rtkconv_qt
**RINEX Format Converter GUI**

Graphical interface for converting between receiver formats and RINEX observation/navigation files.

```bash
rtkconv_qt &
```

**Features**:
- Batch format conversion
- RINEX quality checking
- File filtering and merging
- Receiver type detection

---

### rtknavi_qt
**Real-time Navigation & Mapping Viewer**

Real-time position display with map background. Connect to rtkrcv server to see live positioning results.

```bash
rtknavi_qt &
```

**Features**:
- Real-time position tracking
- Map display (offline/online)
- Solution status visualization
- Satellite visibility plots

---

### rtkplot_qt
**Solution Plot Viewer**

Visualize post-processing results or real-time trajectories with comprehensive quality metrics.

```bash
rtkplot_qt result.pos &
```

**Features**:
- XY/3D trajectory plots
- Error ellipse visualization
- Solution statistics
- DOP (dilution of precision) graphs

---

### rtkpost_qt
**RINEX Post-Processing GUI**

Graphical interface for RTK/PPP post-processing with extensive configuration options.

```bash
rtkpost_qt &
```

**Features**:
- Multi-session processing
- Advanced filter configuration
- Partial ambiguity resolution
- Solution quality analysis

---

### rtkget_qt
**Precise Ephemeris & Correction Download Tool**

Download satellite orbits, clock corrections, and atmospheric data from public servers.

```bash
rtkget_qt &
```

**Supported Data**:
- Broadcast ephemeris
- Precise ephemeris (IGS, CNES, etc.)
- Clock corrections
- ERP (Earth rotation parameters)
- Bias/DCB corrections
- IONEX ionospheric maps

---

### rtklaunch_qt
**Application Launcher & Configuration Manager**

Central hub for launching all RTKLIB GUI applications and managing configurations.

```bash
rtklaunch_qt &
```

**Features**:
- One-click app launching
- Configuration templates
- Recent file management
- System status monitoring

---

### strsvr_qt
**Stream Server GUI Manager**

Web-based interface for managing str2str stream relay server instances.

```bash
strsvr_qt &
```

**Features**:
- Real-time stream monitoring
- Multiple stream relay management
- Traffic statistics
- Log file viewer

---

### srctblbrows_qt
**NTRIP Source Table Browser**

Browse and connect to public NTRIP casters to discover available correction streams.

```bash
srctblbrows_qt &
```

**Features**:
- NTRIP source table search
- Caster connectivity testing
- Network statistics
- Stream format validation

---

## Unit Tests

All tests located in `build/test/utest/`:

```bash
./t_matrix    # Matrix operations (LU decomposition, inverse, etc.)
./t_time      # Time conversion (JD, MJD, UTC, GPS time)
./t_coord     # Coordinate transformations (ECEF↔geodetic, frame rotation)
./t_rinex     # RINEX file I/O and parsing
./t_lambda    # Integer ambiguity resolution (LAMBDA algorithm)
./t_atmos     # Atmospheric corrections (NeQuickG, Klobuchar, etc.)
./t_misc      # Miscellaneous utilities (matrix, string, date functions)
./t_preceph   # Precise ephemeris handling (SP3, CLK formats)
./t_gloeph    # GLONASS ephemeris processing
./t_geoid     # Geoid height computation (EGM96, EGM2008)
./t_ppp       # PPP (Precise Point Positioning) algorithm
./t_ionex     # IONEX ionospheric map handling
./t_tle       # TLE satellite data processing
```

**Run all tests**:
```bash
cd build && ctest --output-on-failure
```

---

## Quick Start Commands

### Build Fresh
```bash
cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j4
sudo make install
```

### Run Real-time Server with GUI
```bash
# Terminal 1: Start real-time processor
rtkrcv -c myconfig.conf

# Terminal 2 (or use VS Code task): Launch navigator
rtknavi_qt &
```

### Post-process RINEX Files
```bash
rnx2rtkp -m 1 -o results.pos rover.rnx nav.rnx
rtkplot_qt results.pos &  # Visualize results
```

### Download Corrections & Convert
```bash
rtkget_qt &        # Download ephemeris/corrections
rtkconv_qt &       # Convert receiver data to RINEX
```

### Stream Management
```bash
# Relay NTRIP stream from public caster
str2str -in "ntrip://:password@caster:2101/stream" \
        -out "ntrip://:password@myserver:2101/relayed"
```

---

## Installation

All binaries are installed to system paths via:
```bash
cd build
sudo make install
# Installs to /usr/local/bin/ (console apps, Qt GUIs)
#           /usr/local/lib/ (librtklib.so)
#           /usr/local/include/ (headers)
```

Verify installation:
```bash
which rtkrcv
ldd /usr/local/lib/librtklib.so | grep nequick
```

---

## Symbol Verification

Verify all required symbols are exported from the shared library:
```bash
nm -D /usr/local/lib/librtklib.so | grep -E "galioncorr|ionssr|vincenty"
# Should show 'T' (text/code) with EXPORT visibility
```

---

## Related Documentation

- [BUILD_ISSUES.md](BUILD_ISSUES.md) - Build system restoration details
- [README.precision](README.precision) - 2026 Edition features
- [README.md](README.md) - API documentation and examples
- Source code comments in `src/` subdirectory

---

## Configuration Files

Default configuration templates located in `data/config/`:
```bash
ls -la data/config/
# Contains .conf templates for different use cases
# Copy and customize for your application
```

---

**Last Updated**: January 18, 2026
**Build Status**: ✅ 100% Complete (26 targets, 0 errors, 0 warnings)
