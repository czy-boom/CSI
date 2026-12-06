# CSI

本数据集为 ESP32 采集的 2.4 GHz Wi-Fi 信道状态信息（CSI），用于射频指纹（RFF）识别与 CSI 感知研究。采集覆盖信道 1、6、11，带宽均为 20 MHz（HT20）。每条记录同时包含链路两端的 CSI：AP 侧取自 ACK 帧，STA 侧取自 AP 下发的 DATA 帧，两侧逐帧对齐。

数据由 9 种 AP 配置、4 种传播条件（传导直连、视距、非视距、人体移动）与 14 个 DUT 交叉组成，每种组合保留 2000 帧。仓库提供两个版本：原始版保留每帧的 RSSI、噪声底与两侧各 64 路子载波；预处理版去除这些元数据，选取 50 路子载波并完成功率归一化与相位校正。两版各含 504 个 CSV 文件。

下文依次说明七件事：

- **目录结构**：文件如何组织与命名
- **实验设备与采集场景**：测量平台搭建与四种布局
- **数据来源和实验数据**：硬件、频点与子集构成
- **数据集介绍**：传播场景与 AP 目录（表 A、表 B）
- **字段说明**：两个版本的列定义
- **代码与运行流程**：采集、预处理与识别三段链路
- **采集参数**：采集设置与帧格式

