# 代码运行流程

从采集到出结果，代码按三段推进：`code/STA_CSI/` → `code/pre_fun.py` → `code/CSI-ID-model-code/`。`figures/` 只交代采集环境，不在链路中。细节以各子项目的 README 为准，本文不重复。

---

## 1. 代码整体介绍

每段的产物即下一段的输入。

| 阶段 | 位置 | 职责 | 产物 |
|---|---|---|---|
| ① 采集 | `code/STA_CSI/AP`、`STA` | 两端各自接收 CSI，网络交换后按行打印 | 逐行 JSON 文本 |
| ② 预处理 | `code/pre_fun.py` | 清洗、复数复原、子载波选择、帧筛选 | `filtered/`、`pre_data/`、`data2/` |
| ③ 识别 | `code/CSI-ID-model-code/` | 窗口化、训练、同条件与跨场景评测 | `results/*.csv` |

`data/Raw CSI/` 是原始存档，不参与计算。

---

## 2. 阶段一：STA_CSI 采集

### 2.1 运行环境

固件工程依赖 ESP-IDF 工具链，不是 Python 项目。

| 项目 | 要求 |
|---|---|
| ESP-IDF | v4.4.2，`idf.py` 可用 |
| 环境激活 | `. $HOME/esp/esp-idf/export.sh`，路径按本机改 |
| 串口 | AP、STA 各占一个，脚本默认 `/dev/ttyUSB0`、`/dev/ttyUSB1` |
| 驱动 | Windows 需 CP210x 或 CH34x |

### 2.2 配置

唯一入口是 `AP/main/config.ini`：

```ini
[esp]
esp_wifi_ssid=example_ssid_cxd
[app]
role_index=0
mode_index=0
peer_ip=192.168.31.5
```

`peer_ip` 改为对端实际地址。串口波特率等参数在 `sdkconfig`。

### 2.3 运行

```bash
cd code/STA_CSI/AP
./flash.sh            # fullclean + build + 烧录（ttyUSB0）
./monitor.sh          # 查看串口输出

cd code/STA_CSI/STA
./gather_csi.sh       # 烧录 + 串口输出 tee 到文件（ttyUSB1）
```

### 2.4 输出

串口逐行输出 JSON：`AP_csiArray` 与 `STA_csiArray` 各 132 个元素，前 4 个非 CSI。落盘后按设备编号命名 `01.txt`–`14.txt`，交给阶段二。

> `AP/README.md` 与 `STA/README.md` 仍是 ESP-IDF 示例原文件，不描述本工程；实际行为以 `main/scan.c` 与 `config.ini` 为准。

---

## 3. 阶段二：pre_fun.py 预处理

环境为 Python 3.9+ 与 numpy、scipy、pandas、PyWavelets、loguru（见第 7 节）。

### 3.1 输入

逐行 JSON，文件名 `01.txt`–`14.txt`（同名 `.csv` 优先读 `.txt`），每行含两个 132 元素数组。

### 3.2 配置

改 `pre_fun.py` 顶部四项，用相对路径：

```python
INPUT_DIR   = Path("data/raw/AP01-1/LoS")
OUTPUT_BASE = Path("outputs")
GROUP_NAME  = "los"
DEVICE_IDS  = range(1, 15)
```

### 3.3 运行

```bash
python code/pre_fun.py
```

每次运行新建时间戳目录，不覆盖旧结果；同名分组已存在则跳过。

### 3.4 产物与去向

| 产物 | 内容 | 去向 |
|---|---|---|
| `filtered/DUTxx.txt` | 通过校验的原始行 | 内部 |
| `filtered/DUTxx_来源索引.json` | 源文件 SHA256、逐帧原始行号 | 溯源 |
| `filtered/DUTxx.npz` | `ap` / `sta`，各 64 路复数 | 内部 |
| `pre_data/DUTxx.npz` | 2000 帧 × 50 路，含质量指标与阈值 | **导出 CSV** |
| `pre_data/DUTxx_帧索引.csv` | 行号、皮尔逊系数、残差 | 核对 |
| `pre_data/DUTxx_筛选说明.json` | 最终阈值、候选数、缺失原因 | 复现依据 |
| `data2/DUTxx.npz` | RFF 特征（`amplitude` / `phase`） | 下游 RFF |
| `设备筛选汇总.csv`、`运行日志.txt` | 各设备状态与运行记录 | 全局核对 |

