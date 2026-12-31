#!/usr/bin/env python3
"""Objective integrity and signal metrics for the procedural speech corpus.

Reads manifests/corpus_manifest.json under --root, verifies PCM16 WAV
integrity, computes deterministic duration/level/spectral/F0/pause metrics and
writes metrics/corpus_metrics.{json,csv}. It never assigns intelligibility,
naturalness or perceptual scores. No external recordings are read or created.
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import math
import struct
import sys
from pathlib import Path

import numpy as np

REQUIRED_CATEGORIES = {
    "vowels": 15,
    "plosives": 6,
    "fricatives": 11,
    "coarticulation": 7,
    "prosody": 6,
    "emotion": 7,
    "rate": 3,
    "pitch": 3,
    "voice_identity": 3,
    "expressive": 5,
    "streaming": 3,
    "english_phoneme_formant": 4,
    "formant_service": 2,
}


def read_wav(path: Path):
    raw = path.read_bytes()
    if len(raw) < 44 or raw[0:4] != b"RIFF" or raw[8:12] != b"WAVE":
        raise ValueError("not RIFF/WAVE")
    offset = 12
    fmt = None
    data = None
    chunks = []
    while offset + 8 <= len(raw):
        cid = raw[offset : offset + 4]
        size = struct.unpack_from("<I", raw, offset + 4)[0]
        body = raw[offset + 8 : offset + 8 + size]
        if len(body) != size:
            raise ValueError(f"truncated chunk {cid!r}")
        chunks.append(cid.decode("ascii", "replace"))
        if cid == b"fmt ":
            if size < 16:
                raise ValueError("short fmt chunk")
            fmt = struct.unpack_from("<HHIIHH", body, 0)
        elif cid == b"data":
            data = body
        offset += 8 + size + (size & 1)
    if fmt is None or data is None:
        raise ValueError("missing fmt/data chunk")
    audio_format, channels, sample_rate, byte_rate, block_align, bits = fmt
    if audio_format != 1 or channels != 1 or sample_rate != 48000 or bits != 16:
        raise ValueError(
            f"expected PCM16 mono 48000 Hz, got fmt={audio_format} "
            f"channels={channels} rate={sample_rate} bits={bits}"
        )
    if block_align != 2 or byte_rate != sample_rate * 2:
        raise ValueError("inconsistent block align/byte rate")
    if len(data) == 0 or len(data) % 2 != 0:
        raise ValueError("invalid data length")
    pcm_i16 = np.frombuffer(data, dtype="<i2").astype(np.float64) / 32768.0
    return raw, chunks, sample_rate, pcm_i16


def frame_signal(x: np.ndarray, frame: int, hop: int):
    if len(x) < frame:
        x = np.pad(x, (0, frame - len(x)))
    count = 1 + (len(x) - frame) // hop
    idx = np.arange(frame)[None, :] + hop * np.arange(count)[:, None]
    return x[idx]


def compute_metrics(x: np.ndarray, sample_rate: int) -> dict:
    n = len(x)
    duration = n / sample_rate
    peak = float(np.max(np.abs(x))) if n else 0.0
    rms = float(np.sqrt(np.mean(x * x))) if n else 0.0
    dc = float(np.mean(x)) if n else 0.0
    clipped = int(np.sum(np.abs(x) >= 0.999))
    diff = np.diff(x) if n > 1 else np.zeros(1)
    max_step = float(np.max(np.abs(diff))) if len(diff) else 0.0
    click_count = int(np.sum(np.abs(diff) > 0.35))

    frame = int(0.020 * sample_rate)  # 20 ms
    hop = int(0.010 * sample_rate)  # 10 ms
    frames = frame_signal(x, frame, hop)
    frame_rms = np.sqrt(np.mean(frames * frames, axis=1))
    silence_threshold = max(0.0015, 0.04 * peak)
    active = frame_rms > silence_threshold
    active_fraction = float(np.mean(active)) if len(active) else 0.0
    silence_ratio = float(1.0 - active_fraction)

    # Interior silence runs (leading/trailing padding excluded from pauses).
    active_indices = np.flatnonzero(active)
    pauses = []
    if len(active_indices) >= 2:
        first, last = int(active_indices[0]), int(active_indices[-1])
        i = first
        while i <= last:
            if active[i]:
                i += 1
                continue
            start = i
            while i <= last and not active[i]:
                i += 1
            seconds = (i - start) * hop / sample_rate
            if seconds >= 0.08:
                pauses.append(seconds)
    leading_silence = (
        float(active_indices[0] * hop / sample_rate)
        if len(active_indices)
        else 0.0
    )
    trailing_silence = (
        float((len(active) - 1 - active_indices[-1]) * hop / sample_rate)
        if len(active_indices)
        else 0.0
    )

    # Mean power spectrum over 40 ms Hann frames / 20 ms hop.
    spec_frame = int(0.040 * sample_rate)
    spec_hop = int(0.020 * sample_rate)
    sframes = frame_signal(x, spec_frame, spec_hop)
    window = np.hanning(spec_frame)
    spectrum = np.abs(np.fft.rfft(sframes * window, axis=1)) ** 2
    power = np.mean(spectrum, axis=0)
    freqs = np.fft.rfftfreq(spec_frame, 1.0 / sample_rate)
    total_power = float(np.sum(power))
    if total_power > 0:
        centroid = float(np.sum(freqs * power) / total_power)
        low = float(np.sum(power[freqs <= 700.0]) / total_power)
        mid = float(
            np.sum(power[(freqs > 700.0) & (freqs < 2500.0)]) / total_power
        )
        high = float(np.sum(power[freqs >= 2500.0]) / total_power)
    else:
        centroid = low = mid = high = 0.0

    # Autocorrelation F0 on active 40 ms frames, 10 ms hop, 70..420 Hz.
    f0_frame = int(0.040 * sample_rate)
    f0_hop = int(0.010 * sample_rate)
    fframes = frame_signal(x, f0_frame, f0_hop)
    min_lag = int(sample_rate / 420.0)
    max_lag = int(sample_rate / 70.0)
    f0_values = []
    f0_times = []
    for fi in range(len(fframes)):
        seg = fframes[fi] - np.mean(fframes[fi])
        energy = float(np.dot(seg, seg))
        if energy <= 0 or math.sqrt(energy / len(seg)) <= silence_threshold:
            continue
        # FFT autocorrelation for bounded cost.
        nfft = 1 << int(math.ceil(math.log2(2 * len(seg))))
        spec = np.fft.rfft(seg, nfft)
        acf = np.fft.irfft(spec * np.conj(spec), nfft)[: len(seg)]
        if acf[0] <= 0:
            continue
        seg_lags = acf[min_lag:max_lag]
        if len(seg_lags) == 0:
            continue
        best = int(np.argmax(seg_lags)) + min_lag
        norm = float(acf[best] / acf[0])
        if norm < 0.30:
            continue
        # Parabolic interpolation around the best integer lag.
        lag = float(best)
        if 0 < best < len(acf) - 1:
            a, b, c = acf[best - 1], acf[best], acf[best + 1]
            denom = a - 2.0 * b + c
            if abs(denom) > 1e-12:
                lag += 0.5 * (a - c) / denom
        f0 = sample_rate / max(lag, 1.0)
        if 70.0 <= f0 <= 420.0:
            f0_values.append(float(f0))
            f0_times.append(fi * f0_hop / sample_rate)
    if f0_values:
        f0_arr = np.asarray(f0_values)
        f0_median = float(np.median(f0_arr))
        f0_min = float(np.min(f0_arr))
        f0_max = float(np.max(f0_arr))
        f0_range = (
            12.0 * math.log2(f0_max / f0_min) if f0_min > 0 else 0.0
        )
        if len(f0_values) >= 2:
            times = np.asarray(f0_times)
            mean_t = float(np.mean(times))
            mean_f = float(np.mean(f0_arr))
            var_t = float(np.mean((times - mean_t) ** 2))
            slope = (
                float(
                    np.mean((times - mean_t) * (f0_arr - mean_f)) / var_t
                )
                if var_t > 0
                else 0.0
            )
        else:
            slope = 0.0
    else:
        f0_median = f0_min = f0_max = f0_range = slope = 0.0
    voiced_fraction = (
        float(len(f0_values) / max(1, int(np.sum(active))))
        if len(active)
        else 0.0
    )

    return {
        "durationSeconds": round(duration, 6),
        "samples": int(n),
        "sampleRate": sample_rate,
        "rms": round(rms, 8),
        "peak": round(peak, 8),
        "peakDbfs": round(20.0 * math.log10(peak), 3) if peak > 0 else -120.0,
        "dcOffset": round(dc, 8),
        "clippedSamples": clipped,
        "maxAbsSampleStep": round(max_step, 6),
        "clickCountStep035": click_count,
        "silenceRatio": round(silence_ratio, 6),
        "activeFraction": round(active_fraction, 6),
        "leadingSilenceSeconds": round(leading_silence, 4),
        "trailingSilenceSeconds": round(trailing_silence, 4),
        "pauseCount": len(pauses),
        "pauseTotalSeconds": round(float(sum(pauses)), 4),
        "pauseDurations": [round(p, 4) for p in pauses],
        "spectralCentroidHz": round(centroid, 3),
        "lowBandRatio": round(low, 6),
        "midBandRatio": round(mid, 6),
        "highBandRatio": round(high, 6),
        "f0MedianHz": round(f0_median, 3),
        "f0MinHz": round(f0_min, 3),
        "f0MaxHz": round(f0_max, 3),
        "f0RangeSemitones": round(f0_range, 3),
        "f0SlopeHzPerSecond": round(slope, 3),
        "voicedFraction": round(voiced_fraction, 6),
        "f0FrameCount": len(f0_values),
    }


def validate_metrics(m: dict, item: dict):
    issues = []
    if m["durationSeconds"] <= 0.05:
        issues.append("too short")
    if m["rms"] <= 0.002:
        issues.append("silent/near-silent rms")
    if m["peak"] <= 0.015:
        issues.append("low peak")
    if m["peak"] > 0.999 or m["clippedSamples"] != 0:
        issues.append("clipping")
    if abs(m["dcOffset"]) > 0.02:
        issues.append("high dc offset")
    if m["activeFraction"] < 0.05:
        issues.append("insufficient active audio")
    if m["maxAbsSampleStep"] > 1.2:
        issues.append("severe sample discontinuity")
    if item["category"] != "streaming" and m["f0MedianHz"] <= 0.0:
        # Noise-dominated consonant and whisper-style items may have no stable
        # F0; require F0 for voiced vowel/prosody/emotion/identity/sentence
        # categories (except the intentionally whisper delivery style).
        if item["category"] in {
            "vowels",
            "prosody",
            "emotion",
            "rate",
            "pitch",
            "voice_identity",
            "english_phoneme_formant",
            "formant_service",
        }:
            issues.append("no voiced F0 detected")
        elif item["category"] == "expressive" and item.get("style") != "whisper_like":
            issues.append("no voiced F0 detected")
    return issues


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True)
    parser.add_argument("--compare-root", default="")
    args = parser.parse_args()
    root = Path(args.root)
    manifest_path = root / "manifests" / "corpus_manifest.json"
    manifest = json.loads(manifest_path.read_text())
    items = manifest.get("items", [])
    if manifest.get("schema") != "speech-engine-validation-corpus-v1":
        print("FAIL unexpected manifest schema", file=sys.stderr)
        return 1

    by_category: dict[str, list[dict]] = {}
    out_items = []
    all_ok = True
    for item in items:
        rel = item["file"]
        path = root / rel
        entry = dict(item)
        issues = []
        if not path.is_file():
            issues.append("missing file")
            entry["integrityOk"] = False
            entry["integrityIssues"] = issues
            out_items.append(entry)
            all_ok = False
            continue
        raw = path.read_bytes()
        entry["bytes"] = len(raw)
        entry["sha256"] = hashlib.sha256(raw).hexdigest()
        try:
            _, chunks, sample_rate, pcm = read_wav(path)
            m = compute_metrics(pcm, sample_rate)
            entry["chunks"] = chunks
            entry["metrics"] = m
            issues = validate_metrics(m, item)
            entry["integrityOk"] = len(issues) == 0
            entry["integrityIssues"] = issues
            if issues:
                all_ok = False
            out_items.append(entry)
            by_category.setdefault(item["category"], []).append(entry)
        except Exception as exc:  # noqa: BLE001 - report exact integrity error
            entry["integrityOk"] = False
            entry["integrityIssues"] = [str(exc)]
            out_items.append(entry)
            all_ok = False

    category_ok = True
    category_report = {}
    for category, minimum in REQUIRED_CATEGORIES.items():
        count = len(by_category.get(category, []))
        ok = count >= minimum
        category_ok = category_ok and ok
        category_report[category] = {
            "count": count,
            "minimum": minimum,
            "ok": ok,
        }

    def subset(category: str):
        return {
            e["id"]: {
                "durationSeconds": e.get("metrics", {}).get(
                    "durationSeconds", 0.0
                ),
                "rms": e.get("metrics", {}).get("rms", 0.0),
                "spectralCentroidHz": e.get("metrics", {}).get(
                    "spectralCentroidHz", 0.0
                ),
                "f0MedianHz": e.get("metrics", {}).get("f0MedianHz", 0.0),
                "f0RangeSemitones": e.get("metrics", {}).get(
                    "f0RangeSemitones", 0.0
                ),
                "f0SlopeHzPerSecond": e.get("metrics", {}).get(
                    "f0SlopeHzPerSecond", 0.0
                ),
                "pauseCount": e.get("metrics", {}).get("pauseCount", 0),
                "pauseTotalSeconds": e.get("metrics", {}).get(
                    "pauseTotalSeconds", 0.0
                ),
                "voicedFraction": e.get("metrics", {}).get(
                    "voicedFraction", 0.0
                ),
            }
            for e in by_category.get(category, [])
        }

    rate_metrics = subset("rate")
    rate_comparison = {}
    if all(k in rate_metrics for k in ("rate_slow", "rate_normal", "rate_fast")):
        slow = rate_metrics["rate_slow"]["durationSeconds"]
        normal = rate_metrics["rate_normal"]["durationSeconds"]
        fast = rate_metrics["rate_fast"]["durationSeconds"]
        rate_comparison = {
            "slowSeconds": slow,
            "normalSeconds": normal,
            "fastSeconds": fast,
            "fastOverSlowDuration": round(fast / max(slow, 1e-9), 4),
            "normalOverSlowDuration": round(normal / max(slow, 1e-9), 4),
        }

    pitch_metrics = subset("pitch")
    pitch_comparison = {}
    if all(k in pitch_metrics for k in ("pitch_low", "pitch_mid", "pitch_high")):
        low = pitch_metrics["pitch_low"]["f0MedianHz"]
        mid = pitch_metrics["pitch_mid"]["f0MedianHz"]
        high = pitch_metrics["pitch_high"]["f0MedianHz"]
        pitch_comparison = {
            "lowF0MedianHz": low,
            "midF0MedianHz": mid,
            "highF0MedianHz": high,
            "highOverLowF0": round(high / max(low, 1e-9), 4),
        }

    determinism = None
    if args.compare_root:
        other_root = Path(args.compare_root)
        other_manifest = json.loads(
            (other_root / "manifests" / "corpus_manifest.json").read_text()
        )
        other_items = {e["id"]: e for e in other_manifest.get("items", [])}
        mismatches = []
        identical = 0
        for e in out_items:
            other = other_items.get(e["id"])
            if other is None:
                mismatches.append(f"missing in rerun: {e['id']}")
                continue
            other_path = other_root / other["file"]
            if not other_path.is_file():
                mismatches.append(f"missing rerun file: {e['id']}")
                continue
            other_hash = hashlib.sha256(other_path.read_bytes()).hexdigest()
            if e.get("sha256") != other_hash:
                mismatches.append(
                    f"hash mismatch {e['id']}: {e.get('sha256')} != "
                    f"{other_hash}"
                )
            else:
                identical += 1
        if len(other_items) != len(out_items):
            mismatches.append(
                f"item count {len(out_items)} != {len(other_items)}"
            )
        determinism = {
            "items": len(out_items),
            "identical": identical,
            "mismatches": mismatches,
            "ok": len(mismatches) == 0,
        }
        if mismatches:
            all_ok = False
        print(
            f"DETERMINISM items={len(out_items)} identical={identical} "
            f"mismatches={len(mismatches)} ok={'yes' if not mismatches else 'no'}"
        )

    total_duration = sum(
        e.get("metrics", {}).get("durationSeconds", 0.0) for e in out_items
    )
    total_bytes = sum(e.get("bytes", 0) for e in out_items)
    summary = {
        "schema": "speech-engine-validation-metrics-v1",
        "manifestSchema": manifest.get("schema"),
        "items": len(out_items),
        "integrityAllPassed": all_ok,
        "categoryCoverageOk": category_ok,
        "categories": category_report,
        "totalDurationSeconds": round(total_duration, 3),
        "totalBytes": total_bytes,
        "rateComparison": rate_comparison,
        "pitchComparison": pitch_comparison,
        "prosody": subset("prosody"),
        "emotion": subset("emotion"),
        "expressive": subset("expressive"),
        "voiceIdentity": subset("voice_identity"),
        "coarticulation": subset("coarticulation"),
        "streaming": subset("streaming"),
        "englishPhonemeFormant": subset("english_phoneme_formant"),
        "formantService": subset("formant_service"),
        "determinism": determinism,
        "notes": (
            "Objective signal metrics only (duration/RMS/peak/DC/clipping/"
            "silence/spectral bands/F0/pause proxies). No intelligibility, "
            "naturalness or human-listening score is computed or claimed."
        ),
    }

    metrics_dir = root / "metrics"
    metrics_dir.mkdir(parents=True, exist_ok=True)
    (metrics_dir / "corpus_metrics.json").write_text(
        json.dumps({"summary": summary, "items": out_items}, indent=2)
        + "\n"
    )
    (metrics_dir / "corpus_summary.json").write_text(
        json.dumps(summary, indent=2) + "\n"
    )
    verified_manifest = dict(manifest)
    verified_manifest["integrityAllPassed"] = all_ok
    verified_manifest["categoryCoverageOk"] = category_ok
    verified_manifest["totalDurationSeconds"] = summary[
        "totalDurationSeconds"
    ]
    verified_manifest["totalBytes"] = total_bytes
    verified_manifest["items"] = out_items
    (root / "manifests" / "corpus_manifest_with_metrics.json").write_text(
        json.dumps(verified_manifest, indent=2) + "\n"
    )
    csv_fields = [
        "id",
        "category",
        "pipeline",
        "voice",
        "expression",
        "style",
        "durationSeconds",
        "rms",
        "peak",
        "dcOffset",
        "clippedSamples",
        "maxAbsSampleStep",
        "silenceRatio",
        "pauseCount",
        "pauseTotalSeconds",
        "spectralCentroidHz",
        "lowBandRatio",
        "midBandRatio",
        "highBandRatio",
        "f0MedianHz",
        "f0MinHz",
        "f0MaxHz",
        "f0RangeSemitones",
        "f0SlopeHzPerSecond",
        "voicedFraction",
        "bytes",
        "sha256",
        "integrityOk",
    ]
    with (metrics_dir / "corpus_metrics.csv").open("w", newline="") as fh:
        writer = csv.DictWriter(fh, fieldnames=csv_fields)
        writer.writeheader()
        for e in out_items:
            m = e.get("metrics", {})
            row = {
                "id": e.get("id", ""),
                "category": e.get("category", ""),
                "pipeline": e.get("pipeline", ""),
                "voice": e.get("voice", ""),
                "expression": e.get("expression", ""),
                "style": e.get("style", ""),
                "durationSeconds": m.get("durationSeconds", 0.0),
                "rms": m.get("rms", 0.0),
                "peak": m.get("peak", 0.0),
                "dcOffset": m.get("dcOffset", 0.0),
                "clippedSamples": m.get("clippedSamples", 0),
                "maxAbsSampleStep": m.get("maxAbsSampleStep", 0.0),
                "silenceRatio": m.get("silenceRatio", 0.0),
                "pauseCount": m.get("pauseCount", 0),
                "pauseTotalSeconds": m.get("pauseTotalSeconds", 0.0),
                "spectralCentroidHz": m.get("spectralCentroidHz", 0.0),
                "lowBandRatio": m.get("lowBandRatio", 0.0),
                "midBandRatio": m.get("midBandRatio", 0.0),
                "highBandRatio": m.get("highBandRatio", 0.0),
                "f0MedianHz": m.get("f0MedianHz", 0.0),
                "f0MinHz": m.get("f0MinHz", 0.0),
                "f0MaxHz": m.get("f0MaxHz", 0.0),
                "f0RangeSemitones": m.get("f0RangeSemitones", 0.0),
                "f0SlopeHzPerSecond": m.get("f0SlopeHzPerSecond", 0.0),
                "voicedFraction": m.get("voicedFraction", 0.0),
                "bytes": e.get("bytes", 0),
                "sha256": e.get("sha256", ""),
                "integrityOk": e.get("integrityOk", False),
            }
            writer.writerow(row)

    for category, report in category_report.items():
        print(
            f"CATEGORY {category} count={report['count']} "
            f"minimum={report['minimum']} ok={'yes' if report['ok'] else 'no'}"
        )
    failed = [e for e in out_items if not e.get("integrityOk", False)]
    for e in failed:
        print(
            f"INTEGRITY_FAIL {e.get('id')} issues="
            + "; ".join(e.get("integrityIssues", []))
        )
    print(
        f"METRICS items={len(out_items)} totalDuration="
        f"{summary['totalDurationSeconds']}s totalBytes={total_bytes} "
        f"integrity={'pass' if all_ok else 'fail'} "
        f"categories={'pass' if category_ok else 'fail'}"
    )
    if rate_comparison:
        print(
            "RATE_COMPARISON "
            + " ".join(f"{k}={v}" for k, v in rate_comparison.items())
        )
    if pitch_comparison:
        print(
            "PITCH_COMPARISON "
            + " ".join(f"{k}={v}" for k, v in pitch_comparison.items())
        )
    ok = all_ok and category_ok
    print("PASS speech corpus metrics" if ok else "FAIL speech corpus metrics")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
