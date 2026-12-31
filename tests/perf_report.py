"""Inspect Vibe Perf CSVs. Supports V1 through V7."""
import argparse
import csv
import math
from pathlib import Path

SUITES = ("1", "2", "3", "4", "5", "6", "7")
ATTACKS = ("rhythm", "pitched")
COMMON = ("idle drums shots tape4 sampler_8s juno_note juno_chord juno_three "
          "dx7_note dx7_chord dx7_three mix mix_shots mix_fx mix_all").split()
EFFECTS = "no_sends drive crush tone echo reverb sweep dry_repeat".split()
SCENES = {"dry": "dry_repeat", "fx": "mix_fx", "all": "mix_all"}
VISUAL = [name + suffix for name in SCENES for suffix in ("_ui", "_3d")]
CONFIG = ("platform", "rate", "frames", "requested_cpu_pct", "core1_worker")
GROUPS = ("attack", "release", "follow", "steady")
UI = ("update", "sync", "left", "right", "bottom", "submit")
LAYERS = ("backdrop", "scope", "bursts", "overlay")


def validate_v6(row, path):
    name = row["scenario"]
    weight = 0
    for g in GROUPS:
        for core in (0, 1):
            count = int(row[f"{g}_weight{core}"])
            late = int(row[f"{g}_late_weight{core}"])
            if (not 0 <= late <= count or (late and not int(row[g + "_late"])) or
                    (count != late and row[g + "_blocks"] == row[g + "_late"])):
                raise ValueError(f"{path} has invalid {g} core {core} weight for {name}")
            weight += count
    if not math.isclose(weight / int(row["blocks"]), float(row["weight_mean"]), abs_tol=0.0051):
        raise ValueError(f"{path} has inconsistent total oscillator weight for {name}")
    layers = [float(row[f"ui_{key}_ms"]) for key in LAYERS]
    if int(row["ui_frames"]):
        eyes = float(row["ui_left_ms"]) + float(row["ui_right_ms"])
        # Each of the six timing fields is rounded to the nearest 0.001 ms.
        if not all(0 <= v < math.inf for v in layers) or not math.isclose(sum(layers), eyes, abs_tol=0.0031):
            raise ValueError(f"{path} has inconsistent top layer timings for {name}")
    elif any(v != -1 for v in layers):
        raise ValueError(f"{path} has top layer timings without frames for {name}")


def validate_v7(row, path):
    name = row["scenario"]
    for key in ("blocks", "late"):
        if sum(int(row[f"{g}_{key}"]) for g in ATTACKS) != int(row[f"attack_{key}"]):
            raise ValueError(f"{path} has inconsistent attack {key} for {name}")
    for g in ATTACKS:
        n, late, starts, queued = (int(row[f"{g}_{k}"]) for k in ("blocks", "late", "starts", "queued"))
        if not 0 <= late <= n <= starts or queued < 0 or (not n and (starts or queued)):
            raise ValueError(f"{path} has invalid {g} counts for {name}")
    for key in ("mean_us", "dispatch_us", "apply_us", "render0_us"):
        total = 0
        for g in ATTACKS:
            n = int(row[g + "_blocks"])
            value = float(row[f"{g}_{key}"])
            if not 0 <= value <= float(row["attack_max_us"]) or (not n and value):
                raise ValueError(f"{path} has invalid {g} {key} for {name}")
            total += n * value
        # The subgroup means and their weighted mean are rounded independently.
        mean = total / max(1, int(row["attack_blocks"]))
        if not math.isclose(mean, float(row["attack_" + key]), abs_tol=0.0101):
            raise ValueError(f"{path} has inconsistent attack {key} for {name}")


