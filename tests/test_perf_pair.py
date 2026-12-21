"""Exercise the two-run report with archived data and temporary fixtures."""
import contextlib
import csv
import io
import tempfile
import unittest
from pathlib import Path

from perf_pair import GROUPS, read_runs, report
from perf_report import validate_v6, validate_v7, weight_mean


DATA = Path(__file__).parent / "baselines"
V3 = [DATA / "2026-12-20-3ds-v3.1" / f"v3-00{i}.csv" for i in (3, 4)]
V4 = [DATA / "2026-12-20-3ds-v4" / f"v4-00{i}.csv" for i in (1, 3)]
V5 = [DATA / "2026-12-20-3ds-v5" / f"v5-00{i}.csv" for i in (1, 2)]
V6 = [DATA / "2026-12-20-3ds-v6" / f"v6-00{i}.csv" for i in (1, 2)]
V7 = [DATA / "2026-12-20-3ds-v7" / f"v7-00{i}.csv" for i in (1, 2)]


def render(baseline, current):
    output = io.StringIO()
    with contextlib.redirect_stdout(output):
        report(baseline, current)
    return output.getvalue()


class PerfPairTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def fixture(self, index=0, *, keep=29, **changes):
        # Reuse real V4 timings and counts. Add synthetic V5 fields in memory.
        with V4[index].open(newline="", encoding="utf-8-sig") as src:
            rows = list(csv.DictReader(src))
        for row in rows:
            row.update(suite="5", ui_cache_frames=row["ui_frames"])
            for g in GROUPS:
                for stage in ("dispatch", "apply", "late_dispatch", "late_apply", "late_render0"):
                    row[f"{g}_{stage}_us"] = "0.00"
        rows[-1].update(changes)
        path = self.root / f"test-{index}.csv"
        with path.open("w", newline="", encoding="utf-8") as dst:
            writer = csv.DictWriter(dst, rows[0].keys())
            writer.writeheader()
            writer.writerows(rows[:keep])
        return path

    def test_previous_hardware_result(self):
        out = render(V3, V4)
        self.assertIn("410 to 96 across 89,088 blocks", out)
        self.assertIn("40 of 1035 / 40 of 1035", out)
        self.assertIn("all_3d | 2.83 / 2.66 | 4.82 / 4.82 | - / - | 81.374 / 80.599", out)
        self.assertIn("No regressions flagged", out)

    def test_v5_hardware_result(self):
        out = render(V4, V5)
        self.assertIn("96 to 43 across 89,088 blocks", out)
        self.assertIn("dx7_three | 10 / 9 | 0 / 0", out)
        self.assertIn("juno_three | attack | 6 / 7 | 195.94 / 202.92", out)
        self.assertIn("all_3d | 4.82 / 4.82 | 5.16 / 5.16", out)
        self.assertIn("31 of 31 / 31 of 31", out)
        self.assertNotIn("Higher over_budget", out)

    def test_v6_hardware_result(self):
        out = render(V5, V6)
        self.assertIn("43 to 17 across 89,088 blocks", out)
        self.assertIn("juno_three | 6 / 7 | 0 / 0", out)
        self.assertIn("all_3d | 5.16 / 5.16 | 6.82 / 6.82", out)
        self.assertIn("all_3d | 14.428 / 14.482 | 4.006 / 3.928 | 40.767 / 42.620", out)
        self.assertIn("Higher over_budget in dx7_three, mix_all.", out)
        # Fewer total misses in all_3d, but more at note starts.
        self.assertIn("Higher attack_late in dx7_three, mix_all, all_3d.", out)
        self.assertNotIn("Higher mean_us", out)

    def test_v7_hardware_result(self):
        out = render(V6, V7)
        self.assertIn("17 to 8 across 89,088 blocks", out)
        self.assertIn("Late attack | 9 of 1035 / 6 of 1035 | 0 of 1035 / 1 of 1035", out)
        self.assertIn("all_3d | attack | 5 / 3 | 0 / 0", out)
        self.assertIn("fx_3d | pitched | 13 | 0 / 1 | 9.00 / 9.00 | 66.00 / 66.00", out)
        self.assertIn("all_3d | rhythm | 36 | 0 / 0 | 1.33 / 1.33 | 2.00 / 2.00", out)
        self.assertIn("all_3d | 6.82 / 6.82 | 6.99 / 6.99", out)
        self.assertIn("Higher steady_late in all_ui, all_3d.", out)
        self.assertNotIn("Higher over_budget", out)

    def test_v6_split_and_top_timing(self):
        row = {"scenario": "dry_ui", "blocks": "1536", "weight_mean": "10.00", "ui_frames": "40",
               "ui_left_ms": "20.000", "ui_right_ms": "0", "ui_backdrop_ms": "4.000",
               "ui_scope_ms": "2.000", "ui_bursts_ms": "6.000", "ui_overlay_ms": "8.001"}
        for g in GROUPS:
            for key in ("blocks", "late", "weight0", "weight1", "late_weight0", "late_weight1"):
                row[g + "_" + key] = "0"
        row.update(attack_blocks="3", attack_late="1", attack_weight0="14", attack_weight1="16",
                   attack_late_weight0="6", attack_late_weight1="4", steady_blocks="1533",
                   steady_weight0="7665", steady_weight1="7665")
        validate_v6(row, "test")
        self.assertEqual(weight_mean(row, 0, False), "4.00")
        self.assertEqual(weight_mean(row, 0, True), "6.00")
        for change in ({"attack_late_weight0": "15"}, {"steady_late_weight1": "1"},
                       {"weight_mean": "11"}, {"ui_bursts_ms": "5.00"}, {"ui_frames": "0"}):
            with self.subTest(change=change), self.assertRaises(ValueError):
                validate_v6(dict(row, **change), "test")

    def test_v7_attack_types(self):
        row = dict(scenario="mix", attack_blocks="3", attack_late="1", attack_max_us="100",
                   rhythm_blocks="2", rhythm_late="0", rhythm_starts="4", rhythm_queued="6",
                   pitched_blocks="1", pitched_late="1", pitched_starts="9", pitched_queued="66")
        for key in ("mean_us", "dispatch_us", "apply_us", "render0_us"):
            row["rhythm_" + key] = "10"
            row["pitched_" + key] = "20"
            row["attack_" + key] = "13.33"
        validate_v7(row, "test")
        for change in ({"rhythm_blocks": "3"}, {"pitched_late": "0"}, {"rhythm_starts": "1"},
                       {"pitched_queued": "-1"}, {"rhythm_apply_us": "nan"}, {"pitched_mean_us": "19"}):
            with self.subTest(change=change), self.assertRaises(ValueError):
                validate_v7(dict(row, **change), "test")

    def test_v7_report_against_v6(self):
        # Put all starts in one subgroup to exercise the empty group too.
        paths = []
        for src in V6:
            with src.open(newline="", encoding="utf-8-sig") as f:
                rows = list(csv.DictReader(f))
            for row in rows:
                row.update(suite="7", pitched_starts=row["attack_blocks"], pitched_queued="0",
                           rhythm_starts="0", rhythm_queued="0")
                for k in ("blocks", "late", "mean_us", "dispatch_us", "apply_us", "render0_us"):
                    row["pitched_" + k] = row["attack_" + k]
                    row["rhythm_" + k] = "0"
            paths.append(self.root / src.name)
            with paths[-1].open("w", newline="", encoding="utf-8") as f:
                writer = csv.DictWriter(f, rows[0].keys())
                writer.writeheader()
                writer.writerows(rows)
        out = render(V6, paths)
        self.assertIn("all_3d | pitched | 49 |", out)
        self.assertNotIn("all_3d | rhythm |", out)

    def test_detects_changes_and_separates_one_off_noise(self):
        first = self.fixture(ui_cache_frames="0", ui_fps="4.00", p99_us="4010",
                             level="0", pre_empty="1", min_ready="0", worker_stalls="1",
                             over_budget="12", attack_late="6")
        second = self.fixture(1, ui_fps="4.01")
        out = render(V4, [first, second])
        for message in ("without the MIX cache", "Lower ui_fps in all_3d", "was silent",
                        "1 pre_empty", "1 worker_stalls", "queue depth fell",
                        "Higher over_budget in all_3d"):
            self.assertIn(message, out)
        self.assertNotIn("Higher p99_us", out)

    def test_rejects_incomplete_or_incompatible_runs(self):
        for changes, error in (({"keep": 0}, "no completed"), ({"keep": 28}, "incomplete"),
                               ({"platform": "host"}, "platform"), ({"core_report": "other"}, "core_report"),
                               ({"attack_blocks": "48", "steady_blocks": "1415"}, "attack_blocks"),
                               ({"attack_late": "0"}, "late counts"), ({"ui_cache_frames": "999"}, "cached"),
                               ({"ui_fps": "nan"}, "ui_fps"), ({"pre_empty": "99999"}, "pre_empty")):
            with self.subTest(changes=changes), self.assertRaisesRegex(ValueError, error):
                read_runs(V4 + [self.fixture(**changes), self.fixture(1)])

    def test_missing_frames_and_late_means(self):
        out = render(V4, [self.fixture(ui_frames="0", ui_cache_frames="0", ui_fps="0",
                                      ui_bottom_ms="-1", release_late_apply_us="301.00"),
                          self.fixture(1)])
        self.assertIn("submitted no frames", out)
        self.assertIn("all_3d | release | 1 / 0 | 0.00 / - | 301.00 / - | 0.00 / -", out)
        self.assertNotIn("-1 / 80.599", out)

    def test_rejects_copy_and_mixed_suite(self):
        copy = self.root / "copy.csv"
        copy.write_bytes(V4[0].read_bytes())
        with self.assertRaisesRegex(ValueError, "duplicates"):
            read_runs([V4[0], copy])
        with self.assertRaisesRegex(ValueError, "within a pair"):
            read_runs([V4[0], self.fixture(1)])


if __name__ == "__main__":
    unittest.main()
