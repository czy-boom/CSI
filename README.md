# CSI

This dataset contains Wi-Fi Channel State Information (CSI) captured with ESP32 devices at 2.4 GHz, intended for radio frequency fingerprinting (RFF) and CSI sensing research. All acquisitions were performed on channel 11 with a 20 MHz bandwidth (HT20). Every record holds CSI from both link ends: the AP side, extracted from ACK frames, and the STA side, extracted from DATA frames issued by the AP. The two sides are aligned frame by frame.

The dataset is organised as a full cross of 9 AP configurations, 4 propagation conditions (conducted, line-of-sight, non-line-of-sight, and human mobility) and 14 DUTs, with 2,000 frames retained for each combination. Two versions are provided: the raw version keeps the per-frame RSSI, noise floor and 64 subcarriers per side, while the preprocessed version drops those metadata, selects 50 subcarriers and applies power normalisation and phase correction. Each version contains 504 CSV files.

The remainder of this document covers six topics:

- **Directory structure**: how files are organised and named
- **Experimental setup and acquisition scenarios**: the measurement platform and the four layouts
- **Data source and experimental data**: hardware, frequency, and subset composition
- **Dataset description**: propagation scenarios and AP directories (Tables A and B)
- **Field description**: column definitions for both versions
- **Acquisition parameters**: capture settings and frame format

## Directory structure

```
CSI/
├── data/
│   ├── Raw CSI/
│   │   ├── AP01-1/
│   │   │   ├── Cabled/            DUT01.csv … DUT14.csv
│   │   │   ├── LoS/
│   │   │   ├── NLoS/
│   │   │   └── Mobility/
│   │   └── AP01-6/ … AP03-11/
│   └── Preprocessed CSI/
├── code/
│   ├── STA_CSI/                   ESP-IDF acquisition firmware (AP and STA projects)
│   ├── CSI-ID-model-code/         identification benchmark, replay and evaluation code
│   └── pre_fun.py                 preprocessing script
├── figures/                       photographs and layout schematics
└── README.md
```

File paths follow the pattern `data/<version>/<AP directory>/<condition>/DUT<id>.csv`, for example `data/Raw CSI/AP01-1/LoS/DUT07.csv`. Each AP directory contains the four condition subdirectories (`Cabled`, `LoS`, `NLoS`, `Mobility`), and each of them holds 14 files (DUT01–DUT14).

## Experimental setup and acquisition scenarios

### Experimental setup

The uplink CSI measurement platform is assembled as follows. A set of STA boards (the DUTs, DUT01–DUT14) is powered on, and the AP board is connected to the same host computer over a cable. A host-side program triggers and records every capture, and the terminal window in the photograph shows the CSI stream being logged in real time.

![Experimental setup](figures/experimental-setup.jpg)

### Acquisition scenarios

The second figure illustrates the four propagation layouts:

- **(a) LoS**: the AP and the STA sit at opposite ends of the same room, and the direct path is unobstructed.
- **(b) NLoS**: the two ends are placed on desks on opposite sides of a room. The direct path is blocked by a door and a wall, so signals reach the receiver only through diffraction and reflections.
- **(c) Move**: a person carries the STA and walks around the AP; the purple dots mark successive sampling positions along the path.
- **(d) Cabled**: the AP and the STA are joined by a single coaxial cable with a 30 dB attenuator in line.

The layouts and the walking path are schematic and not drawn to scale.

![Acquisition scenarios](figures/acquisition-scenarios.png)

## Data source and experimental data

Acquisitions were carried out with ESP32 development boards, one on the AP side and one on the STA side. Data were captured at a carrier frequency of 2462 MHz (channel 11) with a sampling bandwidth of 20 MHz (HT20).

The dataset comprises four propagation subsets covering nine AP configurations, spanning an ideal conducted link, indoor line-of-sight, non-line-of-sight blockage and the dynamic multipath induced by a walking person. Each subset contains samples from 14 DUTs (DUT01–DUT14), with 2,000 frames retained per DUT.

