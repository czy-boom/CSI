# STA_CSI — ESP32 CSI acquisition firmware

ESP-IDF firmware for the two-board 2.4 GHz Wi-Fi CSI acquisition platform used to build this
dataset. Two ESP32 boards work as a pair: an **AP board** (SoftAP + UDP server) and an **STA
board** (station + UDP client). Both boards receive CSI from frames exchanged over the air and
exchange it over UDP; the AP board aligns the two sides by frame sequence number and prints one
JSON record per line on its serial port. The printed records are saved as `DUTxx.csv` and passed
to `code/pre_fun.py` for preprocessing.

## Directory layout

| Path | Description |
|---|---|
| `AP/` | SoftAP-side ESP-IDF project: receives AP-side CSI from ACK frames, receives the STA packet over UDP, aligns and prints JSON |
| `STA/` | Station-side ESP-IDF project: associates to the AP, receives CSI and reports it to the AP over UDP |
| `AP/main/config.ini` | example Wi-Fi and peer settings |
| `AP/main/scan.h`, `STA/main/scan.h` | firmware constants: SSID/password, MAC addresses, UDP ports, channel, interval, baud rate |
| `AP/main/scan.c`, `STA/main/scan.c` | CSI callbacks, UDP communication and JSON output |

## How it works

1. The AP board starts a SoftAP; the STA board joins it. Both register the ESP Wi-Fi CSI callback
   with the LLTF payload (64 subcarriers, 128 bytes).
2. The AP board's callback (`receive_csi_cb`) accepts frames from the STA MAC address and fills the
   132-element `AP_csi` array: `[serial, RSSI, noise_floor, rx_state, 128 CSI values]`.
3. The STA board builds its own 132-element `csi_postback` array and sends it to the AP over UDP
   (port 4444). A second UDP socket (port 3333) carries the sequence-number handshake used to keep
   the two boards frame-aligned.
4. When the STA packet's sequence number matches the AP side (`buffer_csi[0] == AP_csi[0]`), the
   AP prints one JSON object per line on its serial port. Only the AP side is output:
   `{"AP_csiArray":[...132 elements...]}` — the first four elements are sequence number, RSSI,
   noise floor and rx state, and the remaining 128 are the 64 subcarriers as interleaved
   imaginary/real pairs.
5. The serial log is saved under the device number of the STA board, e.g. `DUT01.csv` to
   `DUT14.csv` (one JSON object per line), and passed to `code/pre_fun.py`.

## Configuration

Firmware constants are compiled in:

| Item | Where | Default |
|---|---|---|
| AP SSID / password | `AP/main/scan.h`, `STA/main/scan.h` | `example_ssid_pml_cxd80` / empty |
| STA MAC address accepted by AP | `AP/main/scan.h` (`MAC_ADDR_STA`) | `24:01:01:01:01:20` |
| AP IP used by STA | `STA/main/scan.h` (`HOST_IP_ADDR`) | `192.168.4.1` |
| UDP ports | `scan.h` (`PORT`, `PORT2`) | `3333` (handshake), `4444` (CSI packet) |
| Primary channel | `scan.h` (`PRIMARY_CHANNEL`) | `11` |
| Transmit interval | `scan.h` (`INTERVAL_TIME`) | `50 ms` |
| Serial baud rate | `scan.h` (`BAUD_RATE`) | `115200` |

Set the channel and the AP/STA MAC addresses to match your boards and measurement plan before
flashing. The example `AP/main/config.ini` mirrors the Wi-Fi/peer settings for reference.

## Build and run

Requirements: ESP-IDF v4.4.2 with `idf.py` available; two USB serial ports (AP and STA boards),
CP210x or CH34x drivers on Windows.

```bash
# AP board: flash the firmware, then monitor its serial output
cd AP
./flash.sh        # full-clean, build and flash
./monitor.sh      # view serial output (records are printed on the AP side only)

# STA board: flash the firmware; serial monitoring is only done on the AP side
cd ../STA
./flash.sh        # full-clean, build and flash
```

The `.sh` scripts contain machine-specific IDF paths and serial ports
(`/dev/ttyUSB0` for AP, `/dev/ttyUSB1` for STA by default); adjust them on another host.

## Output

Each line printed by the AP board is a JSON object with an `AP_csiArray` of 132 integers:

```json
{"AP_csiArray":[1234,-48,-95,0,12,34,...]}
```

- element 0: frame sequence number (wraps modulo 32768);
- elements 1–3: AP-side RSSI, noise floor and rx state;
- elements 4–131: 64 subcarriers, interleaved imaginary and real parts.

The serial log is saved as `DUT01.csv`–`DUT14.csv` (named by STA device number) and fed to
`code/pre_fun.py`.

## Notes

- Effective sampling rate is about 8–9 Hz, limited by the 115200 baud UART, although the target
  transmit interval is 50 ms (20 Hz).
- `AP/main/scan.h` and `STA/main/scan.h` default to channel 11; channels 1 and 6 are used by
  changing `PRIMARY_CHANNEL` and the AP channel configuration.
- This README describes the acquisition firmware only; models and preprocessing are documented in
  the repository root README and `code/CSI-ID-model-code/README.md`.
