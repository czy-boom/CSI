
from typing import Dict, List
from pathlib import Path
import loguru
import re
import json
import csv
import hashlib
import shutil
import numpy as np
from datetime import datetime
from scipy.stats import pearsonr, rankdata


INPUT_DIR = Path("data/Raw CSI/AP01-1/LoS")
OUTPUT_BASE = Path(r"C:\Users\VICTUS\Desktop\1")
GROUP_NAME = "LoS"
DEVICE_IDS = range(1, 15)
OUTPUT_ROOT = OUTPUT_BASE

PEARSON_THRESHOLD = 0.88
PEARSON_STEP = 0.05
PEARSON_MIN_THRESHOLD = 0.03
TARGET_FRAMES = 2000


def select_quality_frames(coeffs, amp_residuals, phase_residuals):
    coeffs = np.asarray(coeffs)
    amp_residuals = np.asarray(amp_residuals)
    phase_residuals = np.asarray(phase_residuals)
    if (coeffs.ndim != 1 or coeffs.shape != amp_residuals.shape
            or coeffs.shape != phase_residuals.shape):
        raise ValueError("quality arrays must be one-dimensional and equal in length")
    valid = (np.isfinite(coeffs) & (coeffs >= -1) & (coeffs <= 1)
             & np.isfinite(amp_residuals) & np.isfinite(phase_residuals))
    attempts = []
    for threshold_int in range(round(PEARSON_THRESHOLD * 100),
                               round(PEARSON_MIN_THRESHOLD * 100) - 1,
                               -round(PEARSON_STEP * 100)):
        threshold = threshold_int / 100
        candidates = np.flatnonzero(valid & (coeffs >= threshold))
        attempts.append({'threshold': threshold, 'candidate_count': int(len(candidates))})
        if len(candidates) >= TARGET_FRAMES:
            break
    scores = (rankdata(-coeffs[candidates]) + rankdata(amp_residuals[candidates])
              + rankdata(phase_residuals[candidates])) / 3
    order = np.lexsort((candidates, scores))
    ranks = np.empty(len(order), dtype=np.int64)
    ranks[order] = np.arange(1, len(order) + 1)
    chosen = np.sort(order[:TARGET_FRAMES])
    return candidates[chosen], scores[chosen], ranks[chosen], threshold, attempts


