# CSI-ID 设备识别模型代码

本包整理了论文使用的小型 MLP 基准和有线直连参考重放模型。两个模型都使用 AP 端 CSI，按 20 帧构造窗口，每个窗口输入 150 维特征。特征依次为 50 个子载波的平均幅度，以及各子载波单位相位向量的均值实部和虚部。

| 文件 | 用途 |
|---|---|
| `benchmark.py` | 小型 MLP、余弦分类头、幅相增强和训练代码 |
| `cabled_replay.py` | 偏移感知白化、同设备对齐、直连参考重建和分数融合 |
| `data.py` | CSV 字段、窗口特征提取、数据划分和场景训练配置 |
| `evaluate.py` | 评估流程及准确率汇总 |
| `verified_results/` | 用原始项目的预处理 CSV 跑出的每个方向与每个随机种子的结果 |

## 运行

建议使用 Python 3.12 或 3.13。参考环境为 Python 3.13 和 PyTorch 2.9.0 CPU。进入解压后的目录，再运行：

```powershell
python -m pip install -r requirements.txt
python benchmark.py --data "你的CSI预处理数据目录"
python cabled_replay.py --data "你的CSI预处理数据目录"
```

`--data` 指向直接包含 `AP01-1` 的目录。所需目录结构如下：

```text
你的CSI预处理数据目录/
  AP01-1/
    zl/      DUT01.csv ... DUT14.csv
    los/     DUT01.csv ... DUT14.csv
    nolos/   DUT01.csv ... DUT14.csv
    move/    DUT01.csv ... DUT14.csv
```

每个 CSV 需要 2,000 条观测和 50 对 `AP_csi0real`、`AP_csi0imag` 到 `AP_csi49real`、`AP_csi49imag` 的字段。数据包需单独提供。默认固定 AP01 和信道 1，可用 `--ap-channel` 指定另一组目录。每台设备使用前 79 个窗口训练，第 80 个留作间隔，最后 20 个测试。两个入口均使用随机种子 42、43、44。训练会从头开始。

`benchmark.py` 评估四种同条件识别和六个无线跨场景方向。`cabled_replay.py` 用直连与一个源无线场景训练，在其余两个无线场景测试，并在全部六个方向使用论文表格对应的单模型配置。部署时模型接收无线 CSI 窗口，并用训练期间保存的有线参考与源场景原型计算分数。

两条命令分别在 `results/benchmark/` 和 `results/cabled_replay/` 输出逐窗口预测、逐种子准确率和汇总表。可用 `--out` 改输出路径。

## 核对结果

在 AP01、信道 1 重跑，小型 MLP 的四场景同条件总体准确率为 97.50%。六个跨场景方向汇总后，小型 MLP 为 37.32% ± 0.89%，直连参考重放为 72.52% ± 0.48%。标准差按三个种子的总体准确率计算。

