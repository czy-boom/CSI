# CSI-ID device identification models

This package contains the compact MLP baseline and the cabled-reference replay model used in the paper. Both models take AP-side CSI, build windows of 20 frames, and feed each window with 150 features: the mean amplitude of the 50 subcarriers, followed by the mean real and imaginary parts of the per-subcarrier unit phase vectors.

| File | Purpose |
|---|---|
| `benchmark.py` | Compact MLP, cosine classification head, amplitude/phase augmentation and training |
| `cabled_replay.py` | Shift-aware whitening, same-device alignment, cabled-reference reconstruction and score fusion |
| `data.py` | CSV fields, window feature extraction, data split and per-scene training configs |
| `evaluate.py` | Evaluation pipeline and accuracy summarisation |
| `verified_results/` | Results for every direction and every random seed, produced from the preprocessed CSVs in `data/Preprocessed CSI` |

## Running

Python 3.12 or 3.13 is recommended. The reference environment is Python 3.13 with PyTorch 2.9.0 on CPU. Enter this directory (`code/CSI-ID-model-code`) and run:

```powershell
python -m pip install -r requirements.txt
python benchmark.py --data "../../data/Preprocessed CSI"
python cabled_replay.py --data "../../data/Preprocessed CSI"
```

`--data` points to the directory that directly contains `AP01-1`. The expected layout is:

```text
../../data/Preprocessed CSI/
  AP01-1/
    Cabled/    DUT01.csv ... DUT14.csv
    LoS/       DUT01.csv ... DUT14.csv
    NLoS/      DUT01.csv ... DUT14.csv
    Mobility/  DUT01.csv ... DUT14.csv
```

Each CSV needs 2,000 observations and 50 pairs of `AP_csi0real` / `AP_csi0imag` through `AP_csi49real` / `AP_csi49imag`. The data are included in this repository under `data/Preprocessed CSI`. By default the scripts use AP01 on channel 1; pass `--ap-channel` to select another directory set. For each device the first 79 windows are used for training, the 80th is skipped as a gap, and the last 20 are used for testing. Both entry points use random seeds 42, 43 and 44, and training always starts from scratch.

`benchmark.py` evaluates four matched-condition tasks and six wireless cross-scene directions. `cabled_replay.py` trains on the cabled set plus one source wireless scene, tests on the remaining two wireless scenes, and uses the single-model configuration reported in the paper for all six directions. At deployment the model receives wireless CSI windows and scores them against the cabled reference and source prototypes saved during training.

The two commands write per-window predictions, per-seed accuracies and summary tables to `results/benchmark/` and `results/cabled_replay/` respectively. Use `--out` to change the output path.

## Verified results

Rerunning on AP01, channel 1, the compact MLP reaches 97.50% overall accuracy on the four matched-condition tasks. Averaged over the six cross-scene directions, the compact MLP scores 37.32% ± 0.89% and the cabled-reference replay model scores 72.52% ± 0.48%. Standard deviations are computed over the overall accuracies of the three seeds.
