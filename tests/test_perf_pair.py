"""Exercise the two-run report with archived data and temporary V5 fixtures."""
import contextlib
import csv
import io
import tempfile
import unittest
from pathlib import Path

from perf_pair import GROUPS, read_runs, report


DATA = Path(__file__).parent / "baselines"
V3 = [DATA / "2026-12-20-3ds-v3.1" / f"v3-00{i}.csv" for i in (3, 4)]
V4 = [DATA / "2026-12-20-3ds-v4" / f"v4-00{i}.csv" for i in (1, 3)]
V5 = [DATA / "2026-12-20-3ds-v5" / f"v5-00{i}.csv" for i in (1, 2)]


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