def filter_csi_data(file_path: Dict[str, List[str]]) -> None:
    for folder_name, files in file_path.items():
        output_folder = OUTPUT_ROOT / "filtered" / folder_name
        if output_folder.exists():
            loguru.logger.info(f"Folder {folder_name} already exists, skipping")
            continue
        output_folder.mkdir(parents=True, exist_ok=True)
        for input_file in files:
            input_file = Path(input_file)
            device_id = re.search(r'\d+', input_file.name).group(0)
            source_bytes = input_file.read_bytes()
            output_path = output_folder / f"DUT{device_id}.csv"
            source_line_numbers = []
            invalid_count = 0
            raw_lines = source_bytes.decode('utf-8', errors='ignore').splitlines()
            wide_header = next((csv.reader([line]).__next__() for line in raw_lines
                                if line.lstrip('\ufeff').startswith('frame_index_0based')), None)
            if wide_header and 'AP_csi0imag' in wide_header and 'STA_csi0imag' in wide_header:
                column = {name.strip().lstrip('\ufeff'): index for index, name in enumerate(wide_header)}
                def number(value):
                    return float(value) if ('.' in value or 'e' in value.lower()) else int(value)
                with output_path.open('w', encoding='utf-8') as outfile:
                    for line_num, line in enumerate(raw_lines, 1):
                        if line_num == 1 or not line.strip():
                            continue
                        values = next(csv.reader([line]))
                        if len(values) != len(wide_header):
                            invalid_count += 1
                            continue
                        try:
                            ap_array = [number(values[column['frame_index_0based']]),
                                        number(values[column['AP_RSSI']]),
                                        number(values[column['AP_noise']]),
                                        number(values[column['AP_mark']])]
                            sta_array = [number(values[column['frame_index_0based']]),
                                         number(values[column['STA_RSSI']]),
                                         number(values[column['STA_noise']]),
                                         number(values[column['STA_mark']])]
                            for index in range(64):
                                ap_array.append(number(values[column[f'AP_csi{index}real']]))
                                ap_array.append(number(values[column[f'AP_csi{index}imag']]))
                                sta_array.append(number(values[column[f'STA_csi{index}real']]))
                                sta_array.append(number(values[column[f'STA_csi{index}imag']]))
                        except (KeyError, ValueError):
                            invalid_count += 1
                            continue
                        outfile.write(json.dumps({'AP_csiArray': ap_array, 'STA_csiArray': sta_array},
                                                 separators=(',', ':')) + '\n')
                        source_line_numbers.append(line_num)
            else:
                with output_path.open('w', encoding='utf-8') as outfile:
                    for line_num, line in enumerate(raw_lines, 1):
                        line = line.strip()
                        if not line:
                            continue
                        if line.startswith('{"AP_csiArray":[') and '"STA_csiArray":[' in line and line.endswith(']}'):
                            try:
                                row = json.loads(line)
                                if len(row['AP_csiArray']) == 132 and len(row['STA_csiArray']) == 132:
                                    outfile.write(line + '\n')
                                    source_line_numbers.append(line_num)
                                    continue
                            except (json.JSONDecodeError, KeyError, TypeError):
                                pass
                        invalid_count += 1
            provenance = {
                'source_txt': str(input_file.resolve()),
                'source_sha256': hashlib.sha256(source_bytes).hexdigest(),
                'source_line_numbers': source_line_numbers,
                'filtered_sha256': hashlib.sha256(output_path.read_bytes()).hexdigest(),
            }
            output_path.with_name(f"DUT{device_id}_source_index.json").write_text(
                json.dumps(provenance, ensure_ascii=False, indent=2), encoding='utf-8')
            loguru.logger.info(f"DUT{device_id} cleaned: {len(source_line_numbers)} valid frames, {invalid_count} invalid lines")


def process_csi_data(file_path: Dict[str, List[str]]) -> None:
    for folder_name, files in file_path.items():
        output_folder = OUTPUT_ROOT / "filtered" / folder_name
        if output_folder.exists() and any(output_folder.glob("*.npz")):
            loguru.logger.info(f"Folder {folder_name} already has cleaned npz files, skipping")
            continue

        output_folder.mkdir(parents=True, exist_ok=True)
        loguru.logger.info(f"Creating folder for cleaned data: {folder_name}")

        for input_file in files:
            device_id = re.search(r'\d+', str(Path(input_file).name)).group(0)

            provenance = json.loads(Path(input_file).with_name(
                f"DUT{device_id}_source_index.json").read_text(encoding='utf-8'))
            if hashlib.sha256(Path(input_file).read_bytes()).hexdigest() != provenance['filtered_sha256']:
                raise ValueError(f"Cleaned TXT changed after indexing; line map invalid: {input_file}")
            ap_data = []
            sta_data = []
            source_line_numbers = []

            with open(input_file, 'r', encoding='utf-8', errors='ignore') as infile:
                for line_idx, line in enumerate(infile):
                    line = line.strip()
                    if not line:
                        continue

                    try:
                        json_data = json.loads(line)
                        ap_csi = json_data['AP_csiArray'][4:]
                        sta_csi = json_data['STA_csiArray'][4:]

                        ap_complex = np.array(ap_csi[::2]) + 1j * np.array(ap_csi[1::2])
                        sta_complex = np.array(sta_csi[::2]) + 1j * np.array(sta_csi[1::2])

                        ap_data.append(ap_complex)
                        sta_data.append(sta_complex)
                        source_line_numbers.append(provenance['source_line_numbers'][line_idx])
                    except json.JSONDecodeError:
                        loguru.logger.warning(f"JSON parse error at line {line_idx}, skipped")
                        continue

            output_path = output_folder / f"DUT{device_id}.npz"
            np.savez(output_path,
                     ap=np.asarray(ap_data, dtype=complex).reshape(-1, 64),
                     sta=np.asarray(sta_data, dtype=complex).reshape(-1, 64),
                     source_line_numbers=np.asarray(source_line_numbers, dtype=np.int64),
                     source_txt=provenance['source_txt'],
                     source_sha256=provenance['source_sha256'])

            loguru.logger.info(f"Total samples: {len(ap_data)}")
            loguru.logger.info(f"AP array shape: {np.array(ap_data).shape}")
            loguru.logger.info(f"STA array shape: {np.array(sta_data).shape}")
            loguru.logger.info(f"Saved to: {output_path}")