def load(path, *, verbose=True):
    rows = {}
    with path.open(encoding="utf-8-sig", newline="") as src:
        for row in csv.DictReader(src, strict=True):
            if None in row or None in row.values() or not row["core_report"]:
                raise ValueError(f"{path} has a truncated or malformed row")
            if not rows:
                first = row
                if first["suite"] not in SUITES or first["platform"] not in ("host", "3ds"):
                    raise ValueError(f"{path} has an unsupported suite or platform")
                expected = COMMON[:]
                if first["suite"] != "1":
                    expected += EFFECTS
                    if first["platform"] == "3ds":
                        expected += VISUAL
            name = row["scenario"]
            # Early V1 builds used a different, short sampler score.
            # Permit it without comparing it with the eight-second chord.
            if name == "sampler" and first["suite"] == "1" and "sampler_8s" not in rows:
                expected[4] = "sampler"
            if name in rows or name not in expected or int(row["blocks"]) != 1536:
                raise ValueError(f"{path} has duplicate or incompatible rows")
            for field in CONFIG + ("suite", "deadline_us"):
                if row[field] != first[field]:
                    raise ValueError(f"{path} changes {field} mid-run")
            if not math.isfinite(float(row["mean_us"])) or float(row["mean_us"]) <= 0:
                raise ValueError(f"{path} has an invalid mean for {name}")
            if int(row["suite"]) >= 4:
                for field, total in (("blocks", "blocks"), ("late", "over_budget")):
                    if sum(int(row[g + "_" + field]) for g in GROUPS) != int(row[total]):
                        raise ValueError(f"{path} has inconsistent {field} counts for {name}")
                for g in GROUPS:
                    if not 0 <= int(row[g + "_late"]) <= int(row[g + "_blocks"]):
                        raise ValueError(f"{path} has invalid {g} counts for {name}")
            if int(row["suite"]) >= 5:
                if not 0 <= int(row["ui_cache_frames"]) <= int(row["ui_frames"]):
                    raise ValueError(f"{path} has invalid cached frame counts for {name}")
                for g in GROUPS:
                    for stage, parent in (("dispatch", "events"), ("apply", "events"), ("render0", "render0")):
                        t = float(row[f"{g}_{stage}_us"])
                        late = float(row[f"{g}_late_{stage}_us"])
                        if not (0 <= t <= float(row[f"{g}_{parent}_us"]) and 0 <= late <= float(row[g + "_max_us"])):
                            raise ValueError(f"{path} has invalid {g} {stage} timing for {name}")
                        if not int(row[g + "_late"]) and late:
                            raise ValueError(f"{path} reports {g} late timing without any late blocks for {name}")
                    # Independent column rounding can add 0.01 us.
                    if float(row[g + "_dispatch_us"]) + float(row[g + "_apply_us"]) > float(row[g + "_events_us"]) + 0.02:
                        raise ValueError(f"{path} has inconsistent {g} event timing for {name}")
            if int(row["suite"]) >= 6:
                validate_v6(row, path)
            if int(row["suite"]) >= 7:
                validate_v7(row, path)
            rows[name] = row
    if not rows:
        raise ValueError(f"{path} has no completed scenarios")
    if verbose:
        print(f"{path} (V{first['suite']}, {first['platform']}, {len(rows)}/{len(expected)} scenarios)")
        print(first["core_report"].split("|")[0])
        if len(rows) != len(expected):
            print("Incomplete run. Missing " + ", ".join(n for n in expected if n not in rows))
    return rows


def delta(rows, name, base, field):
    return float(rows[name][field]) - float(rows[base][field])


def breakdown(rows):
    if "idle" in rows:
        idle = rows["idle"]
        print("\nIdle stage means in us per block")
        for field in ("wait", "merge", "events", "split", "render0", "mixdown",
                      "transport_tape", "punch", "fx", "tail"):
            print(f"  {field:16} {idle[field + '_us']:>9}")
        print(f"  {'meter and scope':16} {idle['stats_us']:>9}  outside block timer")
    if "mix_shots" in rows:
        print("\nChange from mix_shots in us per block. Hook is inside mixdown.")
        print("case              total     mixdown       hook   master FX")
        for name in EFFECTS + ["mix_fx"]:
            if name not in rows:
                continue
            values = []
            for key in ("mean_us", "mixdown_us", "mixer_hook_us", "fx_us"):
                if float(rows[name][key]) < 0:
                    values.append(f"{'-':>10}")
                else:
                    values.append(f"{delta(rows, name, 'mix_shots', key):+10.2f}")
            print(f"{name:12}" + " ".join(values))
    if any(name in rows for name in VISUAL):
        print("\nGraphics change vs static display. FPS counts submitted frames.")
        print("case            vs             mean us    p99 us   late    dry    FPS")
        for scene, base in SCENES.items():
            for name in (scene + "_ui", scene + "_3d"):
                if name not in rows or base not in rows:
                    continue
                print(f"{name:15} {base:12} {delta(rows, name, base, 'mean_us'):+9.2f} "
                      f"{delta(rows, name, base, 'p99_us'):+9.2f} "
                      f"{delta(rows, name, base, 'over_budget'):+6.0f} "
                      f"{delta(rows, name, base, 'dry_edges'):+6.0f} {rows[name]['ui_fps']:>6}")


