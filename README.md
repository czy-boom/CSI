# CSI

基于 ESP32 采集的 Wi-Fi CSI（Channel State Information）数据集，含**原始帧级数据**与**预处理后数据**两套版本，用于射频指纹（RFF）识别与 CSI 感知研究。

数据组织为 9 个 AP 位置 × 4 种传播场景 × 14 位受试者，两套版本各 504 个 CSV 文件。

## 目录结构

```
Raw CSI/                    原始采集数据
└── AP01-1/
    ├── Cabled/             DUT01.csv … DUT14.csv
    ├── LoS/
    ├── NLoS/
    └── Mobility/

Preprocessed CSI/           预处理后数据（目录结构与 Raw 完全一致）
└── AP01-1/ ...
```

AP 目录共 9 个：`AP01-1`、`AP01-6`、`AP01-11`、`AP02-1`、`AP02-6`、`AP02-11`、`AP03-1`、`AP03-6`、`AP03-11`（后缀 1 / 6 / 11 的含义见「待补充参数」）。

## 数据规格

| 项目 | Raw CSI | Preprocessed CSI |
|---|---|---|
| 文件数 | 504 | 504 |
| 体积 | 762 MB | 1.8 GB |
| 列数 | 263 | 200 |
| 行数 | 2001（含表头，即 2000 帧） | 2001（含表头，即 2000 帧） |
| 编码 | UTF-8 with BOM | UTF-8 with BOM |

**Raw CSI 列构成（263 列）**

| 列 | 含义 |
|---|---|
| `frame_index_0based` | 帧序号，从 0 起 |
| `AP_RSSI` / `AP_noise` / `AP_mark` | AP 侧 RSSI、噪声底、标记 |
| `STA_RSSI` / `STA_noise` / `STA_mark` | STA 侧 RSSI、噪声底、标记 |
| `AP_csi0imag` … `AP_csi63real` | AP 侧 64 个子载波的 CSI 虚部 / 实部，交错排列（128 列） |
| `STA_csi0imag` … `STA_csi63real` | STA 侧 64 个子载波的 CSI 虚部 / 实部，交错排列（128 列） |

**Preprocessed CSI 列构成（200 列）**

| 列 | 说明 |
|---|---|
| `AP_csi0imag` … `AP_csi49real` | AP 侧 50 个子载波的 CSI 虚部 / 实部（100 列） |
| `STA_csi0imag` … `STA_csi49real` | STA 侧 50 个子载波的 CSI 虚部 / 实部（100 列） |

与原始数据相比，预处理版本**去除了 RSSI / noise / mark 等元数据列**，子载波由 64 个缩减为 50 个。具体预处理算子（子载波选择、归一化、相位处理等）见「待补充参数」。

## 读取示例

```python
import pandas as pd

# 注意 BOM：必须使用 utf-8-sig
df = pd.read_csv("Raw CSI/AP01-1/LoS/DUT01.csv", encoding="utf-8-sig")
print(df.shape)      # (2000, 263)
```

## 克隆

```bash
git clone https://github.com/czy-boom/CSI.git
```

## 待补充参数

以下信息需由采集者确认后填写，请勿凭目录名推断：

| 项目 | 取值 |
|---|---|
| 采集硬件 | 待补充 |
| 频段 / 信道 / 带宽 | 待补充 |
| 帧类型（如 QoS Data / Beamforming Report） | 待补充 |
| 射频衰减器配置 | 待补充 |
| AP 目录后缀 1 / 6 / 11 的含义 | 待补充 |
| 预处理流程与算子 | 待补充 |
| 受试者编号对应关系 | DUT01–DUT14，共 14 位 |

## 许可

私有数据集，未经作者许可不得对外分发。
