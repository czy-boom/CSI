# CSI

本数据集用 ESP32 采集 2.4 GHz Wi-Fi 的信道状态信息（CSI），用于射频指纹（RFF）识别与 CSI 感知研究。数据覆盖 14 位受试者 × 4 种传播条件（直连、视距、非视距、行走）× 9 种 AP 配置，每种组合采集 2000 帧，含原始与预处理两版，共 1008 个 CSV、约 2.6 GB。

原始版本保留每帧的 RSSI、噪声底和 64 路子载波 CSI；预处理版本去掉这些元数据，筛出 50 路子载波，并做功率归一化与相位校正。克隆后可用 pandas 直接读取。

## 数据来源和实验数据

采集使用 ESP32 开发板进行，AP 侧与 STA 侧各一块。数据在载波频率 2462 MHz、信道 11、采样带宽 20 MHz（HT20）的条件下采集。

该数据集包含 4 类传播条件的子集，覆盖 9 个 AP 配置，涵盖从理想的传导直连到室内视距、非视距遮挡以及人体行走引起的动态多径。每个子集包含 14 个 DUT（DUT01–DUT14）的样本，每个 DUT 保留 2000 帧。

## 数据子集

**表 A｜传播场景**

| 场景 | 信道条件 | 运动状态 | DUT 数 |
|---|---|---|---|
| `Cabled` | 传导直连：拆下双端天线，经 IPEX→SMA 尾线接同一根长同轴射频线，AP 端串接 30 dB 衰减器（30dB 8G） | 静止 | 14 |
| `LoS` | 视距：AP–STA 距 1.5–2 m，同一水平线，直射路径无遮挡 | 静止 | 14 |
| `NLoS` | 非视距：AP–STA 距 2–3 m，分置房间两侧桌面，直射路径被门体与墙体阻断，仅经绕射与多径反射 | 静止 | 14 |
| `Mobility` | AP 与采集电脑固定于空置桌面，人手持 STA 在距 AP 约 2–3 m 处沿四周缓慢行走 | 移动，约 1 m/s；空间采样间隔名义 5 cm/帧，实测 11–12 cm/帧 | 14 |

**表 B｜AP 目录**

| 目录 | 说明 | 信道 / 带宽 | 完成时间 |
|---|---|---|---|
| `AP01-1` | AP设备1-1信道 | 11 / 20 MHz | 2026/10/3 |
| `AP01-6` | AP设备1-6信道 | 11 / 20 MHz | 2026/10/5 |
| `AP01-11` | AP设备1-11信道 | 11 / 20 MHz | 2026/10/7 |
| `AP02-1` | AP设备2-1信道 | 11 / 20 MHz | 2026/10/9 |
| `AP02-6` | AP设备2-6信道 | 11 / 20 MHz | 2026/10/11 |
| `AP02-11` | AP设备2-11信道 | 11 / 20 MHz | 2026/10/13 |
| `AP03-1` | AP设备3-1信道 | 11 / 20 MHz | 2026/10/15 |
| `AP03-6` | AP设备3-6信道 | 11 / 20 MHz | 2026/10/17 |
| `AP03-11` | AP设备3-11信道 | 11 / 20 MHz | 2026/10/19 |

## 代码结构

预处理由单个 Python 脚本 `pre_fun.py` 实现，`main()` 按四个阶段依次调用。输入与输出路径在文件顶部的 `INPUT_DIR`、`OUTPUT_BASE`、`GROUP_NAME`、`DEVICE_IDS` 中设置；若实际文件名不同，请相应更新下面的命令。