def csi_pre(filepath: Dict[str, List[str]]) -> List[dict]:
    summaries = []
    data_idx = list(range(39, 64)) + list(range(2, 27))

    sub_index = np.concatenate((np.array(range(-25, 0)), np.array(range(1, 26))))

    for folder_name, files in filepath.items():
        output_folder = OUTPUT_ROOT / "pre_data" / folder_name
        if output_folder.exists() and any(output_folder.glob("*.csv")):
            loguru.logger.info(f"Folder {folder_name} already has preprocessed csv files, skipping")
            continue

        output_folder.mkdir(parents=True, exist_ok=True)
        loguru.logger.info(f"Creating folder for preprocessed data: {folder_name}")

        for input_file in files:
            device_id = re.search(r'\d+', str(Path(input_file).name)).group(0)

            with np.load(input_file, allow_pickle=True) as data:
                ap_data = data['ap']
                sta_data = data['sta']

                loguru.logger.info(
                    f"Processing {Path(input_file).name}, raw shapes: AP{ap_data.shape}, STA{sta_data.shape}")

                ap_frame = ap_data[:, data_idx]
                sta_frame = sta_data[:, data_idx]

                for csi in [ap_frame, sta_frame]:
                    for i in range(csi.shape[0]):
                        mean_power = np.mean((np.abs(csi[i, :]) ** 2))
                        if mean_power > 1e-10:
                            amp_norm = np.abs(csi[i, :]) / np.sqrt(mean_power)
                        else:
                            # amp_norm = np.ones_like(np.abs(csi[i, :]))
                            loguru.logger.warning(f"Frame {i} has near-zero amplitude, skipped")
                            continue

                        phase = np.unwrap(np.angle(csi[i, :]))

                        k = (phase[-1] - phase[0]) / (sub_index[-1] - sub_index[0])
                        mean_phase = np.mean(phase)

                        new_phase = phase - k * sub_index - mean_phase
                        new_phase = new_phase - np.mean(new_phase)

                        csi[i, :] = amp_norm * np.exp(1j * new_phase)

                amp_residual = 0.004

                diff_amp = np.abs(ap_frame) - np.abs(sta_frame)
                diff_phase = np.angle(ap_frame) - np.angle(sta_frame)

                delta_amp = np.mean(diff_amp ** 2, axis=1)
                delta_phase = np.mean(diff_phase ** 2, axis=1)

                quantile = np.percentile(delta_phase, [20, 80]) if len(delta_phase) else np.zeros(2)
                phase_threshold = quantile[1] + 1.5 * (quantile[1] - quantile[0])

                condition1 = np.where(delta_amp < amp_residual)[0]
                condition2 = np.where(delta_phase < phase_threshold)[0]
                condition3 = np.where(np.min(np.abs(sta_frame), axis=1) > 0.1)[0]

                effective_index = np.intersect1d(condition1, condition2)
                effective_index = np.intersect1d(effective_index, condition3)

                loguru.logger.info(f"Raw frames: {ap_frame.shape[0]}, frames passing quality check: {len(effective_index)}")

                pearson_coeffs = []

                for idx in effective_index:
                    ap_amp = np.abs(ap_frame[idx, :])
                    sta_amp = np.abs(sta_frame[idx, :])

                    try:
                        coef, _ = pearsonr(ap_amp, sta_amp)
                        pearson_coeffs.append(coef)
                    except Exception as e:
                        loguru.logger.warning(f"Pearson correlation failed at frame {idx}: {e}")
                        pearson_coeffs.append(np.nan)

                pearson_coeffs = np.array(pearson_coeffs)

                selected, scores, ranks, threshold, attempts = select_quality_frames(
                    pearson_coeffs, delta_amp[effective_index], delta_phase[effective_index])
                for attempt in attempts:
                    loguru.logger.info(
                        f"DUT{device_id} threshold {attempt['threshold']:.2f}: "
                        f"{attempt['candidate_count']} frames pass")
                final_indices = effective_index[selected]
                status = 'ok' if len(selected) == TARGET_FRAMES else 'insufficient'
                destination = output_folder
                destination.mkdir(parents=True, exist_ok=True)
                source_lines = data['source_line_numbers']
                if source_lines.shape != (len(ap_data),):
                    raise ValueError(f"Source line count does not match CSI frame count: {input_file}")
                frame_data = {
                    'ap': ap_frame[final_indices], 'sta': sta_frame[final_indices],
                    'effective_indices': final_indices,
                    'source_line_numbers': source_lines[final_indices],
                    'source_txt': str(data['source_txt'].item()),
                    'source_sha256': str(data['source_sha256'].item()),
                    'pearson_coeffs': pearson_coeffs[selected],
                    'pearson_coeffs_before': pearson_coeffs,
                    'quality_indices_before': effective_index,
                    'pearson_threshold': np.float64(threshold),
                    'pearson_initial_threshold': np.float64(PEARSON_THRESHOLD),
                    'quality_scores': scores, 'quality_ranks': ranks,
                    'amp_residuals': delta_amp[final_indices],
                    'phase_residuals': delta_phase[final_indices],
                    'sta_min_amplitudes': np.min(np.abs(sta_frame[final_indices]), axis=1),
                    'original_shape': ap_data.shape,
                    'processed_shape': ap_frame[final_indices].shape,
                    'status': status,
                }
                summary = {
                    'device': f'DUT{device_id}', 'group': folder_name, 'status': status,
                    'source_txt': frame_data['source_txt'], 'source_sha256': frame_data['source_sha256'],
                    'filtered_frame_count': int(len(ap_data)),
                    'quality_frame_count': int(len(effective_index)),
                    'finite_pearson_count': int(np.count_nonzero(np.isfinite(pearson_coeffs))),
                    'initial_threshold': PEARSON_THRESHOLD, 'final_threshold': threshold,
                    'minimum_threshold': PEARSON_MIN_THRESHOLD, 'threshold_step': PEARSON_STEP,
                    'attempts': attempts, 'candidate_count': attempts[-1]['candidate_count'],
                    'target_count': TARGET_FRAMES, 'saved_count': int(len(selected)),
                    'missing_count': max(0, TARGET_FRAMES - len(selected)),
                    'amp_threshold': amp_residual, 'phase_threshold': float(phase_threshold),
                    'sta_min_amplitude_threshold': 0.1,
                    'ranking': 'mean rank of Pearson descending, amplitude residual ascending and phase residual ascending; ties keep source order',
                    'save_order': 'source acquisition order; CSV indices start at 0, source line numbers at 1',
                    'reason': '' if status == 'ok' else (
                        'fewer than 2000 frames after the three quality checks' if len(effective_index) < TARGET_FRAMES else
                        'fewer than 2000 finite Pearson coefficients' if np.count_nonzero(np.isfinite(pearson_coeffs)) < TARGET_FRAMES else
                        'fewer than 2000 frames even at the 0.03 floor'),
                }
                save_pearson_frames(destination, device_id, frame_data, summary)
                if len(selected):
                    _csv_path = destination / f'DUT{device_id}.csv'
                    _ap, _sta = frame_data['ap'], frame_data['sta']
                    _header = [f'{_side}_csi{_k}{_part}' for _side in ('AP', 'STA')
                               for _k in range(_ap.shape[1]) for _part in ('imag', 'real')]
                    _rows = np.empty((_ap.shape[0], 4 * _ap.shape[1]))
                    _rows[:, 0:100:2] = _ap.imag
                    _rows[:, 1:100:2] = _ap.real
                    _rows[:, 100:200:2] = _sta.imag
                    _rows[:, 101:200:2] = _sta.real
                    with _csv_path.open('w', encoding='utf-8', newline='') as _stream:
                        _writer = csv.writer(_stream)
                        _writer.writerow(_header)
                        _writer.writerows(_rows)
                summaries.append(summary)
                loguru.logger.info(
                    f"DUT{device_id} final threshold={threshold:.2f}, candidates={attempts[-1]['candidate_count']}, "
                    f"saved={len(selected)}/{TARGET_FRAMES}, status={status}, path={destination}")
    if summaries:
        fields = ['device', 'group', 'status', 'initial_threshold', 'final_threshold',
                  'quality_frame_count', 'candidate_count', 'saved_count', 'missing_count', 'reason']
        with (OUTPUT_ROOT / 'device_selection_summary.csv').open('w', encoding='utf-8-sig', newline='') as stream:
            writer = csv.DictWriter(stream, fieldnames=fields, extrasaction='ignore')
            writer.writeheader()
            writer.writerows(summaries)
    return summaries