def event_report(rows):
    suite = int(next(iter(rows.values()))["suite"])
    if "reverb" in rows and "reverb_us" in rows["reverb"]:
        print("\nReverb in us per block, already included in mixdown")
        for name in ("mix_shots", "reverb", "mix_fx", "mix_all", "all_ui", "all_3d"):
            if name in rows:
                print(f"  {name:12} {rows[name]['reverb_us']:>9}")
    if suite >= 5:
        print("\nEvent stages in us per block, already included in events. Dashes mean no late blocks.")
        print("case         group    dispatch    apply   late dispatch    apply  render0")
        for name, row in rows.items():
            for g in GROUPS:
                late = int(row[g + "_late"])
                if not late and not (name in ("juno_three", "dx7_three", "mix_all") and g in ("attack", "release")):
                    continue
                if not int(row[g + "_blocks"]):
                    continue
                part = [row[f"{g}_{k}_us"] for k in ("dispatch", "apply")]
                slow = [row[f"{g}_late_{k}_us"] if late else "-" for k in ("dispatch", "apply", "render0")]
                print(f"{name:12} {g:8} {part[0]:>8} {part[1]:>8} {slow[0]:>15} {slow[1]:>8} {slow[2]:>8}")
    if suite >= 7:
        print("\nAttack blocks by type. Starts and queued AMY deltas are means per block. Times in us.")
        print("case         group     blocks late  starts  queued      mean dispatch    apply  render0")
        for name, row in rows.items():
            for g in ATTACKS:
                n = int(row[g + "_blocks"])
                if n:
                    print(f"{name:12} {g:9} {n:6} {row[g + '_late']:>4} "
                          f"{int(row[g + '_starts']) / n:7.2f} {int(row[g + '_queued']) / n:7.2f} "
                          f"{row[g + '_mean_us']:>9} {row[g + '_dispatch_us']:>8} "
                          f"{row[g + '_apply_us']:>8} {row[g + '_render0_us']:>8}")
    print("\nNote timing in us per block. Follow is the block after a note event.")
    print("case         group    blocks late      mean       max     wait   events    split  render0  mixdown")
    for name, row in rows.items():
        if name not in ("juno_three", "dx7_three", "mix_all") and not int(row["over_budget"]):
            continue
        for g in GROUPS:
            n = int(row[g + "_blocks"])
            if not n:
                continue
            keys = ("mean", "max", "wait", "events", "split", "render0", "mixdown")
            values = [float(row[f"{g}_{k}_us"]) for k in keys]
            print(f"{name:12} {g:8} {n:6} {row[g + '_late']:>4} "
                  f"{values[0]:9.2f} {values[1]:9.2f}" + "".join(f" {x:8.2f}" for x in values[2:]))
    if suite >= 6:
        print("\nMean oscillator weights at note starts. Dashes mean no blocks in that group.")
        print("case          on time 0  on time 1     late 0     late 1")
        for name, r in rows.items():
            if not int(r["attack_blocks"]):
                continue
            print(f"{name:12}" + "".join(f" {weight_mean(r, core, late):>10}"
                                      for late in (False, True) for core in (0, 1)))
    if any(name in rows for name in VISUAL):
        print("\nWall ms per submitted frame including audio preemption")
        keys = UI + LAYERS if suite >= 6 else UI
        print("case         " + "".join(f" {k:>8}" for k in keys))
        for name in VISUAL:
            if name in rows and int(rows[name]["ui_frames"]):
                print(f"{name:13}" + "".join(f" {float(rows[name]['ui_' + k + '_ms']):8.2f}" for k in keys))


def weight_mean(row, core, late):
    n = int(row["attack_late"])
    total = int(row[f"attack_late_weight{core}"])
    if not late:
        n = int(row["attack_blocks"]) - n
        total = int(row[f"attack_weight{core}"]) - total
    return f"{total / n:.2f}" if n else "-"