| 文件 / 函数 | 语言 | 目的 | 主要输入 / 输出 |
|---|---|---|---|
| `pre_fun.py::filter_csi_data` | Python | 逐行校验 JSON，仅保留 AP、STA 数组长度均为 132 的帧，并记录其在原始文件中的行号 | 原始 `.txt` / `.csv` → `filtered/DUTxx.txt`、`DUTxx_来源索引.json` |
| `pre_fun.py::process_csi_data` | Python | 去掉每侧前 4 个非 CSI 元素，把 128 个整数按实、虚交错还原为 64 路复数 | `filtered/*.txt` → `filtered/DUTxx.npz`（键 `ap`、`sta`） |
| `pre_fun.py::csi_pre` | Python | 选取 50 路子载波、功率归一化、相位校正，经三项质量筛选与皮尔逊筛选保留 2000 帧 | `*.npz` → `pre_data/DUTxx.npz`（含质量指标与逐设备阈值） |
| `pre_fun.py::get_rff` | Python | 小波分频后按 log(AP) − log(STA) 计算 RFF，再做 50 帧滑窗平均 | `pre_data/*.npz` → `data2/DUTxx.npz`（`amplitude`、`phase`） |

运行方式为 `python pre_fun.py`。每次运行会在输出目录下新建以时间戳命名的子目录，并写入 `运行日志.txt` 与 `设备筛选汇总.csv`。

## 环境与依赖

本仓库只包含数据文件。读取与检查数据需要 Python 3、pandas 与 NumPy；若要基于原始数据重新执行预处理流程（子载波筛选、功率归一化、相位校正、帧质量筛选以及小波特征提取），还需 SciPy、PyWavelets 与 loguru。各库用途如下。

使用 PyCharm 时，建议在项目目录内新建 `.venv` 虚拟环境，并在 `Settings → Project → Python Interpreter` 中把项目解释器指向 `.venv\Scripts\python.exe`；若沿用已有的 conda 环境，则在同处选择 `Conda Environment → Existing` 并定位到该环境的 `python.exe`。运行脚本前请确认右下角状态栏显示的是这个解释器，否则 PyCharm 会用默认解释器运行，直接报模块缺失。

| 库 | 用途 |
|---|---|
| pandas | 读取 CSV |
| NumPy | 数组运算、复数复原 |
| SciPy | 皮尔逊相关系数 |
| PyWavelets | 小波分解（预处理与 RFF 提取） |
| loguru | 运行日志（预处理脚本） |

创建隔离环境并安装依赖：

```bash
python -m venv .venv

# Windows PowerShell
.venv\Scripts\Activate.ps1
# macOS / Linux
# source .venv/bin/activate

python -m pip install --upgrade pip
python -m pip install pandas numpy scipy pywavelets loguru
```

读取 CSV 时须指定 `encoding="utf-8-sig"`，文件带 BOM。

## 测试运行时环境

以下为本数据集在读取与预处理时所用的软件版本与硬件配置。

| 项目 | 测试版本 / 配置 |
|---|---|
| Python 环境 | Anaconda（`D:\anaconda` 基础环境） |
| Python | 3.9.13（64 位） |
| pandas | 2.3.3 |
| NumPy | 1.24.4 |
| SciPy | 1.9.1 |
| PyWavelets | 1.3.0 |
| loguru | 0.7.3 |
| 操作系统 | Windows 11 25H2（构建 26200，64 位） |
| GPU | NVIDIA GeForce RTX 4060 Laptop GPU（8188 MiB） |
| NVIDIA 驱动 | 610.91 |

## 采集环境

| 项目 | 取值 |
|---|---|
| 采集设备 | ESP32 开发板，AP 侧与 STA 侧各一块（型号［待补］） |
| 采集固件 | ESP-IDF v4.4.2；采集固件 `scan`，基于官方 Wi-Fi CSI 接口实现，未发现独立版本标记 |
| 中心频率 / 信道 / 带宽 | 2462 MHz / 信道 11 / 20 MHz（HT20） |
| 配置发射功率 | 20 dBm（芯片引脚传导级，PHY 上限） |
| 测量帧类型 | AP 侧取控制帧 ACK；STA 侧取 AP 下发的 DATA 帧；不使用管理帧 |
| CSI 载荷 | 每帧 128 B，即 LLTF 64 个采样点（−32…31），HT-LTF 被截断 |
| 发包间隔 | 50 ms（目标 20 Hz） |
| 有效采样率 | 约 8–9 Hz（受 UART 115200 速率限制） |
| 序列号回绕 | 模 32768，约 27 min 回绕 |

