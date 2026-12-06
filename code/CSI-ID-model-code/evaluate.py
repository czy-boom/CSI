"""Train and evaluate the two CSI-ID models from preprocessed AP-side CSVs."""
import argparse
from pathlib import Path

import numpy as np
import pandas as pd
import torch
from threadpoolctl import threadpool_limits

from benchmark import fit_benchmark, predict
from cabled_replay import predict_targets
from data import AIR, DEVICES, SCENES, TEST, TEST_SEEDS, TRAIN, read_scene


def evaluate(model, data_dir, ap_channel):
    scenes = {name: read_scene(data_dir / ap_channel / SCENES[name]) for name in SCENES}
    truth = np.repeat(DEVICES, TEST.stop - TEST.start)
    train_shape = (len(DEVICES), TRAIN.stop, 150)
    rows = []
    for source in (SCENES if model == "benchmark" else AIR):
        source_train, _, source_hashes, _ = scenes[source]
        targets = [source] if model == "benchmark" else []
        if source in AIR:
            targets += [target for target in AIR if target != source]
        train_hashes = source_hashes | scenes["Cabled"][2] if model == "cabled_replay" else source_hashes
        test_windows = []
        for target in targets:
            _, test, _, test_hashes = scenes[target]
            if train_hashes & test_hashes:
                raise ValueError(f"Identical train/test CSI windows for {source} to {target}")
            test_windows.append(test.reshape(len(DEVICES), -1, 150))

        for seed in TEST_SEEDS:
            if model == "benchmark":
                fitted = fit_benchmark(source_train.reshape(train_shape), source, seed)
                predictions = [predict(fitted, test) for test in test_windows]
            else:
                predictions = predict_targets(
                    scenes["Cabled"][0].reshape(train_shape), source_train.reshape(train_shape),
                    test_windows, source, seed,
                )
            for target, prediction in zip(targets, predictions, strict=True):
                for flat_index, (device, label) in enumerate(zip(truth, prediction, strict=True)):
                    window = flat_index % (TEST.stop - TEST.start) + 1
                    rows.append((source, target, seed, device, window, label))
        print(f"{source}: complete", flush=True)
    return pd.DataFrame(rows, columns=[
        "source", "target", "seed", "true_device", "test_window", "prediction",
    ])


def summarize(predictions):
    scored = predictions.assign(
        correct=predictions.prediction.eq(predictions.true_device),
        protocol=np.where(predictions.source.eq(predictions.target), "matched", "cross-scene"),
    )
    grouped = scored.groupby(["protocol", "source", "target", "seed"]).correct
    metrics = grouped.agg(correct="sum", n_test="size").reset_index()
    totals = metrics.groupby(["protocol", "seed"], as_index=False)[["correct", "n_test"]].sum()
    metrics = pd.concat([metrics, totals.assign(source="Overall", target="Overall")], ignore_index=True)
    metrics["accuracy_pct"] = 100 * metrics.correct / metrics.n_test
    summary = metrics.groupby(["protocol", "source", "target"], as_index=False).accuracy_pct.agg(
        mean_pct="mean", sd_pct="std",
    )
    return metrics, summary


def main(model):
    parser = argparse.ArgumentParser(description=f"Run the CSI-ID {model} model.")
    parser.add_argument("--data", type=Path, required=True, help="Directory containing AP01-1, AP01-6, etc.")
    parser.add_argument("--ap-channel", default="AP01-1")
    parser.add_argument("--out", type=Path, default=Path("results") / model)
    args = parser.parse_args()
    torch.set_num_threads(1)
    torch.use_deterministic_algorithms(True)
    with threadpool_limits(limits=1):
        predictions = evaluate(model, args.data, args.ap_channel)
    metrics, summary = summarize(predictions)
    args.out.mkdir(parents=True, exist_ok=True)
    for name, table in (("predictions", predictions), ("scores_by_seed", metrics), ("summary", summary)):
        table.to_csv(args.out / f"{name}.csv", index=False, encoding="utf-8-sig")
    print(summary.round(2).to_string(index=False))