def save_pearson_frames(output_folder, device_id, frame_data, summary):
    source = Path(frame_data['source_txt'])
    source_bytes = source.read_bytes()
    if hashlib.sha256(source_bytes).hexdigest() != frame_data['source_sha256']:
        raise ValueError(f"Source file changed; export stopped to avoid index mismatch: {source}")
    lines = source_bytes.decode('utf-8', errors='ignore').splitlines()
    source_indices = np.asarray(frame_data['source_line_numbers'])
    count = len(frame_data['ap'])
    fields = ['sta', 'source_line_numbers', 'effective_indices', 'pearson_coeffs',
              'quality_scores', 'quality_ranks', 'amp_residuals', 'phase_residuals', 'sta_min_amplitudes']
    if (any(len(frame_data[field]) != count for field in fields)
            or not np.issubdtype(source_indices.dtype, np.integer)
            or np.any(source_indices < 1) or np.any(source_indices > len(lines))
            or np.any(np.diff(source_indices) <= 0)):
        raise ValueError(f"Source line numbers do not match the selected frames: {source}")
    output_folder = Path(output_folder)
    output_folder.mkdir(parents=True, exist_ok=True)
    raw_folder = (OUTPUT_ROOT / 'pearson_filtered' / summary['group']
                  if summary['status'] == 'ok' else output_folder)
    raw_folder.mkdir(parents=True, exist_ok=True)
    output_txt = raw_folder / f'DUT{device_id}.txt'
    output_txt.write_text(''.join(lines[int(i) - 1] + '\n' for i in source_indices), encoding='utf-8')
    summary['saved_raw_txt'] = str(output_txt.resolve())
    summary['saved_txt_sha256'] = hashlib.sha256(output_txt.read_bytes()).hexdigest()
    header = ['output_index_0based', 'source_line_1based', 'filtered_frame_index_0based',
              'quality_rank', 'quality_score', 'pearson_coeff', 'amp_residual',
              'phase_residual', 'sta_min_amplitude', 'final_pearson_threshold']
    csv_path = output_folder / f'DUT{device_id}_frame_index.csv'
    with csv_path.open('w', encoding='utf-8-sig', newline='') as stream:
        writer = csv.writer(stream)
        writer.writerow(header)
        for i in range(count):
            writer.writerow([i, int(source_indices[i]), int(frame_data['effective_indices'][i]),
                             int(frame_data['quality_ranks'][i]), float(frame_data['quality_scores'][i]),
                             float(frame_data['pearson_coeffs'][i]), float(frame_data['amp_residuals'][i]),
                             float(frame_data['phase_residuals'][i]), float(frame_data['sta_min_amplitudes'][i]),
                             summary['final_threshold']])
    summary_path = output_folder / f'DUT{device_id}_filter_report.json'
    summary_path.write_text(json.dumps(summary, ensure_ascii=False, indent=2, allow_nan=False), encoding='utf-8')
    if raw_folder != output_folder:
        (raw_folder / csv_path.name).write_bytes(csv_path.read_bytes())
        (raw_folder / summary_path.name).write_bytes(summary_path.read_bytes())


