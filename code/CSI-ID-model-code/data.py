"""AP-side CSI window features and the fixed experiment split."""
import hashlib
from dataclasses import dataclass

import numpy as np
import pandas as pd

SCENES = {"Cabled": "Cabled", "LoS": "LoS", "NLoS": "NLoS", "Move": "Mobility"}
AIR = ("LoS", "NLoS", "Move")
WINDOW = 20
TRAIN = slice(0, 79)
TEST = slice(80, 100)
DEVICES = np.arange(1, 15)
TEST_SEEDS = (42, 43, 44)
REAL = [f"AP_csi{k}real" for k in range(50)]
IMAG = [f"AP_csi{k}imag" for k in range(50)]


def window_data(path):
    table = pd.read_csv(path, usecols=REAL + IMAG, dtype=np.float64)
    if table.shape != (2000, 100) or not np.isfinite(table.values).all():
        raise ValueError(f"Unexpected data in {path}: {table.shape}")
    z = table[REAL].to_numpy() + 1j * table[IMAG].to_numpy()
    z = np.ascontiguousarray(z.reshape(-1, WINDOW, 50))
    hashes = [hashlib.blake2b(w.tobytes(), digest_size=16).digest() for w in z]
    amplitude = np.abs(z)
    if np.any(amplitude.max(axis=2) == 0):
        raise ValueError(f"Zero-energy frame in {path}")
    valid = amplitude > 0
    # A complex unit vector represents phase without a discontinuity at +/-pi.
    unit = np.divide(z, amplitude, out=np.zeros_like(z), where=valid)
    phase = unit.sum(axis=1) / np.maximum(valid.sum(axis=1), 1)
    return np.hstack((amplitude.mean(axis=1), phase.real, phase.imag)), hashes


def read_scene(folder):
    train, test, train_hashes, test_hashes = [], [], set(), set()
    for device in DEVICES:
        x, hashes = window_data(folder / f"DUT{device:02d}.csv")
        train.append(x[TRAIN])
        test.append(x[TEST])
        train_hashes.update(hashes[TRAIN])
        test_hashes.update(hashes[TEST])
    return np.vstack(train), np.vstack(test), train_hashes, test_hashes


@dataclass(frozen=True)
class Config:
    lr: float
    dropout: float = 0.2
    weight_decay: float = 0.1
    epochs: int = 60
    augmentation_multiplier: float = 4.0


CONFIGS = {
    'Cabled': Config(lr=0.003, epochs=30, augmentation_multiplier=1.0),
    'LoS': Config(lr=0.003),
    'NLoS': Config(lr=0.003),
    'Move': Config(lr=0.001),
}