## Dataset description

**Table A | Propagation scenarios**

| Scenario | Channel condition | Motion | DUTs |
|---|---|---|---|
| `Cabled` | Conducted link: the antennas are removed from both ends, and IPEX-to-SMA pigtails connect the boards to one long coaxial cable, with a 30 dB attenuator (30dB 8G) in series at the AP end. | Stationary | 14 |
| `LoS` | Line-of-sight: AP–STA separation of 1.5–2 m, both on the same horizontal plane, with an unobstructed direct path. | Stationary | 14 |
| `NLoS` | Non-line-of-sight: separation of 2–3 m, the two ends placed on desks on opposite sides of a room; the direct path is blocked by a door and a wall, and signals arrive only through diffraction and multipath reflection. | Stationary | 14 |
| `Mobility` | The AP and the acquisition PC are fixed on an empty desk; a person carries the STA and walks slowly around the AP at a distance of about 2–3 m. | Moving at about 1 m/s; nominal spatial sampling interval 5 cm per frame, measured 11–12 cm per frame | 14 |

**Table B | Raw AP directories**

| Directory | Notes | Channel / bandwidth | Date completed |
|---|---|---|---|
| `AP01-1` | AP device 1-1 | 11 / 20 MHz | 2026/10/3 |
| `AP01-6` | AP device 1-6 | 11 / 20 MHz | 2026/10/5 |
| `AP01-11` | AP device 1-11 | 11 / 20 MHz | 2026/10/7 |
| `AP02-1` | AP device 2-1 | 11 / 20 MHz | 2026/10/9 |
| `AP02-6` | AP device 2-6 | 11 / 20 MHz | 2026/10/11 |
| `AP02-11` | AP device 2-11 | 11 / 20 MHz | 2026/10/13 |
| `AP03-1` | AP device 3-1 | 11 / 20 MHz | 2026/10/15 |
| `AP03-6` | AP device 3-6 | 11 / 20 MHz | 2026/10/17 |
| `AP03-11` | AP device 3-11 | 11 / 20 MHz | 2026/10/19 |

## Field description

**Raw CSI (263 columns)**

| Column | Description |
|---|---|
| `frame_index_0based` | Frame index, starting from zero |
| `AP_RSSI` / `AP_noise` / `AP_mark` | AP-side RSSI, noise floor and marker |
| `STA_RSSI` / `STA_noise` / `STA_mark` | STA-side RSSI, noise floor and marker |
| `AP_csi0imag` … `AP_csi63real` | AP side (ACK frames): 64 subcarriers with interleaved imaginary and real parts (128 columns) |
| `STA_csi0imag` … `STA_csi63real` | STA side (DATA frames): 64 subcarriers with interleaved imaginary and real parts (128 columns) |

**Preprocessed CSI (200 columns)**

| Column | Description |
|---|---|
| `AP_csi0imag` … `AP_csi49real` | AP side: 50 subcarriers with interleaved imaginary and real parts (100 columns) |
| `STA_csi0imag` … `STA_csi49real` | STA side: 50 subcarriers with interleaved imaginary and real parts (100 columns) |

## Acquisition parameters

| Item | Value |
|---|---|
| Devices | ESP32 development boards, one on the AP side and one on the STA side |
| Firmware | ESP-IDF v4.4.2; acquisition firmware `scan`, built on the official Wi-Fi CSI API, with no separate version tag found |
| Carrier / channel / bandwidth | 2462 MHz / channel 11 / 20 MHz (HT20) |
| Configured transmit power | 20 dBm (conducted at the chip pins, the PHY maximum) |
| Measured frame types | AP side: ACK control frames; STA side: DATA frames issued by the AP; no management frames |
| CSI payload | 128 bytes per frame, i.e. 64 LLTF samples (−32…31); the HT-LTF is truncated |
| Transmit interval | 50 ms (20 Hz target) |
| Effective sampling rate | about 8–9 Hz, limited by the 115200 baud UART |
| Sequence number wrap-around | modulo 32768, about every 27 minutes |