def totals(label, rows):
    def count(key):
        return sum(int(row[key]) for row in rows.values())

    print(f"{label} over budget {count('over_budget'):,} of {count('blocks'):,} blocks, "
          f"{count('worker_stalls'):,} worker stalls")
    first = next(iter(rows.values()))
    if int(first["suite"]) >= 4:
        print("  Late blocks by group   " + "   ".join(
            f"{g} {count(g + '_late'):,}/{count(g + '_blocks'):,}" for g in GROUPS))
    if first["platform"] == "3ds" and first["suite"] != "1":
        ready = min(int(r["min_ready"]) for r in rows.values())
        print(f"  Empty queue observed on {count('dry_callbacks'):,}/{count('callbacks'):,} callbacks "
              f"and {count('pre_empty'):,}/{count('pre_checks'):,} refill checks. "
              f"Minimum ready buffers {ready}.")


def report(current, baseline=None):
    first = next(iter(current.values()))
    detailed = first["suite"] != "1"
    if baseline:
        other = next(iter(baseline.values()))
        for field in CONFIG:
            if first[field] != other[field]:
                raise ValueError(f"{field} differs between runs")
        if first["suite"] != other["suite"]:
            print("Cross-version comparison on shared rows only. Timing probes differ.")
        elif set(current) != set(baseline):
            raise ValueError("Run coverage differs")
        if not set(current).intersection(baseline):
            raise ValueError("No common workloads")
        shared = current.keys() & baseline.keys()
        if set(current) != set(baseline):
            print("Totals cover shared scenarios only.")
        totals("Baseline", {name: baseline[name] for name in shared})
        totals("Current", {name: current[name] for name in shared})
    else:
        totals("Current", current)
    print("scenario       mean us    p95 us    p99 us    max us  late   dry  stalls" +
          ("   mean change" if baseline else ""))
    for name, row in current.items():
        dry = row["dry_edges"] if detailed else row["dsp_gaps"]
        change = ""
        if baseline and name in baseline:
            ratio = float(row["mean_us"]) / float(baseline[name]["mean_us"])
            change = f"{100 * (ratio - 1):+12.1f}%"
        print(f"{name:12} {row['mean_us']:>9} {row['p95_us']:>9} {row['p99_us']:>9} "
              f"{row['max_us']:>9} {row['over_budget']:>5} {dry if dry != '-1' else '-':>5} "
              f"{row['worker_stalls']:>7}{change}")
        if name != "idle" and float(row["level"]) == 0:
            print("  Warning: silent test")
        if name in VISUAL and int(row["ui_frames"]) == 0:
            print("  Warning: no UI frames submitted")
        elif name in VISUAL and int(row["suite"]) >= 5:
            cached = int(row["ui_cache_frames"])
            if cached != int(row["ui_frames"]):
                print(f"  MIX cache available in {cached}/{row['ui_frames']} frames. Check VRAM allocation.")
    if baseline and detailed and other["suite"] != "1" and first["platform"] == "3ds":
        print("\nChange vs baseline in us per block, late count and submitted FPS")
        print("case              hook       p99     late      FPS")
        for name, row in current.items():
            if name not in baseline:
                continue
            def diff(key):
                return float(row[key]) - float(baseline[name][key])
            fps = f"{diff('ui_fps'):+8.2f}" if name in VISUAL else ""
            print(f"{name:12} {diff('mixer_hook_us'):+9.1f} {diff('p99_us'):+9.1f} "
                  f"{diff('over_budget'):+8.0f} {fps}")
    if first["platform"] == "host":
        print("Host throughput only. No simulated DSP queue or real-time console scheduling.")
    elif detailed:
        print("Dry counts callback transitions to an empty queue. Audible dropout count is unknown.")
    else:
        print("V1 dry counts legacy refill flags. They can overstate queue starvation.")
    if detailed:
        breakdown(current)
    if int(first["suite"]) >= 4:
        event_report(current)
    if int(first["suite"]) >= 3 and first["platform"] == "3ds":
        print("\nMean us per four-block buffer")
        print("case             flush    handoff     total")
        for name in ("idle", "mix_shots", "drive", "crush", "mix_all", "all_ui", "all_3d"):
            if name in current:
                r = current[name]
                print(f"{name:12} {r['flush_us']:>9} {r['handoff_us']:>10} {r['submit_us']:>9}")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("current", type=Path)
    cli.add_argument("--baseline", type=Path)
    args = cli.parse_args()
    try:
        report(load(args.current), load(args.baseline) if args.baseline else None)
    except (OSError, KeyError, ValueError, ZeroDivisionError, csv.Error) as exc:
        cli.error(str(exc))