## 目录结构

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
│   ├── STA_CSI/                   ESP-IDF 采集固件
│   │   ├── AP/                    SoftAP 侧：触发采集、合并两侧数据并打印
│   │   ├── STA/                   STA 侧：接收 CSI 并上报给 AP
│   │   └── README.md
│   ├── CSI-ID-model-code/         识别基准、回放与评估代码
│   │   ├── benchmark.py           小型 MLP 基准
│   │   ├── cabled_replay.py       直连参考重放模型
│   │   ├── data.py                窗口特征、数据划分与场景映射
│   │   ├── evaluate.py            评测流程与汇总
│   │   ├── requirements.txt
│   │   ├── verified_results/      各方向、各随机种子结果
│   │   └── README.md
│   └── pre_fun.py                 预处理脚本
├── figures/                       实拍照片与布局示意图
└── README.md
```

文件路径规则为 `data/<版本>/<AP 目录>/<传播条件>/DUT<编号>.csv`，例如 `data/Raw CSI/AP01-1/LoS/DUT07.csv`。每个 AP 目录下含 `Cabled`、`LoS`、`NLoS`、`Mobility` 四个条件子目录，每个子目录含 14 个文件（DUT01–DUT14）。

## 实验设备与采集场景

### 实验设备

上行 CSI 测量平台按以下方式搭建：一组 STA 板（即数据中的 DUT01–DUT14）通电工作，AP 板经线缆接入同一台主机。主机侧程序负责触发并记录每一次采集，照片中的终端窗口显示的是实时写入的 CSI 数据流。

![实验设备](https://raw.githubusercontent.com/czy-boom/CSI/main/figures/experimental-setup.jpg)

### 采集场景

第二张图给出四种传播布局：

- **(a) LoS**：AP 与 STA 位于同一房间两端，直射路径无遮挡。
- **(b) NLoS**：两端分置于房间两侧的桌面上，直射路径被门与墙体阻断，信号仅经绕射与反射到达接收端。
- **(c) Mobility**：人携带 STA 绕 AP 行走，紫色圆点标出路径上的若干采样位置。
- **(d) Cabled**：AP 与 STA 经同一根同轴射频线连接，中间串接 30 dB 衰减器。

图中的布局与行走路径为示意，非按比例绘制。

![采集场景](https://raw.githubusercontent.com/czy-boom/CSI/main/figures/acquisition-scenarios.png)

## 数据来源和实验数据

采集使用 ESP32 开发板进行，AP 侧与 STA 侧各一块。数据在信道 1、6、11（对应载波频率 2412、2437、2462 MHz）、采样带宽 20 MHz（HT20）的条件下采集。

数据集包含四类传播子集，覆盖 9 种 AP 配置，范围从理想的传导直连，到室内视距、非视距遮挡，以及行走的人所引起的动态多径。每个子集含 14 个 DUT（DUT01–DUT14）的样本，每个 DUT 保留 2000 帧。

## 数据集介绍

**表 A｜传播场景**

| 场景 | 信道条件 | 运动状态 | DUT 数 |
|---|---|---|---|
| `Cabled` | 传导直连：拆下两端天线，经 IPEX→SMA 尾线将两块板接入同一根长同轴射频线，AP 端串接 30 dB 衰减器（30dB 8G）。 | 静止 | 14 |
| `LoS` | 视距：AP–STA 间距 1.5–2 m，位于同一水平面，直射路径无遮挡。 | 静止 | 14 |
| `NLoS` | 非视距：间距 2–3 m，两端分置房间两侧桌面；直射路径被门与墙体阻断，信号仅经绕射与多径反射到达。 | 静止 | 14 |
| `Mobility` | AP 与采集电脑固定于空置桌面；人携带 STA，在距 AP 约 2–3 m 处绕行。 | 移动，约 1 m/s；空间采样间隔名义 5 cm/帧，实测 11–12 cm/帧 | 14 |

**表 B｜Raw AP 目录**

| 目录 | 说明 | 信道 / 带宽 | 完成时间 |
|---|---|---|---|
| `AP01-1` | AP 设备 1-1 | 1 / 20 MHz | 2026/10/3 |
| `AP01-6` | AP 设备 1-6 | 6 / 20 MHz | 2026/10/5 |
| `AP01-11` | AP 设备 1-11 | 11 / 20 MHz | 2026/10/7 |
| `AP02-1` | AP 设备 2-1 | 1 / 20 MHz | 2026/10/9 |
| `AP02-6` | AP 设备 2-6 | 6 / 20 MHz | 2026/10/11 |
| `AP02-11` | AP 设备 2-11 | 11 / 20 MHz | 2026/10/13 |
| `AP03-1` | AP 设备 3-1 | 1 / 20 MHz | 2026/10/15 |
| `AP03-6` | AP 设备 3-6 | 6 / 20 MHz | 2026/10/17 |
| `AP03-11` | AP 设备 3-11 | 11 / 20 MHz | 2026/10/19 |

## 字段说明

**Raw CSI（263 列）**

| 列 | 含义 |
|---|---|
| `frame_index_0based` | 帧序号，从 0 起 |
| `AP_RSSI` / `AP_noise` / `AP_mark` | AP 侧 RSSI、噪声底与标记 |
| `STA_RSSI` / `STA_noise` / `STA_mark` | STA 侧 RSSI、噪声底与标记 |
| `AP_csi0imag` … `AP_csi63real` | AP 侧（ACK 帧）：64 个子载波，虚部与实部交错排列（128 列） |
| `STA_csi0imag` … `STA_csi63real` | STA 侧（DATA 帧）：64 个子载波，虚部与实部交错排列（128 列） |

**Preprocessed CSI（200 列）**

| 列 | 含义 |
|---|---|
| `AP_csi0imag` … `AP_csi49real` | AP 侧：50 个子载波，虚部与实部交错排列（100 列） |
| `STA_csi0imag` … `STA_csi49real` | STA 侧：50 个子载波，虚部与实部交错排列（100 列） |

## 代码与运行流程

从采集到出结果，代码由三部分组成：`code/STA_CSI/` → `code/pre_fun.py` → `code/CSI-ID-model-code/`。

| 代码 | 位置 | 职责 | 产物 |
|---|---|---|---|
| `STA_CSI` | `code/STA_CSI/AP`、`STA` | 两端各自接收 CSI，网络交换后按行打印 | 逐行 JSON 文本 |
| `pre_fun.py` | `code/pre_fun.py` | 清洗、复数复原、子载波选择、帧筛选 | `filtered/`、`pre_data/`、`data2/` |
| `CSI-ID-model-code` | `code/CSI-ID-model-code/` | 窗口化、训练、同条件与跨场景评测 | `results/*.csv` |

### STA_CSI

**配置**：唯一入口是 `AP/main/config.ini`。

```ini
[esp]
esp_wifi_ssid=example_ssid_cxd
[app]
role_index=0
mode_index=0
peer_ip=192.168.31.5
```

**运行**

```bash
cd code/STA_CSI/AP
./flash.sh            # fullclean + build + 烧录
./monitor.sh          # 查看串口输出

cd code/STA_CSI/STA
./gather_csi.sh       # 烧录 + 串口输出 tee 到文件
```

**输出**：串口逐行输出 JSON，`AP_csiArray` 与 `STA_csiArray` 各 132 个元素，前 4 个非 CSI。落盘后按设备编号命名 `DUT01.csv`–`DUT14.csv`，交给 `pre_fun.py`。

### pre_fun.py

**输入**：逐行 JSON，文件名 `DUT01.csv`–`DUT14.csv`，每行含两个 132 元素数组。

**配置**：改文件顶部四项，用相对路径。

```python
INPUT_DIR   = Path("data/raw/AP01-1/LoS")
OUTPUT_BASE = Path("outputs")
GROUP_NAME  = "LoS"
DEVICE_IDS  = range(1, 15)
```

**运行**

```bash
python code/pre_fun.py
```

每次运行新建时间戳目录，不覆盖旧结果；同名分组已存在则跳过。

**产物**

| 产物 | 内容 | 去向 |
|---|---|---|
| `pre_data/DUTxx.csv` | 2000 帧 × 50 路，含质量指标与阈值 | 供模型读取 |

### CSI-ID-model-code

**输入**：`data/Preprocessed CSI/<AP 目录>/<场景>/DUTxx.csv`。只取 AP 侧 50 组实部/虚部，要求恰为 2000 行、100 列且无非有限值。

**运行**

```bash
cd code/CSI-ID-model-code

python benchmark.py --data "../../data/Preprocessed CSI" --ap-channel AP01-1
python cabled_replay.py --data "../../data/Preprocessed CSI" --ap-channel AP01-1
```

**输出**：`results/benchmark/` 与 `results/cabled_replay/` 各三个文件。

| 文件 | 内容 |
|---|---|
| `predictions.csv` | 逐窗口预测（源、目标、种子、真值、预测） |
| `scores_by_seed.csv` | 每方向每种子准确率 |
| `summary.csv` | 方向汇总（均值、标准差） |

### 端到端复现

```text
① 烧录 AP 与 STA（peer_ip 指向 STA）
② 按场景摆位，采集得 DUT01.csv … DUT14.csv
③ 改 pre_fun.py 四项 → python code/pre_fun.py
④ 将 pre_data/*.csv 整理为 200 列的 DUTxx.csv
⑤ 整理为 <AP 目录>/<场景>/DUTxx.csv
⑥ cd code/CSI-ID-model-code → 跑 benchmark.py / cabled_replay.py
⑦ 对照论文数值
```

### 环境与配置

**固件侧**

| 项目 | 要求 |
|---|---|
| ESP-IDF | v4.4.2，`idf.py` 可用 |
| 环境激活 | `. $HOME/esp/esp-idf/export.sh`，路径按本机改 |
| 串口 | AP、STA 各占一个，脚本默认 `/dev/ttyUSB0`、`/dev/ttyUSB1` |
| 驱动 | Windows 需 CP210x 或 CH34x |

`.sh` 中写死的 IDF 路径与串口编号属硬件配置，换机器必改。

**Python 侧**

| 用途 | 环境 | 依赖 |
|---|---|---|
| 预处理 | Python 3.9+ | numpy、scipy、pandas、PyWavelets、loguru |
| 模型 | Python 3.12/3.13 | `code/CSI-ID-model-code/requirements.txt` |

```bash
cd code/CSI-ID-model-code
python -m pip install -r requirements.txt
```

## 采集参数

| 项目 | 取值 |
|---|---|
| 采集设备 | ESP32 开发板，AP 侧与 STA 侧各一块 |
| 固件 | ESP-IDF v4.4.2；采集固件 `scan`，基于官方 Wi-Fi CSI 接口实现 |
| 载频 / 信道 / 带宽 | 2412 / 2437 / 2462 MHz / 信道 1、6、11 / 20 MHz（HT20） |
| 配置发射功率 | 20 dBm（芯片引脚传导级，PHY 上限） |
| 测量帧类型 | AP 侧：ACK 控制帧；STA 侧：AP 下发的 DATA 帧；不使用管理帧 |
| CSI 载荷 | 每帧 128 B，即 64 个 LLTF 采样点（−32…31）；HT-LTF 被截断 |
| 发包间隔 | 50 ms（目标 20 Hz） |
| 有效采样率 | 约 8–9 Hz，受 115200 波特率 UART 限制 |
| 序号回绕 | 模 32768，约每 27 分钟回绕一次 |
