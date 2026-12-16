from __future__ import annotations

import importlib.util
import json
import sys
import unittest
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
from types import ModuleType
from typing import Any
from unittest.mock import patch

from src.tests.fixtures import REPO_ROOT

RUN_PATH = REPO_ROOT / "ogc2026" / "run.py"


def _load_run_module() -> ModuleType:
    spec = importlib.util.spec_from_file_location("ogc2026_benchmark_run", RUN_PATH)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"cannot load {RUN_PATH}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class BenchmarkGridTests(unittest.TestCase):
    def test_cli_defaults_use_four_threads(self) -> None:
        run = _load_run_module()
        with patch.object(sys, "argv", [str(RUN_PATH)]):
            args = run._parse_args()

        self.assertEqual(args.nfp_threads, 4)
        self.assertEqual(args.repair_threads, 4)
        self.assertEqual(args.initial_portfolio, "diverse")
        self.assertFalse(hasattr(args, "single_initial"))
        for removed in (
            "no_mip",
            "compare_mip",
            "mip_timelimit",
            "mip_candidates_per_block",
            "mip_threads",
            "mip_cycle_constraints",
            "mip_log",
            "solution_bundle_mode",
            "include_phi",
        ):
            self.assertFalse(hasattr(args, removed))

        with patch.object(
            sys,
            "argv",
            [str(RUN_PATH), "--initial-portfolio", "single"],
        ):
            single_args = run._parse_args()
        self.assertEqual(single_args.initial_portfolio, "single")

    def test_grid_values_override_common_cli_defaults(self) -> None:
        run = _load_run_module()
        captured: list[tuple[str, Any]] = []

        def fake_run_benchmarks(
            configs: list[tuple[str, Any]],
            *_args: object,
            **_kwargs: object,
        ) -> list[dict[str, Any]]:
            captured.extend(configs)
            return []

        with TemporaryDirectory() as directory:
            root = Path(directory)
            grid_path = root / "grid.json"
            grid_path.write_text(
                json.dumps(
                    {
                        "overrides": {
                            "nfp_slab_scale_power": 3,
                            "repair_threads": 2,
                            "temperature_fraction": 0.2,
                        }
                    }
                ),
                encoding="utf-8",
            )
            argv = [
                str(RUN_PATH),
                "--prob-dir",
                str(REPO_ROOT / "stage1_problems"),
                "--problems",
                "prob_1.json",
                "--preset",
                "default",
                "--config-grid",
                str(grid_path),
                "--workers",
                "1",
                "--log-dir",
                str(root / "logs"),
            ]
            with (
                patch.object(sys, "argv", argv),
                patch.object(run, "_run_benchmarks", side_effect=fake_run_benchmarks),
                redirect_stdout(StringIO()),
            ):
                run.main()

        self.assertEqual(len(captured), 1)
        name, params = captured[0]
        self.assertEqual(name, "overrides")
        self.assertEqual(params.nfp_slab_scale_power, 3)
        self.assertEqual(params.repair_threads, 2)
        self.assertEqual(params.temperature_fraction, 0.2)

    def test_grid_rejects_removed_mip_fields(self) -> None:
        run = _load_run_module()
        with TemporaryDirectory() as directory:
            grid_path = Path(directory) / "grid.json"
            grid_path.write_text(json.dumps({"removed": {"use_mip": False}}), encoding="utf-8")

            with self.assertRaisesRegex(ValueError, "unknown SolverParams fields.*use_mip"):
                run._load_config_grid(grid_path, run.SolverParams())

    def test_grid_rejects_removed_initial_multistart_field(self) -> None:
        run = _load_run_module()
        with TemporaryDirectory() as directory:
            grid_path = Path(directory) / "grid.json"
            grid_path.write_text(
                json.dumps({"removed": {"initial_multistart": False}}),
                encoding="utf-8",
            )

            with self.assertRaisesRegex(
                ValueError,
                "unknown SolverParams fields.*initial_multistart",
            ):
                run._load_config_grid(grid_path, run.SolverParams())


if __name__ == "__main__":
    unittest.main()
