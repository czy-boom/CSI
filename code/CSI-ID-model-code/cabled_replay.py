"""Cabled-reference replay model with the configuration reported in the paper."""
from dataclasses import dataclass

import numpy as np
from scipy.fft import dct
from threadpoolctl import threadpool_limits
import torch
from torch import nn
from torch.nn import functional as F

from benchmark import CosineMLP
from data import CONFIGS, DEVICES

N_DEVICES = len(DEVICES)
REC_WEIGHT = 0.60
ALIGN_WEIGHT = 0.30


class ReplayMLP(CosineMLP):
    def __init__(self, input_dim, hidden_dim=192, embedding_dim=80):
        super().__init__(input_dim, hidden_dim, embedding_dim)
        self.decoder = nn.Sequential(nn.Linear(embedding_dim, hidden_dim), nn.GELU(), nn.Linear(hidden_dim, input_dim))

    def forward(self, x):
        z = F.normalize(self.encoder(x), dim=1)
        return z, z @ F.normalize(self.head.weight, dim=1).T, self.decoder(z)


def standardize_scores(score):
    return (score - score.mean(-1, keepdim=True)) / score.std(-1, keepdim=True, unbiased=False).clamp_min(1e-5)


def replay_scores(decoded, reference):
    distance = -(decoded[:, None] - reference[None]).square().mean(-1)
    cosine = F.normalize(decoded, dim=1) @ F.normalize(reference, dim=1).T
    return (standardize_scores(distance) + standardize_scores(cosine)) / 2


@dataclass(frozen=True)
class Candidate:
    view: str
    ridge: float
    shift: float
    domain_jitter: float = 0.0
    smooth_modes: int = 0
    smooth_penalty: float = 0.0
    alignment_weight: float = ALIGN_WEIGHT


def fit_whitener(cable, source, known, candidate):
    """Fit class-conditional shift directions without using held-out wireless devices."""
    cable_mean = cable.mean(axis=1)
    source_mean = source.mean(axis=1)
    scale = np.vstack((np.vstack(cable), np.vstack(source))).std(axis=0).clip(1e-7)
    ca = np.vstack((cable - cable_mean[:, None]) / scale)
    wa = np.vstack((source - source_mean[:, None]) / scale)
    shift = (source_mean - cable_mean[known]) / scale
    covariance = (ca.T @ ca / len(ca) + wa.T @ wa / len(wa)) / 2
    covariance += candidate.shift * shift.T @ shift / len(shift)
    if candidate.smooth_modes:
        # Penalize slow subcarrier variation inside the whitener, keeping all 150 inputs.
        # Each amplitude/phase component has separate negative and positive 25-tone blocks.
        basis = dct(np.eye(25), axis=0, norm='ortho')[:candidate.smooth_modes].T
        basis = np.kron(np.eye(6), basis) / scale[:, None]
        smooth_basis, _ = np.linalg.qr(basis, mode='reduced')
        covariance += candidate.smooth_penalty * (smooth_basis @ smooth_basis.T)
    covariance.flat[::len(scale) + 1] += candidate.ridge
    eig, vectors = np.linalg.eigh(covariance)
    project = ((vectors / np.sqrt(eig)) @ vectors.T) / scale[:, None]
    origin = np.vstack((cable_mean, source_mean)).mean(axis=0)
    project /= np.sqrt(np.mean(((cable - origin) @ project) ** 2)) + 1e-5
    return origin, project


def transform(array, space):
    origin, project = space
    return torch.from_numpy(np.clip((array - origin) @ project, -8, 8).astype(np.float32))


