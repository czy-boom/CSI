# CSI

This dataset contains 2.4 GHz Wi-Fi Channel State Information (CSI) captured with ESP32 devices, intended for radio frequency fingerprinting (RFF) and CSI sensing research. Acquisitions cover channels 1, 6 and 11, all with a 20 MHz bandwidth (HT20). Every record holds CSI from both ends of the link: the AP side, taken from ACK frames, and the STA side, taken from the DATA frames issued by the AP; the two sides are aligned frame by frame.

The data form a full cross of 9 AP configurations, 4 propagation conditions (conducted, line-of-sight, non-line-of-sight and human mobility) and 14 DUTs, with 2,000 frames retained for each combination. Two versions are provided: the raw version keeps the per-frame RSSI, noise floor and 64 subcarriers per side, while the preprocessed version drops those metadata, selects 50 subcarriers and applies power normalisation and phase correction. Each version contains 504 CSV files.

The remainder of this document covers seven topics:

- **Directory structure**: how files are organised and named
- **Experimental setup and acquisition scenarios**: the measurement platform and the four layouts
- **Data source and experimental data**: hardware, frequencies and subset composition
- **Dataset description**: propagation scenarios and AP directories (Tables A and B)
- **Field description**: column definitions for both versions
- **Code and workflow**: acquisition, preprocessing and identification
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
│   ├── STA_CSI/                   ESP-IDF acquisition firmware
│   │   ├── AP/                    SoftAP side: triggers captures, merges and prints
│   │   ├── STA/                   station side: receives CSI and reports to the AP
│   │   └── README.md
│   ├── CSI-ID-model-code/         identification, replay and evaluation code
│   │   ├── benchmark.py           compact MLP baseline
│   │   ├── cabled_replay.py       cabled-reference replay model
│   │   ├── data.py                window features, split and scene mapping
│   │   ├── evaluate.py            evaluation pipeline and summaries
│   │   ├── requirements.txt
│   │   ├── verified_results/       per-direction, per-seed results
│   │   └── README.md
│   └── pre_fun.py                 preprocessing script
├── figures/                       photographs and layout schematics
└── README.md
```

File paths follow the pattern `data/<version>/<AP directory>/<condition>/DUT<id>.csv`, for example `data/Raw CSI/AP01-1/LoS/DUT07.csv`. Each AP directory holds the four condition subdirectories (`Cabled`, `LoS`, `NLoS`, `Mobility`), and each of them contains 14 files (DUT01–DUT14).

## Experimental setup and acquisition scenarios

### Experimental setup

The uplink CSI measurement platform is assembled as follows. A set of STA boards (the DUTs, DUT01–DUT14) is powered on, and the AP board is connected to the same host computer by cable. A host-side program triggers and records every capture, and the terminal window in the photograph shows the CSI stream being written in real time.

![Experimental setup](figures/experimental-setup.jpg)

### Acquisition scenarios

The second figure shows the four propagation layouts:

- **(a) LoS**: the AP and the STA sit at opposite ends of the same room, and the direct path is unobstructed.
- **(b) NLoS**: the two ends are placed on desks on opposite sides of a room. The direct path is blocked by a door and a wall, so signals reach the receiver only through diffraction and reflection.
- **(c) Mobility**: a person carries the STA and walks around the AP; the purple dots mark sampling positions along the path.
- **(d) Cabled**: the AP and the STA are joined by a single coaxial RF cable with a 30 dB attenuator in line.

The layouts and the walking path are schematic and not drawn to scale.

![Acquisition scenarios](figures/acquisition-scenarios.png)

## Data source and experimental data

Acquisitions were carried out with ESP32 development boards, one on the AP side and one on the STA side. Data were captured on channels 1, 6 and 11 (2421, 2437 and 2462 MHz carriers) with a sampling bandwidth of 20 MHz (HT20).

The dataset comprises four propagation subsets covering nine AP configurations, spanning an ideal conducted link, indoor line-of-sight, non-line-of-sight blockage and the dynamic multipath induced by a walking person. Each subset contains samples from 14 DUTs (DUT01–DUT14), with 2,000 frames retained per DUT.

## Dataset description

**Table A | Propagation scenarios**

| Scenario | Channel condition | Motion | DUTs |
|---|---|---|---|
| `Cabled` | Conducted link: the antennas are removed from both ends, IPEX-to-SMA pigtails connect the two boards to one long coaxial RF cable, and a 30 dB attenuator (30dB 8G) is inserted at the AP end. | Stationary | 14 |
| `LoS` | Line-of-sight: AP–STA separation of 1.5–2 m on the same horizontal plane, with an unobstructed direct path. | Stationary | 14 |
| `NLoS` | Non-line-of-sight: separation of 2–3 m, the two ends placed on desks on opposite sides of a room; the direct path is blocked by a door and a wall, and signals arrive only through diffraction and multipath reflection. | Stationary | 14 |
| `Mobility` | The AP and the acquisition PC are fixed on an empty desk; a person carries the STA and walks around the AP at a distance of about 2–3 m. | Moving at about 1 m/s; nominal spatial sampling interval 5 cm per frame, measured 11–12 cm per frame | 14 |

**Table B | Raw AP directories**

| Directory | Notes | Channel / bandwidth | Date completed |
|---|---|---|---|
| `AP01-1` | AP device 1-1 | 1 / 20 MHz | 2026/10/3 |
| `AP01-6` | AP device 1-6 | 6 / 20 MHz | 2026/10/5 |
| `AP01-11` | AP device 1-11 | 11 / 20 MHz | 2026/10/7 |
| `AP02-1` | AP device 2-1 | 1 / 20 MHz | 2026/10/9 |
| `AP02-6` | AP device 2-6 | 6 / 20 MHz | 2026/10/11 |
| `AP02-11` | AP device 2-11 | 11 / 20 MHz | 2026/10/13 |
| `AP03-1` | AP device 3-1 | 1 / 20 MHz | 2026/10/15 |
| `AP03-6` | AP device 3-6 | 6 / 20 MHz | 2026/10/17 |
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

## Code and workflow

From acquisition to results, the code is organised in three parts: `code/STA_CSI/` → `code/pre_fun.py` → `code/CSI-ID-model-code/`.

| Code | Location | Role | Output |
|---|---|---|---|
| `STA_CSI` | `code/STA_CSI/AP`, `STA` | both ends receive CSI, exchange it over the network and print one record per line | line-delimited JSON |
| `pre_fun.py` | `code/pre_fun.py` | cleaning, complex reconstruction, subcarrier selection, frame filtering | `pre_data/`, `data2/` |
| `CSI-ID-model-code` | `code/CSI-ID-model-code/` | windowing, training, matched-condition and cross-scene evaluation | `results/*.csv` |

### STA_CSI

**Configuration**: the single entry point is `AP/main/config.ini`.

```ini
[esp]
esp_wifi_ssid=example_ssid_cxd
[app]
role_index=0
mode_index=0
peer_ip=192.168.31.5
```

**Running**

```bash
cd code/STA_CSI/AP
./flash.sh            # fullclean + build + flash
./monitor.sh          # watch the serial output

cd code/STA_CSI/STA
./gather_csi.sh       # flash + tee serial output to a file
```

**Output**: one JSON object per line on the serial port, with `AP_csiArray` and `STA_csiArray` holding 132 elements each, the first four of which are not CSI. The dumped files are named `DUT01.csv`–`DUT14.csv` by device number and passed to `pre_fun.py`.

### pre_fun.py

**Input**: line-delimited JSON named `DUT01.csv`–`DUT14.csv`, each line holding the two 132-element arrays. The 263-column raw CSV files can also be read directly.

**Configuration**: edit the four entries at the top of the file, using relative paths.

```python
INPUT_DIR   = Path("data/Raw CSI/AP01-1/LoS")
OUTPUT_BASE = Path("outputs")
GROUP_NAME  = "LoS"
DEVICE_IDS  = range(1, 15)
```

**Running**

```bash
python code/pre_fun.py
```

Each run creates a timestamped directory, so earlier results are never overwritten; a group that already exists is skipped.

**Output**

| Artefact | Content | Destination |
|---|---|---|
| `pre_data/DUTxx.csv` | frames × 50 subcarriers, with quality metrics and thresholds | read by the models |
| `data2/DUTxx.npz` | RFF features (`amplitude`, `phase`) | downstream RFF work |

### CSI-ID-model-code

**Input**: `data/Preprocessed CSI/<AP directory>/<scene>/DUTxx.csv`. Only the 50 real/imaginary pairs of the AP side are read, and each file must hold exactly 2,000 rows and 100 columns with no non-finite values.

**Running**

```bash
cd code/CSI-ID-model-code

python benchmark.py --data "../../data/Preprocessed CSI" --ap-channel AP01-1
python cabled_replay.py --data "../../data/Preprocessed CSI" --ap-channel AP01-1
```

**Output**: three files each in `results/benchmark/` and `results/cabled_replay/`.

| File | Content |
|---|---|
| `predictions.csv` | per-window predictions (source, target, seed, truth, prediction) |
| `scores_by_seed.csv` | accuracy per direction and seed |
| `summary.csv` | per-direction summary (mean, standard deviation) |

### End-to-end reproduction

```text
1  Flash the AP and STA boards (peer_ip points to the STA)
2  Arrange the scene, capture, obtain DUT01.csv … DUT14.csv
3  Edit the four entries in pre_fun.py, then run python code/pre_fun.py
4  Use pre_data/*.csv as the 200-column source
5  Arrange the files as <AP directory>/<scene>/DUTxx.csv
6  cd code/CSI-ID-model-code and run benchmark.py / cabled_replay.py
7  Compare against the values reported in the paper
```

### Environment and configuration

**Firmware side**

| Item | Requirement |
|---|---|
| ESP-IDF | v4.4.2 with `idf.py` available |
| Environment | activated by `. $HOME/esp/esp-idf/export.sh`; adjust the path |
| Serial ports | one for the AP and one for the STA, `/dev/ttyUSB0` and `/dev/ttyUSB1` by default |
| Driver | CP210x or CH34x on Windows |

The IDF path and port numbers hard-coded in the `.sh` scripts are hardware settings and must be changed on another machine.

**Python side**

| Purpose | Environment | Dependencies |
|---|---|---|
| Preprocessing | Python 3.9+ | numpy, scipy, pandas, PyWavelets, loguru |
| Models | Python 3.12 or 3.13 | `code/CSI-ID-model-code/requirements.txt` |

```bash
cd code/CSI-ID-model-code
python -m pip install -r requirements.txt
```

## Acquisition parameters

| Item | Value |
|---|---|
| Devices | ESP32 development boards, one on the AP side and one on the STA side |
| Firmware | ESP-IDF v4.4.2; acquisition firmware `scan`, built on the official Wi-Fi CSI API |
| Carrier / channel / bandwidth | 2412 / 2437 / 2462 MHz / channels 1, 6, 11 / 20 MHz (HT20) |
| Configured transmit power | 20 dBm (conducted at the chip pins, the PHY maximum) |
| Measured frame types | AP side: ACK control frames; STA side: DATA frames issued by the AP; no management frames |
| CSI payload | 128 bytes per frame, i.e. 64 LLTF samples (−32…31); the HT-LTF is truncated |
| Transmit interval | 50 ms (20 Hz target) |
| Effective sampling rate | about 8–9 Hz, limited by the 115200 baud UART |
| Sequence number wrap-around | modulo 32768, about every 27 minutes |
