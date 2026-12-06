"""Compact MLP benchmark with a cosine classification head."""
from functools import partial

import numpy as np
from sklearn.preprocessing import StandardScaler
import torch
from torch import nn
from torch.nn import functional as F

from data import CONFIGS, DEVICES

BATCH = 256
TONES = 50
NOISE_FRACTION = 0.75
AUGMENT_PROBABILITY = 0.5
KNOTS = 6


class CosineMLP(nn.Module):
    def __init__(self, input_dim, hidden_dim=192, embedding_dim=80):
        super().__init__()
        self.encoder = nn.Sequential(nn.Linear(input_dim, hidden_dim), nn.LayerNorm(hidden_dim),
                                     nn.GELU(), nn.Dropout(0.2), nn.Linear(hidden_dim, embedding_dim))
        self.head = nn.Linear(embedding_dim, len(DEVICES), bias=False)

    def forward(self, x):
        return F.normalize(self.encoder(x), dim=1) @ F.normalize(self.head.weight, dim=1).T


@torch.inference_mode()
def predict(fitted, test):
    model, scaler = fitted
    x = torch.from_numpy(scaler.transform(np.vstack(test)).astype(np.float32))
    return np.concatenate([model(batch).argmax(dim=1).numpy() for batch in x.split(2048)]) + 1


def training_scales(inputs):
    assert inputs.shape[-1] == 3 * TONES
    amplitude, i, q = np.split(inputs, 3, axis=-1)
    log_amplitude = np.log(amplitude.clip(1e-6))
    amplitude_delta = np.diff(log_amplitude, axis=1)
    amplitude_delta -= amplitude_delta.mean(axis=-1, keepdims=True)
    phase = i + 1j * q
    phase_delta = np.angle(phase[:, 1:] * phase[:, :-1].conj())
    valid = (abs(phase[:, 1:]) >= 0.2) & (abs(phase[:, :-1]) >= 0.2)
    n_valid = valid.sum(axis=-1)
    assert (n_valid > 0).any()
    phase_rms = np.sqrt((phase_delta**2 * valid).sum(axis=-1)[n_valid > 0] / n_valid[n_valid > 0])
    gain_std = np.median(np.sqrt((amplitude_delta**2).mean(axis=-1)))
    phase_std = np.median(phase_rms)
    return min(NOISE_FRACTION * gain_std, 0.20), min(NOISE_FRACTION * phase_std, 0.30)


def prepare_augmentation(inputs, scaler, seed, strength=1.0):
    gain_std, phase_std = training_scales(inputs)
    gain_std, phase_std = min(strength * gain_std, 0.20), min(strength * phase_std, 0.30)
    mean = torch.as_tensor(scaler.mean_, dtype=torch.float32)
    scale = torch.as_tensor(scaler.scale_, dtype=torch.float32)
    tones = torch.tensor([*range(-25, 0), *range(1, 26)], dtype=torch.float32)
    generator = torch.Generator().manual_seed(100_000 + seed)

    def augment(batch):
        # Keep augmentation randomness separate from initialization, shuffling and dropout.
        perturbation = torch.randn((len(batch), 2, KNOTS), generator=generator)
        gain, phase = F.interpolate(perturbation, size=TONES, mode='linear', align_corners=True).unbind(1)
        phase = phase - (phase[:, -1:] - phase[:, :1]) * tones / 50
        gain = gain - gain.mean(1, keepdim=True)
        phase = phase - phase.mean(1, keepdim=True)
        apply = torch.rand((len(batch), 1), generator=generator) < AUGMENT_PROBABILITY
        gain *= apply * gain_std / gain.square().mean(1, keepdim=True).sqrt().clamp_min(1e-6)
        phase *= apply * phase_std / phase.square().mean(1, keepdim=True).sqrt().clamp_min(1e-6)

        amplitude, i, q = (batch * scale + mean).split(TONES, dim=-1)
        changed_amp = amplitude * gain.exp()
        changed_amp *= amplitude.norm(dim=1, keepdim=True) / changed_amp.norm(dim=1, keepdim=True).clamp_min(1e-6)
        cos, sin = phase.cos(), phase.sin()
        changed = torch.cat((changed_amp, i*cos - q*sin, i*sin + q*cos), dim=1)
        return torch.where(apply, (changed - mean) / scale, batch)

    return augment


def train(inputs, params, epochs, seed, validation=None, augmentation=None, model_factory=CosineMLP):
    lr, dropout, decay = params
    scaler = StandardScaler().fit(np.vstack(inputs))

    def transform(array):
        x = torch.from_numpy(scaler.transform(np.vstack(array)).astype(np.float32))
        y = torch.arange(len(DEVICES)).repeat_interleave(array.shape[1])
        return x, y

    x, y = transform(inputs)
    augment = augmentation(inputs, scaler, seed) if augmentation is not None else None
    if validation is not None:
        xv, yv = transform(validation)
    torch.manual_seed(seed)
    net = model_factory(x.shape[1])
    net.encoder[3].p = dropout
    optimizer = torch.optim.AdamW(net.parameters(), lr=lr, weight_decay=decay)
    reports = []
    for epoch in range(1, max(epochs) + 1):
        for idx in torch.randperm(len(x)).split(BATCH):
            optimizer.zero_grad(set_to_none=True)
            batch = x[idx]
            if augment is not None:
                batch = augment(batch)
            loss = F.cross_entropy(14.0 * net(batch), y[idx])
            loss.backward()
            optimizer.step()
        if validation is not None and epoch in epochs:
            net.eval()
            with torch.inference_mode():
                logit = 14.0 * net(xv)
                reports.append((epoch, int((logit.argmax(1) == yv).sum()),
                                len(yv), F.cross_entropy(logit, yv).item()))
            net.train()
    return (net.eval(), scaler), reports


def fit_benchmark(inputs, scene, seed):
    """Train on labeled AP-side windows from a single scene."""
    config = CONFIGS[scene]
    model, _ = train(
        inputs, (config.lr, config.dropout, config.weight_decay),
        (config.epochs,), seed,
        augmentation=partial(prepare_augmentation, strength=config.augmentation_multiplier),
        model_factory=partial(CosineMLP, hidden_dim=64, embedding_dim=32),
    )
    return model


if __name__ == "__main__":
    from evaluate import main
    main("benchmark")