def run_method2(cable, air, known, evaluation, candidate, scene, seed):
    with threadpool_limits(limits=1):
        space = fit_whitener(cable, air[known], known, candidate)
        cabled, wireless = transform(cable, space), transform(air[known], space)
        cable_ref = cabled.mean(1)
        source_ref = cable_ref.clone()
        source_ref[known] = wireless.mean(1)
        offsets = source_ref[known] - cable_ref[known]
        offsets -= offsets.mean(0)

        torch.manual_seed(seed)
        config = CONFIGS[scene]
        model = ReplayMLP(cable.shape[-1], 64, 32)
        optimizer = torch.optim.AdamW(model.parameters(), lr=config.lr, weight_decay=0.02)
        steps_per_epoch = 8
        scheduler = torch.optim.lr_scheduler.CosineAnnealingLR(optimizer, config.epochs * steps_per_epoch, eta_min=1e-4)
        known_t = torch.from_numpy(known)
        batch = 112
        for _ in range(config.epochs * steps_per_epoch):
            devices = torch.randint(len(known), (batch,))
            labels = known_t[devices]
            src = wireless[devices, torch.randint(wireless.shape[1], (batch,))]
            paired = cabled[labels, torch.randint(cabled.shape[1], (batch,))]
            mix = 1.4 * torch.rand(batch, 1) - 0.2
            interpolated = mix * src + (1 - mix) * paired + 0.18 * torch.randn_like(src)
            if candidate.domain_jitter:
                # Vary the simulated domain shift using training offsets from other devices.
                donor = (devices + torch.randint(1, len(known), (batch,))) % len(known)
                jitter = candidate.domain_jitter * (2 * torch.rand(batch, 1) - 1)
                interpolated = interpolated + jitter * offsets[donor]
            extra_labels = torch.randint(N_DEVICES, (batch,))
            extra_cable = cabled[extra_labels, torch.randint(cabled.shape[1], (batch,))]
            x = torch.cat((src, paired, interpolated, extra_cable))
            x = x + 0.04 * torch.randn_like(x)
            target = torch.cat((labels, labels, labels, extra_labels))
            features, logits, decoded = model(x)
            align = 1 - (features[batch:2*batch] * (features[:batch] + features[2*batch:3*batch])).sum(1).mean() / 2
            loss = F.cross_entropy(14 * logits, target, label_smoothing=0.05)
            loss = loss + F.cross_entropy(replay_scores(decoded, cable_ref), target, label_smoothing=0.05)
            loss = loss + REC_WEIGHT * F.mse_loss(decoded, cable_ref[target]) + candidate.alignment_weight * align
            optimizer.zero_grad(set_to_none=True)
            loss.backward()
            torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0)
            optimizer.step()
            scheduler.step()
        return [score_parts(model.eval(), transform(sample, space), cable_ref, source_ref) for sample in evaluation]


@torch.inference_mode()
def score_parts(model, sample, cable_ref, source_ref):
    x = sample.flatten(0, 1)
    _, logits, decoded = model(x)
    unit = F.normalize(x, dim=1)
    prototypes = torch.maximum(unit @ F.normalize(cable_ref, dim=1).T,
                               unit @ F.normalize(source_ref, dim=1).T)
    # Two class centers define a segment for intermediate cable-to-wireless shifts.
    relative = x[:, None] - cable_ref[None]
    shift = source_ref - cable_ref
    fraction = ((relative * shift).sum(-1) / shift.square().sum(-1).clamp_min(1e-6)).clamp(0, 1)
    segment = -(relative - fraction[..., None] * shift).square().mean(-1)
    return torch.stack([standardize_scores(score) for score in
                        (logits, replay_scores(decoded, cable_ref), prototypes, segment)]).numpy()


PAPER_CONFIG = Candidate(
    view="amp_phase", ridge=0.12, shift=30.0, smooth_modes=4, smooth_penalty=32.0,
)
# Cosine classifier, decoder matching, endpoint cosine, and segment distance.
PAPER_FUSION = (0.05, 0.05, 0.0, 0.90)


def predict_targets(cabled_train, source_train, target_windows, source_scene, seed):
    """Train using cabled and source CSI, then score unseen wireless windows."""
    parts = run_method2(
        cabled_train, source_train, np.arange(N_DEVICES),
        target_windows, PAPER_CONFIG, source_scene, seed,
    )
    fused = np.einsum("p,tpnd->tnd", PAPER_FUSION, np.stack(parts))
    return fused.argmax(axis=-1) + 1


if __name__ == "__main__":
    from evaluate import main
    main("cabled_replay")