def get_rff(filepath: Dict[str, List[str]], stacking=50, pearson_threshold=None, mode=None, wavelet='db6',
            level=3) -> None:
    import pywt
    import numpy as np
    import re
    from pathlib import Path
    import loguru

    if pearson_threshold is None:
        pearson_threshold = PEARSON_THRESHOLD

    for folder_name, files in filepath.items():
        output_folder = OUTPUT_ROOT / "data2" / folder_name
        if output_folder.exists() and any(output_folder.glob("*.npz")):
            loguru.logger.info(f"Folder {folder_name} already has RFF files, skipping")
            continue

        output_folder.mkdir(parents=True, exist_ok=True)
        loguru.logger.info(f"Creating folder for RFF data: {folder_name}")

        for input_path in files:
            device_id = re.search(r'\d+', str(Path(input_path).name)).group(0)

            _csv_file = Path(input_path)
            _index_file = _csv_file.with_name(f"DUT{device_id}_frame_index.csv")
            _report_file = _csv_file.with_name(f"DUT{device_id}_filter_report.json")
            if not _csv_file.is_file() or not _index_file.is_file():
                loguru.logger.warning(f"File {input_path} lacks required data, skipped")
                continue

            with _csv_file.open(newline='', encoding='utf-8') as _stream:
                _reader = csv.reader(_stream)
                next(_reader, None)
                _matrix = np.array([[float(_value) for _value in _row] for _row in _reader], dtype=float)
            if _matrix.ndim != 2 or _matrix.shape[1] != 200:
                loguru.logger.warning(f"File {input_path} lacks required data, skipped")
                continue

            ap = _matrix[:, 1:100:2] + 1j * _matrix[:, 0:100:2]
            sta = _matrix[:, 101:200:2] + 1j * _matrix[:, 100:200:2]

            _pearson = []
            with _index_file.open(newline='', encoding='utf-8-sig') as _stream:
                _reader = csv.reader(_stream)
                next(_reader, None)
                for _row in _reader:
                    _pearson.append(float(_row[5]))
            pearson_coeffs = np.asarray(_pearson, dtype=float)
            if pearson_coeffs.shape[0] != ap.shape[0]:
                loguru.logger.warning(f"File {input_path} lacks required data, skipped")
                continue

            device_threshold = pearson_threshold
            if _report_file.is_file():
                try:
                    device_threshold = float(json.loads(_report_file.read_text(encoding='utf-8'))['final_threshold'])
                except (KeyError, ValueError, json.JSONDecodeError):
                    device_threshold = pearson_threshold
                if ap.shape[0] == 0:
                    loguru.logger.warning(f"Device DUT{device_id} has no data, skipping RFF")
                    continue
                loguru.logger.info(f"Device DUT{device_id}: loaded {ap.shape[0]} frames, final threshold {device_threshold:.2f}")
                loguru.logger.info(
                    f"Pearson range: [{np.nanmin(pearson_coeffs):.4f}, {np.nanmax(pearson_coeffs):.4f}]")

                pearson_valid_mask = (pearson_coeffs >= device_threshold) & np.isfinite(pearson_coeffs)
                pearson_valid_indices = np.where(pearson_valid_mask)[0]

                loguru.logger.info(
                    f"Pearson filter: {len(pearson_valid_indices)}/{len(pearson_coeffs)} frames pass (final threshold: {device_threshold:.2f})")
                if len(pearson_valid_indices) == 0:
                    loguru.logger.warning(f"Device DUT{device_id} has no frame meeting the Pearson threshold, skipping")
                    continue

                ap = ap[pearson_valid_indices]
                sta = sta[pearson_valid_indices]

                valid_indices = []
                for i in range(ap.shape[0]):
                    if not np.any(ap[i] == 0):
                        valid_indices.append(i)
                    else:
                        loguru.logger.warning(f"Frame {i} contains zeros, skipped")

                if len(valid_indices) == 0:
                    loguru.logger.error(f"File {input_path} has no valid data")
                    continue

                ap = ap[valid_indices]
                sta = sta[valid_indices]
                loguru.logger.info(f"Frames left after zero check: {ap.shape[0]}")

                def wavelet_split_and_recombine(ap_frame, sta_frame, wavelet, level):
                    coeffs_ap = pywt.wavedec(ap_frame, wavelet, level=level)
                    coeffs_sta = pywt.wavedec(sta_frame, wavelet, level=level)

                    ap_low, sta_low = coeffs_ap[0], coeffs_sta[0]

                    high_coeffs_ap = [np.zeros_like(c) for c in coeffs_ap]
                    high_coeffs_ap[1:] = coeffs_ap[1:]
                    ap_high = pywt.waverec(high_coeffs_ap, wavelet)[:len(ap_frame)]

                    high_coeffs_sta = [np.zeros_like(c) for c in coeffs_sta]
                    high_coeffs_sta[1:] = coeffs_sta[1:]
                    sta_high = pywt.waverec(high_coeffs_sta, wavelet)[:len(sta_frame)]

                    rff_low = np.log(ap_low) - np.log(sta_low)
                    rff_high = np.log(ap_high) - np.log(sta_high)

                    rff_low_padded = np.zeros_like(ap_frame)
                    rff_low_padded[:len(rff_low)] = rff_low

                    rff_combined = rff_low_padded + rff_high
                    return rff_combined

                rff_combined = []
                for i in range(ap.shape[0]):
                    rff_frame = wavelet_split_and_recombine(ap[i], sta[i], wavelet, level)
                    rff_combined.append(rff_frame)
                rff_combined = np.array(rff_combined)
                loguru.logger.info(f"RFF shape after wavelet band splitting: {rff_combined.shape}")

                if mode == 'imaginary':
                    rff_1 = np.real(rff_combined)
                    rff_2 = np.imag(rff_combined)
                else:
                    rff_1 = np.abs(rff_combined)
                    rff_2 = np.angle(rff_combined)

                total_frames = rff_1.shape[0]
                if total_frames < stacking:
                    loguru.logger.warning(f"File {input_path} has fewer than {stacking} valid frames, skipped")
                    continue

                window_count = total_frames - stacking + 1

                rff_1_windowed = []
                rff_2_windowed = []

                for i in range(window_count):
                    window_rff_1 = rff_1[i:i + stacking]
                    window_rff_2 = rff_2[i:i + stacking]

                    avg_rff_1 = np.mean(window_rff_1, axis=0, keepdims=True)
                    avg_rff_2 = np.mean(window_rff_2, axis=0, keepdims=True)

                    rff_1_windowed.append(avg_rff_1)
                    rff_2_windowed.append(avg_rff_2)

                rff_1 = np.array(rff_1_windowed)
                rff_2 = np.array(rff_2_windowed)

                loguru.logger.info(
                    f"Sliding window: {total_frames} raw frames, window {stacking}, {window_count}")

                output_path = output_folder / f"DUT{device_id}.npz"
                if mode == 'imaginary':
                    np.savez(output_path,
                             real=rff_1,
                             imag=rff_2)
                    loguru.logger.info(f"RFF real/imag mode, saved to: {output_path}")
                else:
                    np.savez(output_path,
                             amplitude=rff_1,
                             phase=rff_2)
                    loguru.logger.info(f"RFF amplitude/phase mode, saved to: {output_path}")

                loguru.logger.info(f"RFF data shape: {rff_1.shape}")
                loguru.logger.info(
                    f"Final utilisation: {total_frames}/{len(pearson_coeffs)} = {total_frames / len(pearson_coeffs):.2%}")


