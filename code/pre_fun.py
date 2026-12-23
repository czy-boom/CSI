"""读取 AP 侧 DUTxx.csv，生成 pre_data 和 data2。运行方式为 python pre_fun_ap.py。"""

import csv
from datetime import datetime
from pathlib import Path
from tempfile import TemporaryDirectory

import numpy as np


# 处理整组 DUT01 至 DUT14 时，将 DEVICE_IDS 改为 range(1, 15)。
INPUT_DIR = Path(__file__).resolve().parent
OUTPUT_BASE = Path(__file__).resolve().parent
GROUP_NAME = "Cabled"
DEVICE_IDS = (1,)

TARGET_FRAMES = 2000
WINDOW = 50
SUBCARRIERS = np.r_[39:64, 2:27]
PHASE_INDICES = np.r_[-25:0, 1:26]


def ap_columns(count):
    return [f"AP_csi{k}{part}" for k in range(count) for part in ("imag", "real")]


def read_ap_csv(path):
    """按表头还原复数，保持文件中的采集顺序。"""
    required = ["frame_index_0based", "AP_RSSI", "AP_noise", "AP_mark"] + ap_columns(64)
    frames = []
    with path.open(encoding="utf-8-sig", newline="") as stream:
        reader = csv.reader(stream)
        header = [field.strip() for field in next(reader, [])]
        if len(set(header)) != len(header):
            raise ValueError(f"{path} 表头含重复列")
        missing = [field for field in required if field not in header]
        if missing:
            raise ValueError(f"{path} 缺少原始 AP 字段 {missing[:5]}")
        columns = [header.index(field) for field in required]
        for row in reader:
            if not row:
                continue
            if len(row) != len(header):
                raise ValueError(f"{path} 第 {reader.line_num} 行列数与表头不符")
            try:
                values = np.array([row[i] for i in columns], dtype=np.float64)
            except ValueError as error:
                raise ValueError(f"{path} 第 {reader.line_num} 行含非数字字段") from error
            if not np.isfinite(values).all():
                raise ValueError(f"{path} 第 {reader.line_num} 行含 NaN 或无穷值")
            frames.append(values[5::2] + 1j * values[4::2])
    if not frames:
        raise ValueError(f"{path} 没有数据帧")
    return np.asarray(frames)


def csi_pre(raw):
    """沿用原脚本的 AP 子载波顺序、逐帧功率归一化和相位校正。"""
    selected = raw[:, SUBCARRIERS]
    power = np.mean(np.abs(selected) ** 2, axis=1)
    valid = np.isfinite(power) & (power > 1e-10)
    # 单侧数据无法计算 AP–STA 残差和 Pearson 相关性。按原顺序取有效帧。
    indices = np.flatnonzero(valid)[:TARGET_FRAMES]
    frames = selected[indices]
    amplitude = np.abs(frames) / np.sqrt(power[indices, None])
    phase = np.unwrap(np.angle(frames), axis=1)
    slope = (phase[:, -1:] - phase[:, :1]) / (PHASE_INDICES[-1] - PHASE_INDICES[0])
    corrected = phase - slope * PHASE_INDICES - phase.mean(axis=1, keepdims=True)
    corrected -= corrected.mean(axis=1, keepdims=True)
    return amplitude * np.exp(1j * corrected)


def save_pre_data(path, frames):
    rows = np.empty((len(frames), 2 * frames.shape[1]))
    rows[:, 0::2] = frames.imag
    rows[:, 1::2] = frames.real
    with path.open("x", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(ap_columns(frames.shape[1]))
        writer.writerows(rows)


def ap_window_features(frames):
    """单侧幅相特征，保留原 NPZ 形状 (窗口数, 1, 50)。不计算双侧小波对数差。"""
    # 与原 data2 一样，在滑窗前跳过含零子载波的帧。
    frames = frames[np.all(frames != 0, axis=1)]
    if len(frames) < WINDOW:
        raise ValueError(f"仅有 {len(frames)} 帧可用于 data2，至少需要 {WINDOW} 帧")

    def moving_mean(values):
        windows = np.lib.stride_tricks.sliding_window_view(values, WINDOW, axis=0)
        return windows.mean(axis=-1)[:, None, :]

    amplitude = np.abs(frames)
    # 用单位相量的方向求圆均值，避免相位跨越 ±π 时出现跳变。
    phase = np.angle(moving_mean(frames / amplitude))
    return moving_mean(amplitude), phase


def main():
    inputs = [INPUT_DIR / f"DUT{device:02d}.csv" for device in DEVICE_IDS]
    if not inputs or len(set(inputs)) != len(inputs):
        raise ValueError("DEVICE_IDS 需要包含至少一个设备编号且不能重复")
    if not GROUP_NAME or Path(GROUP_NAME).name != GROUP_NAME or GROUP_NAME == "..":
        raise ValueError("GROUP_NAME 应为单个目录名，例如 Cabled")
    for path in inputs:
        if not path.is_file():
            raise FileNotFoundError(f"找不到 {path}，请检查 INPUT_DIR 和 DEVICE_IDS")

    OUTPUT_BASE.mkdir(parents=True, exist_ok=True)
    # 整组成功后才发布本次结果，失败时清理本次临时文件。
    with TemporaryDirectory(dir=OUTPUT_BASE, prefix=".ap_tmp_") as temp:
        staging = Path(temp) / "results"
        pre_dir = staging / "pre_data" / GROUP_NAME
        feature_dir = staging / "data2" / GROUP_NAME
        pre_dir.mkdir(parents=True)
        feature_dir.mkdir(parents=True)
        print("data2 使用 AP 幅度均值和相位圆均值，窗口为 50 帧，步长为 1 帧。")
        for path in inputs:
            raw = read_ap_csv(path)
            frames = csi_pre(raw)
            if len(frames) < TARGET_FRAMES:
                print(f"提示：{path.name} 仅有 {len(frames)} 个有效帧，未达到模型要求的 {TARGET_FRAMES} 帧。")
            if len(raw) > TARGET_FRAMES:
                print(f"{path.name} 按输入顺序最多保留 {TARGET_FRAMES} 个有效帧。")
            try:
                amplitude, phase = ap_window_features(frames)
            except ValueError as error:
                raise ValueError(f"{path.name} 处理失败：{error}") from error
            save_pre_data(pre_dir / path.name, frames)
            np.savez(feature_dir / f"{path.stem}.npz", amplitude=amplitude, phase=phase)
            print(f"{path.stem} 输入 {len(raw)} 帧，pre_data {len(frames)} 帧，data2 {len(amplitude)} 个窗口")

        output = OUTPUT_BASE / datetime.now().strftime("run_%Y%m%d_%H%M%S_%f")
        staging.rename(output)
    print(f"结果目录：{output}")


if __name__ == "__main__":
    main()
