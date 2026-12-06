# 代码运行流程

本文档按实际执行顺序说明从采集到出结果的完整链路：`code/STA_CSI/` → `code/pre_fun.py` → `code/CSI-ID-model-code/`。`figures/` 仅作采集环境背景，不出现在主流程中。本文不重复各子项目 README 的内容，细节以对应文件为准。

---

## 1. 代码整体介绍

三段式流水线，每段的产物就是下一段的输入：

| 阶段 | 代码位置 | 职责 | 产物 |
|---|---|---|---|
| ① 采集 | `code/STA_CSI/AP`、`code/STA_CSI/STA` | AP 与 STA 各自接收 CSI，经网络交换后按行打印 | 逐行 JSON 文本 |
| ② 预处理 | `code/pre_fun.py` | 清洗、复数复原、子载波选择与归一化、帧质量筛选 | `filtered/*.npz`、`pre_data/*.npz`、`data2/*.npz` |
| ③ 识别 | `code/CSI-ID-model-code/` | 特征窗口化、模型训练、同条件与跨场景评测 | `results/*.csv` |

`data/Raw CSI/` 不进入上述计算链路，仅作原始存档；`figures/` 中的两张图只用于交代采集环境与四种布局。

---

## 2. 阶段一：STA_CSI 采集

### 2.1 运行环境

本阶段依赖完整的 ESP-IDF 工具链，不是纯 Python 项目，需要提前就绪：

| 项目 | 要求 |
|---|---|
| ESP-IDF | v4.4.2，需可执行 `idf.py` |
| 环境激活 | 脚本首行通过 `. $HOME/esp/esp-idf/export.sh` 激活，路径需按本机安装位置修改 |
| 串口 | 两个 USB 串口分别对应 AP 与 STA，脚本中默认 `/dev/ttyUSB0`、`/dev/ttyUSB1` |
| 驱动 | Windows 下需安装 CP210x 或 CH34x 串口驱动 |

### 2.2 配置

`code/STA_CSI/AP/main/config.ini` 是唯一的运行时配置入口：

```ini
[esp]
esp_wifi_ssid=example_ssid_cxd
[app]
role_index=0
mode_index=0
peer_ip=192.168.31.5
```

`peer_ip` 需改为实际对端地址；`role_index` / `mode_index` 决定角色与工作模式。串口波特率等硬件参数在 `sdkconfig` 中。

### 2.3 操作步骤

```bash
# AP 端
cd code/STA_CSI/AP
./flash.sh            # fullclean + build + 烧录（/dev/ttyUSB0）
./monitor.sh          # 观察串口输出

# STA 端
cd code/STA_CSI/STA
./gather_csi.sh       # build + 烧录 + 串口输出 tee 到文件（/dev/ttyUSB1）
```

### 2.4 输出与去向

串口按行输出 JSON。每行含 `AP_csiArray` 与 `STA_csiArray` 两个数组，各 132 个元素，前 4 个为非 CSI 字段。落盘后按设备编号命名为 `01.txt`–`14.txt`，作为阶段二的输入。

> 说明：`code/STA_CSI/AP/README.md` 与 `STA/README.md` 仍是 ESP-IDF 示例工程的原文件，未描述本工程的采集逻辑，暂不可作为使用说明；实际参数以 `main/scan.c` 与 `config.ini` 为准。

---

## 3. 阶段二：pre_fun.py 预处理

运行环境为 Python 3.9 及以上，需 numpy、scipy、pandas、PyWavelets、loguru（详见第 7 节）。

### 3.1 输入

逐行 JSON 文本，目录内文件名为 `01.txt`–`14.txt`（同名 `.csv` 存在时优先读 `.txt`）。每行须同时含两个 132 元素的数组。

### 3.2 配置

编辑 `code/pre_fun.py` 顶部四项，建议全部使用项目内相对路径：

```python
INPUT_DIR   = Path("data/raw/AP01-1/LoS")   # 逐行 JSON 所在目录
OUTPUT_BASE = Path("outputs")               # 输出根目录
GROUP_NAME  = "los"                         # 本次运行的分组名
DEVICE_IDS  = range(1, 15)                  # 01.txt 至 14.txt
```

### 3.3 运行

```bash
python code/pre_fun.py
```

每次运行在 `OUTPUT_BASE` 下新建时间戳目录，因此重复实验不会覆盖旧结果；同名分组已存在时该分组会被跳过。

### 3.4 各级产物与去向

| 顺序 | 产物 | 内容 | 去向 |
|---|---|---|---|
| 1 | `filtered/DUTxx.txt` | 通过 JSON 校验的原始行 | 内部使用 |
| 2 | `filtered/DUTxx_来源索引.json` | 源文件 SHA256 与每帧原始行号 | 溯源、校验 |
| 3 | `filtered/DUTxx.npz` | `ap` / `sta`，各 64 路复数 | 阶段二内部 |
| 4 | `pre_data/DUTxx.npz` | 2000 帧 × 50 路，含质量指标与阈值 | **供导出 CSV** |
| 5 | `pre_data/DUTxx_帧索引.csv` | 逐帧原始行号、皮尔逊系数、残差 | 人工核对 |
| 6 | `pre_data/DUTxx_筛选说明.json` | 最终阈值、候选数、缺失原因 | 复现依据 |
| 7 | `data2/DUTxx.npz` | RFF 特征（`amplitude` / `phase`） | 下游 RFF 研究 |
| 8 | `设备筛选汇总.csv`、`运行日志.txt` | 各设备状态与运行记录 | 全局核对 |