### 3.5 衔接缺口

`data/Preprocessed CSI/` 的 200 列 CSV 对应 `pre_data/*.npz`，但**导出该 CSV 的脚本不在仓库内**。要从原始 JSON 完整复现，须补一步：读 `pre_data/DUTxx.npz` 的 `ap` / `sta`，按 `AP_csi0imag, AP_csi0real, …` 列序写出 2000 × 200 的 CSV（列定义见主 README「字段说明」）。

---

## 4. 阶段三：CSI-ID-model-code 识别

环境为 Python 3.12/3.13，依赖见 `requirements.txt`（torch 2.9.0 CPU 等），详见第 7 节。

### 4.1 输入

`data/Preprocessed CSI/<AP 目录>/<场景>/DUTxx.csv`。只取 AP 侧 50 组实部/虚部，要求恰为 2000 行、100 列且无非有限值。

### 4.2 运行

```bash
cd code/CSI-ID-model-code

python benchmark.py --data "../../data/Preprocessed CSI" --ap-channel AP01-1
python cabled_replay.py --data "../../data/Preprocessed CSI" --ap-channel AP01-1
```

### 4.3 输出

`results/benchmark/` 与 `results/cabled_replay/` 各三个文件：

| 文件 | 内容 |
|---|---|
| `predictions.csv` | 逐窗口预测（源、目标、种子、真值、预测） |
| `scores_by_seed.csv` | 每方向每种子准确率 |
| `summary.csv` | 方向汇总（均值、标准差） |

可与 `verified_results/` 的四个同类 CSV 对照。

### 4.4 细节

特征、窗口划分、超参、模型结构、融合权重见该目录 `README.md`。

---

## 5. 端到端复现

```text
① 烧录 AP 与 STA（peer_ip 指向 STA）
② 按场景摆位，采集得 01.txt … 14.txt
③ 改 pre_fun.py 四项 → python code/pre_fun.py
④ 由 pre_data/*.npz 导出 200 列 CSV（需自行补脚本）
⑤ 整理为 <AP 目录>/<场景>/DUTxx.csv
⑥ cd code/CSI-ID-model-code → 跑 benchmark.py / cabled_replay.py
⑦ 对照 verified_results/ 或论文数值
```

---

## 6. 已知衔接问题

| 问题 | 影响 | 处理 |
|---|---|---|
| 模型代码要 `zl / los / nolos / move`，仓库为 `Cabled / LoS / NLoS / Mobility` | 目录不存在，直接报错 | 改 `data.py` 的 `SCENES`，或建同义链接 |
| 模型默认 `--ap-channel AP01-1` 并称"信道 1"，主 README 记"信道 11" | 采集口径存疑 | 确认后缀是否为信道号 |
| npz → 200 列 CSV 导出缺失（见 3.5） | 无法端到端复现仓库 CSV | 补脚本 |

---

## 7. 运行环境与配置

三套环境彼此独立。

| 用途 | 环境 | 依赖 |
|---|---|---|
| 固件 | ESP-IDF v4.4.2 | 工具链、串口驱动 |
| 预处理 | Python 3.9+ | numpy、scipy、pandas、PyWavelets、loguru |
| 模型 | Python 3.12/3.13 | `code/CSI-ID-model-code/requirements.txt` |

```bash
cd code/CSI-ID-model-code
python -m pip install -r requirements.txt
```

目录：

```
CSI/
├── data/Raw CSI/           原始数据（504 CSV）
├── data/Preprocessed CSI/  预处理数据（504 CSV）
├── code/STA_CSI/           采集固件
├── code/pre_fun.py         预处理脚本
├── code/CSI-ID-model-code/ 识别模型与评测
├── figures/                采集环境图
└── docs/                   本文档
```

路径约定两条：

- Python 侧不保留绝对路径。`pre_fun.py` 的四项与模型 `--data` 均用相对路径，工作目录分别为仓库根与 `code/CSI-ID-model-code/`。
- 固件 `.sh` 中写死 `$HOME/esp/esp-idf/export.sh` 与串口编号，属硬件配置，换机器必改。