## 字段说明

**Raw CSI（263 列）**

| 列 | 含义 |
|---|---|
| `frame_index_0based` | 帧序号，从 0 起 |
| `AP_RSSI` / `AP_noise` / `AP_mark` | AP 侧 RSSI、噪声底、标记 |
| `STA_RSSI` / `STA_noise` / `STA_mark` | STA 侧 RSSI、噪声底、标记 |
| `AP_csi0imag` … `AP_csi63real` | AP 侧（ACK 帧）64 个子载波，虚 / 实部交错（128 列） |
| `STA_csi0imag` … `STA_csi63real` | STA 侧（DATA 帧）64 个子载波，虚 / 实部交错（128 列） |

**Preprocessed CSI（200 列）**

| 列 | 说明 |
|---|---|
| `AP_csi0imag` … `AP_csi49real` | AP 侧 50 个子载波，虚 / 实部交错（100 列） |
| `STA_csi0imag` … `STA_csi49real` | STA 侧 50 个子载波，虚 / 实部交错（100 列） |

## 预处理说明

`Preprocessed CSI` 由以下流程生成，原始帧级数据保留在 `Raw CSI` 中。

| 步骤 | 实现 |
|---|---|
| 帧级清洗 | 仅保留 `AP_csiArray` 与 `STA_csiArray` 长度均为 132 的 JSON 行，其余行丢弃 |
| 元数据剥离 | AP / STA 两侧数组各去掉前 4 个非 CSI 元素，余 128 个整数 |
| 复数复原 | 128 个整数按实部、虚部交替两两组合，还原为 64 路复数子载波 |
| 子载波选择（64 → 50） | 取索引 39–63（25 路）与 2–26（25 路），剔除直流分量与边缘保护子载波 |
| 幅度归一化 | 每帧幅度除以该帧 50 路的 RMS 幅度（√mean(\|H\|²)），功率归一到 1 |
| 相位校正 | `np.unwrap` 解卷绕消除 2π 跳跃；由首末子载波相位差求线性斜率，减去线性相位项与均值，再二次去均值 |
| 复数重构 | 归一化幅度 × exp(j · 校正后相位) |
| 质量筛选（三项） | ① AP–STA 幅度差均方 < 0.004；② 相位差均方 < P80 + 1.5 × IQR；③ STA 最小幅度 > 0.1 |
| 皮尔逊筛选 | 计算 AP / STA 幅度谱相关系数，阈值自 0.88 起、每档 0.05 递减、下限 0.03，首次筛够 2000 帧即固定 |
| 帧数固定 | 每设备保留 2000 帧：按「皮尔逊降序 / 幅度残差升序 / 相位残差升序」的平均名次选取，输出保持原始采集顺序 |

`Preprocessed CSI` 的 200 列由 50 路子载波 × 虚 / 实部 × AP / STA 两侧构成，2001 行（含表头）即上述入选的 2000 帧。

RFF 特征提取（小波 db6 三层分解、AP / STA 对数比值、50 帧滑窗平均）属下游流程，本仓库不包含。

## 加载示例

```python
import pandas as pd

# 文件含 BOM，必须用 utf-8-sig，否则首列名会带 \ufeff
df = pd.read_csv("Raw CSI/AP01-1/LoS/DUT01.csv", encoding="utf-8-sig")
print(df.shape)   # (2000, 263)

# AP 侧第 0 个子载波的复数值
csi0 = df["AP_csi0real"].to_numpy() + 1j * df["AP_csi0imag"].to_numpy()
```

## 快速开始

以下步骤用于从零复现预处理结果，不含原始数据的现场采集。

**1. 准备环境**

在 PyCharm 中打开本项目，按「环境与依赖」创建虚拟环境并把项目解释器指向它。解释器选错是最常见的失败原因，典型报错为 `ModuleNotFoundError: No module named 'loguru'`。

**2. 准备输入数据**

`pre_fun.py` 读取的是逐行 JSON 文本，放在项目内的固定位置，例如 `data/raw/`：