### 3.5 与仓库 CSV 的衔接缺口

`data/Preprocessed CSI/` 中的 200 列 CSV 对应上表第 4 项 `pre_data/*.npz`，但**从 npz 导出该 CSV 的脚本不在本仓库内**。若需从原始 JSON 完整复现仓库数据，必须补上这一步：读取 `pre_data/DUTxx.npz` 的 `ap` / `sta`，按 `AP_csi0imag, AP_csi0real, …` 的列序写出 2000 行、200 列的 CSV（列定义见主 README「字段说明」）。

---

## 4. 阶段三：CSI-ID-model-code 识别

运行环境为 Python 3.12 或 3.13，依赖按该目录下的 `requirements.txt` 安装（torch 2.9.0 CPU 等），详见第 7 节。

### 4.1 输入

`data/Preprocessed CSI/<AP 目录>/<场景>/DUTxx.csv`。读取时只取 AP 侧 50 组实部/虚部，要求文件恰为 2000 行、100 列，且无非有限值。

### 4.2 运行

```bash
cd code/CSI-ID-model-code

# 小型 MLP 基准：同条件 + 跨场景
python benchmark.py --data "../../data/Preprocessed CSI" --ap-channel AP01-1

# 直连参考重放：跨场景
python cabled_replay.py --data "../../data/Preprocessed CSI" --ap-channel AP01-1
```

### 4.3 输出

默认写入 `results/benchmark/` 与 `results/cabled_replay/`，各含：

| 文件 | 内容 |
|---|---|
| `predictions.csv` | 逐窗口预测（源、目标、种子、真实设备、预测设备） |
| `scores_by_seed.csv` | 每个方向、每个种子的准确率 |
| `summary.csv` | 方向汇总（均值与标准差） |

可与 `verified_results/` 下的四个同类 CSV 直接对照。

### 4.4 细节指引

特征构造、窗口划分、超参、模型结构与融合权重均在该目录自带的 `README.md` 中有完整说明，此处不再展开。

---

## 5. 端到端复现清单

```text
① 烧录 AP 与 STA（config.ini 中的 peer_ip 指向 STA）
② 按场景摆位，运行采集脚本，得到 01.txt … 14.txt
③ 修改 pre_fun.py 顶部四项 → python code/pre_fun.py
④ 从 pre_data/*.npz 导出 200 列 CSV（当前需自行补脚本）
⑤ 整理为 <AP 目录>/<场景>/DUTxx.csv 结构
⑥ cd code/CSI-ID-model-code → 运行 benchmark.py / cabled_replay.py
⑦ 与 verified_results/ 对照，或与论文数值比对
```

---

## 6. 已知衔接问题（运行前需处理）

| 编号 | 问题 | 影响 | 处理方式 |
|---|---|---|---|
| 1 | 模型代码期望场景目录名为 `zl / los / nolos / move`，仓库实际为 `Cabled / LoS / NLoS / Mobility` | 直接运行会因目录不存在而失败 | 改 `data.py` 的 `SCENES` 映射，或在数据目录建同义链接 |
| 2 | 模型代码默认 `--ap-channel AP01-1`，其说明称"固定 AP01 和信道 1"，与主 README 记载的"信道 11"不一致 | 采集口径存疑，影响结果可比性 | 确认目录后缀是否为信道号后再定稿 |
| 3 | npz → 200 列 CSV 的导出步骤缺失（见 3.5） | 无法从原始 JSON 端到端复现仓库 CSV | 补齐转换脚本 |

---

## 7. 运行环境与配置

三套环境彼此独立，按阶段分别准备。

| 用途 | 环境 | 关键依赖 |
|---|---|---|
| 固件编译与烧录 | ESP-IDF v4.4.2（`idf.py` 可用） | 官方 ESP-IDF 工具链、串口驱动 |
| 数据预处理 | Python 3.9 及以上 | numpy、scipy、pandas、PyWavelets、loguru |
| 模型训练与评测 | Python 3.12 或 3.13 | 按 `code/CSI-ID-model-code/requirements.txt` 安装（torch 2.9.0 CPU 等） |

模型侧环境只需安装一次：

```bash
cd code/CSI-ID-model-code
python -m pip install -r requirements.txt
```

目录约定（上文所有路径以此为准）：

```
CSI/
├── data/Raw CSI/          原始帧级数据（504 个 CSV）
├── data/Preprocessed CSI/ 预处理数据（504 个 CSV）
├── code/STA_CSI/          采集固件
├── code/pre_fun.py        预处理脚本
├── code/CSI-ID-model-code/ 识别模型与评测
├── figures/               采集环境照片与布局示意
└── docs/                  本文件
```

关于路径的两点约定：

- 仓库内不保留任何绝对路径。`pre_fun.py` 的四个配置项与模型侧的 `--data` 参数均使用相对路径，工作目录分别为仓库根目录与 `code/CSI-ID-model-code/`。
- 固件侧的 `.sh` 脚本中仍写有 `$HOME/esp/esp-idf/export.sh` 与 `/dev/ttyUSB0`、`/dev/ttyUSB1`，属于硬件相关配置，换机器时必须修改。

---

## 8. 其他说明

- `figures/` 中两张图仅用于说明采集环境与四种布局，不参与任何代码执行。
- `data/Raw CSI/` 不进入本流程的计算链路，仅作原始存档，供字段核对与二次处理使用。