def main():
    global OUTPUT_ROOT
    import pywt
    if not INPUT_DIR.is_dir():
        raise FileNotFoundError(f"Input folder not found; update INPUT_DIR: {INPUT_DIR}")
    inputs = []
    for index in DEVICE_IDS:
        candidate = INPUT_DIR / f"DUT{index:02d}.csv"
        if not candidate.is_file() and (INPUT_DIR / f"DUT{index:02d}.txt").is_file():
            candidate = INPUT_DIR / f"DUT{index:02d}.txt"
        inputs.append(candidate)
    missing = [str(p) for p in inputs if not p.is_file()]
    if missing:
        raise FileNotFoundError("Missing input files; check DEVICE_IDS or file names:\n" + "\n".join(missing))
    OUTPUT_ROOT = OUTPUT_BASE / datetime.now().strftime("run_%Y%m%d_%H%M%S_%f")
    OUTPUT_ROOT.mkdir(parents=True, exist_ok=False)
    sink = loguru.logger.add(str(OUTPUT_ROOT / "run.log"), encoding="utf-8")
    try:
        loguru.logger.info(f"Input directory: {INPUT_DIR}")
        loguru.logger.info(f"Output directory: {OUTPUT_ROOT}")
        filter_csi_data({GROUP_NAME: [str(p) for p in inputs]})
        def stage_files(folder, extension):
            return {GROUP_NAME: sorted(str(p) for p in (OUTPUT_ROOT / folder / GROUP_NAME).glob(extension))}
        process_csi_data(stage_files("filtered", "*.csv"))
        summaries = csi_pre(stage_files("filtered", "*.npz"))
        loguru.logger.info("Final per-device thresholds:")
        for item in summaries:
            loguru.logger.info(f"{item['device']}: 0.88 -> {item['final_threshold']:.2f}, "
                               f"saved {item['saved_count']}/2000 frames, {item['status']}")
        pre_files = stage_files("pre_data", "*.csv")
        pre_files = {name: [path for path in paths if not path.endswith("_frame_index.csv")]
                     for name, paths in pre_files.items()}
        get_rff(pre_files, stacking=50)
        shutil.rmtree(OUTPUT_ROOT / "filtered", ignore_errors=True)
        for leftover in (OUTPUT_ROOT / "pre_data").rglob("*"):
            if leftover.is_file() and not re.fullmatch(r"DUT\d+\.csv", leftover.name):
                leftover.unlink(missing_ok=True)
        produced = list((OUTPUT_ROOT / "data2" / GROUP_NAME).glob("*.npz"))
        loguru.logger.info(f"Done: {len(inputs)} input devices, {len(produced)} produced final RFF.")
        loguru.logger.info(f"Pearson-passed raw JSON and per-frame index: {OUTPUT_ROOT / 'pearson_filtered' / GROUP_NAME}")
        if len(produced) < len(inputs):
            loguru.logger.warning("Some devices produced no RFF; check device_selection_summary.csv and pre_data. Pearson floor 0.03, three quality gates unchanged.")
        print(f"Results: {OUTPUT_ROOT}")
    finally:
        loguru.logger.remove(sink)


if __name__ == "__main__":
    main()