```
data/raw/AP01-1/LoS/01.txt … 14.txt
```

每行一个 JSON 对象，须同时包含 `AP_csiArray` 与 `STA_csiArray`，两者长度均为 132；文件按设备编号命名为 `01.txt`–`14.txt`，同名 `.csv` 存在时优先读 `.txt`。

**3. 修改路径与参数**

编辑 `pre_fun.py` 顶部四项，全部填写项目内的相对路径：

```python
INPUT_DIR   = Path("data/raw/AP01-1/LoS")   # 原始数据目录
OUTPUT_BASE = Path("outputs")               # 输出根目录
GROUP_NAME  = "los"                          # 本次运行的分组名
DEVICE_IDS  = range(1, 15)                   # 01.txt 至 14.txt
```

PyCharm 运行脚本时的默认工作目录即为项目根目录，相对路径以它为准；可在 `Run → Edit Configurations → Working directory` 中确认。

**4. 运行**

在 `pre_fun.py` 上右键 `Run 'pre_fun'`（或 `Ctrl+Shift+F10`）。

**5. 逐级检查产物**

```
原始逐行 JSON（.txt / .csv）
        │  filter_csi_data
        ▼
filtered/DUTxx.txt + DUTxx_来源索引.json
        │  process_csi_data
        ▼
filtered/DUTxx.npz（ap / sta，各 64 路复数）
        │  csi_pre
        ▼
pre_data/DUTxx.npz（2000 帧 × 50 路）
        │  get_rff
        ▼
data2/DUTxx.npz（amplitude / phase，50 帧滑窗平均）
```

每次运行都会在 `OUTPUT_BASE` 下新建时间戳目录。建议先用单台设备跑通，确认 `pre_data` 中 `ap` 的形状为 `(2000, 50)`，再批量执行。

**6. 校验结果**

查看根目录的 `设备筛选汇总.csv`：`status` 应为 `ok`、`saved_count` 应为 2000。若为 `insufficient`，表示该设备在最低阈值 0.03 下仍不足 2000 帧，结果会落在 `insufficient_data/` 下。

**7. 读取结果**

```python
import numpy as np
data = np.load(".../pre_data/los/DUT01.npz")
print(data["ap"].shape)      # (2000, 50)
```

仓库中的 `Preprocessed CSI` 与该 npz 里的 `ap` / `sta` 对应，列顺序见「字段说明」。

**常见问题**

- 输出目录中已存在同名分组时，脚本会跳过该分组（日志显示"已存在，跳过处理该文件夹"），重复实验请换 `OUTPUT_BASE` 或清理旧目录。
- 帧数不足 2000 时不报错，只写入 `insufficient_data/`，需回查原始数据质量。

## 可重复性注意事项

1. **不要按帧随机划分训练 / 测试**：50 ms 采一帧，相邻帧高度相关；随机切分会导致数据泄露，应按时间区块或采集会话切分。
2. **编码固定**：CSV 为 UTF-8 with BOM，读取必须 `utf-8-sig`。
3. **行尾固定**：仓库 `.gitattributes` 已锁 `*.csv -text`，克隆后请勿用工具批量转换行尾。
4. **类别集合一致**：跨域实验时源域与目标域的 DUT 集合应保持一致。
5. **帧序号可回绕**：序列号为模 32768，单次连续采集超过约 27 min 时需注意序号重置。
6. **筛选阈值逐设备不同**：皮尔逊阈值从 0.88 起逐级放宽直至筛够 2000 帧，复现时应记录每台设备的最终阈值，而非统一按 0.88 处理。

## 贡献与致谢

欢迎针对数据标注、字段说明或复现流程提交 issue 与修正建议。提交时请注明所用环境、执行的命令以及涉及的文件路径；请勿附带原始采集数据、个人信息或未经授权的设备信息。

数据采集使用 ESP32 开发板与 ESP-IDF v4.4.2 完成，预处理在 Python 环境下借助 NumPy、SciPy、PyWavelets 实现，在此一并致谢。
