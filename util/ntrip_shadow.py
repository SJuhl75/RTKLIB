#!/usr/bin/env python3
"""
NTRIP Shadow Ephemeris Lookup

Connects to ZSS-EPH-DE NTRIP stream and compares ephemeris data
with RTKLIB's active session for debugging.

Usage:
    ./ntrip_shadow.py localhost:2103/VRS
    ./ntrip_shadow.py caster.gepos.sapos.de:2101/ZSS-EPH-DE
"""

import sys
import time
import threading
import struct
from datetime import datetime, timedelta
from pathlib import Path

# Add SSRZ demo to path for RTCM3 decoder
sys.path.insert(0, str(Path(__file__).parent.parent.parent / 'Geopp-SSRZ-Python-Demo' / 'src'))

try:
    from ntrip_ephemeris_stream import NTRIPEphemerisStream
    from ntrip_ephemeris_client import RTCM3EphemerisParser, BitStreamReader
except ImportError as e:
    print(f"ERROR: Could not import ephemeris modules: {e}")
    print("Make sure SSRZ demo is available")
    sys.exit(1)

class NTRIPShadowMonitor:
    """Monitor NTRIP ephemeris and compare with RTKLIB nav file"""
    
    def __init__(self, ntrip_url):
        self.ntrip_url = ntrip_url
        self.stream = None
        self.eph_ntrip = {}  # {sat_id: eph_dict}
        self.lock = threading.Lock()
        self.running = False
        self.last_update = {}
        
    def connect(self):
        """Connect to NTRIP ephemeris stream"""
        print(f"[NTRIP-SHADOW] Connecting to {self.ntrip_url}...")
        
        # Parse URL to extract components
        if '://' in self.ntrip_url:
            url = self.ntrip_url
        else:
            url = f'ntrip://{self.ntrip_url}'
        
        try:
            self.stream = NTRIPEphemerisStream(url)
            print(f"[NTRIP-SHADOW] ✓ Connected")
            return True
        except Exception as e:
            print(f"[NTRIP-SHADOW] ✗ Connection failed: {e}")
            return False
    
    def monitor_stream(self):
        """Monitor NTRIP stream for ephemeris updates"""
        print("[NTRIP-SHADOW] Starting stream monitor...")
        self.running = True
        
        while self.running:
            try:
                # The stream automatically updates ephemeris in decoder
                with self.lock:
                    # Copy ephemeris from decoder
                    if hasattr(self.stream.decoder, 'gps_ephs'):
                        self.eph_ntrip['GPS'] = self.stream.decoder.gps_ephs.copy()
                    if hasattr(self.stream.decoder, 'glonass_ephs'):
                        self.eph_ntrip['GLONASS'] = self.stream.decoder.glonass_ephs.copy()
                    if hasattr(self.stream.decoder, 'galileo_ephs'):
                        self.eph_ntrip['Galileo'] = self.stream.decoder.galileo_ephs.copy()
                
                time.sleep(1)
            except Exception as e:
                print(f"[NTRIP-SHADOW] Stream error: {e}")
                time.sleep(5)
    
    def format_time(self, toe, week):
        """Convert GPS time to HH:MM:SS format"""
        hours = int(toe // 3600)
        minutes = int((toe % 3600) // 60)
        seconds = int(toe % 60)
        return f"{hours:02d}:{minutes:02d}:{seconds:02d}"
    
    def compare_with_rtklib(self, rtklib_nav_file):
        """Compare NTRIP ephemeris with RTKLIB nav file"""
        
        if not Path(rtklib_nav_file).exists():
            print(f"[COMPARE] NAV file not found: {rtklib_nav_file}")
            return
        
        print(f"\n[COMPARE] Loading RTKLIB NAV from {rtklib_nav_file}")
        
        try:
            # Parse RTKLIB nav file (simple format)
            rtklib_eph = {}
            
            with open(rtklib_nav_file, 'r') as f:
                for line in f:
                    line = line.strip()
                    if not line or line.startswith('*'):
                        continue
                    
                    # Simple parsing - just extract satellite ID and timestamps
                    parts = line.split()
                    if len(parts) >= 3 and parts[0].startswith('G'):
                        sat_id = int(parts[0][1:])
                        # Format: G02 OK 20 20 0 0 000 2026/02/01 20:00:00 ...
                        if len(parts) >= 9:
                            try:
                                toe_str = f"{parts[7]} {parts[8]}"
                                # Parse "2026/02/01 20:00:00"
                                toe_dt = datetime.strptime(toe_str, "%Y/%m/%d %H:%M:%S")
                                # Convert to seconds since Monday of current week
                                weekday = toe_dt.weekday()  # 0=Monday
                                toe_sow = (weekday * 86400 + 
                                          toe_dt.hour * 3600 + 
                                          toe_dt.minute * 60 + 
                                          toe_dt.second)
                                
                                rtklib_eph[sat_id] = {
                                    'toe': toe_sow,
                                    'toe_str': toe_str,
                                    'status': parts[1]
                                }
                            except:
                                pass
        except Exception as e:
            print(f"[COMPARE] Error reading NAV file: {e}")
            return
        
        # Now compare
        print(f"\n[COMPARE] Comparing {len(rtklib_eph)} RTKLIB satellites with NTRIP stream...\n")
        
        with self.lock:
            ntrip_gps = self.eph_ntrip.get('GPS', {})
        
        for sat_id in sorted(set(list(rtklib_eph.keys()) + list(ntrip_gps.keys()))):
            print(f"\n[G{sat_id:02d}]")
            
            if sat_id in rtklib_eph:
                rtklib_data = rtklib_eph[sat_id]
                print(f"  RTKLIB:  toe={self.format_time(rtklib_data['toe'], 0)} "
                      f"({rtklib_data['toe_str']}) status={rtklib_data['status']}")
            else:
                print(f"  RTKLIB:  NOT FOUND")
            
            if sat_id in ntrip_gps:
                ntrip_data = ntrip_gps[sat_id]
                toe = ntrip_data.get('toe', 0)
                week = ntrip_data.get('week', 0)
                print(f"  NTRIP:   toe={self.format_time(toe, week)} "
                      f"(week={week}) af0={ntrip_data.get('af0', 0):.2e}")
                
                # Calculate age
                age_hours = (604800 - toe) / 3600.0
                print(f"           Age: {age_hours:.1f} hours")
            else:
                print(f"  NTRIP:   NOT FOUND")
            
            # Compare
            if sat_id in rtklib_eph and sat_id in ntrip_gps:
                rtklib_toe = rtklib_eph[sat_id]['toe']
                ntrip_toe = ntrip_gps[sat_id].get('toe', 0)
                diff = abs(rtklib_toe - ntrip_toe)
                
                if diff < 1:
                    print(f"  ✓ MATCH (diff={diff:.0f}s)")
                else:
                    print(f"  ⚠ MISMATCH (diff={diff:.0f}s)")
    
    def run_interactive(self):
        """Run interactive monitoring"""
        
        print("\n[NTRIP-SHADOW] Interactive Commands:")
        print("  n      - Show NTRIP ephemeris summary")
        print("  c FILE - Compare with RTKLIB nav file")
        print("  q      - Quit")
        print()
        
        while self.running:
            try:
                cmd = input("> ").strip().lower()
                
                if cmd == 'q':
                    self.running = False
                    break
                elif cmd == 'n':
                    self.show_ntrip_summary()
                elif cmd.startswith('c '):
                    nav_file = cmd[2:].strip()
                    self.compare_with_rtklib(nav_file)
                else:
                    print("Unknown command")
            except KeyboardInterrupt:
                self.running = False
                break
            except Exception as e:
                print(f"Error: {e}")
    
    def show_ntrip_summary(self):
        """Show summary of NTRIP ephemeris"""
        with self.lock:
            gps = self.eph_ntrip.get('GPS', {})
            glo = self.eph_ntrip.get('GLONASS', {})
            gal = self.eph_ntrip.get('Galileo', {})
        
        print(f"\n[NTRIP-SUMMARY]")
        print(f"  GPS:     {len(gps):3d} satellites")
        print(f"  GLONASS: {len(glo):3d} satellites")
        print(f"  Galileo: {len(gal):3d} satellites")
        
        if gps:
            print(f"\n  GPS Satellites:")
            for sat_id in sorted(gps.keys())[:10]:
                eph = gps[sat_id]
                toe = eph.get('toe', 0)
                age = (604800 - toe) / 3600.0
                print(f"    G{sat_id:02d}: toe={self.format_time(toe, 0)} ({age:.1f}h old)")
            if len(gps) > 10:
                print(f"    ... and {len(gps) - 10} more")

def main():
    if len(sys.argv) < 2:
        print("Usage: ntrip_shadow.py <url>")
        print("Example: ntrip_shadow.py caster.gepos.sapos.de:2101/ZSS-EPH-DE")
        print("Example: ntrip_shadow.py localhost:2103/VRS")
        sys.exit(1)
    
    ntrip_url = sys.argv[1]
    
    monitor = NTRIPShadowMonitor(ntrip_url)
    
    if not monitor.connect():
        sys.exit(1)
    
    # Start monitoring thread
    monitor_thread = threading.Thread(target=monitor.monitor_stream, daemon=True)
    monitor_thread.start()
    
    # Wait for initial data
    print("[NTRIP-SHADOW] Waiting for initial ephemeris data...")
    time.sleep(5)
    
    # Show initial summary
    monitor.show_ntrip_summary()
    
    # Start interactive mode
    try:
        monitor.run_interactive()
    except KeyboardInterrupt:
        pass
    finally:
        print("\n[NTRIP-SHADOW] Exiting...")
        monitor.running = False

if __name__ == '__main__':
    main()
