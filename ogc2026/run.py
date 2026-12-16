from __future__ import annotations

import argparse
import json
import logging
import re
import statistics
import sys
from dataclasses import asdict, fields, replace
from datetime import datetime
from pathlib import Path
from typing import Any, Literal

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent / "baseline"))

from benchmark.runner import print_row as _print_row
from benchmark.runner import run_benchmarks as _run_benchmarks
from src import EntryEventMode, SolverParams


def _parse_args() -> argparse.Namespace:
    defaults = SolverParams()
    parser = argparse.ArgumentParser(
        description="Benchmark the OGC 2026 solver",
        formatter_class=argparse.ArgumentDefaultsHelpFormatter,
    )

    problems = parser.add_argument_group("problem selection")
    problems.add_argument(
        "--prob-dir",
        type=Path,
        default=None,
        help="Directory containing problem JSON files",
    )
    problems.add_argument(
        "--problems",
        default="",
        help="Comma-separated problem file names; empty selects the first files in the directory",
    )
    problems.add_argument(
        "--max-problems",
        type=int,
        default=2,
        help="Maximum number selected when --problems is omitted",
    )

    search = parser.add_argument_group("search")
    search.add_argument(
        "--preset",
        choices=["default", "smoke"],
        default="default",
        help="Benchmark configuration family",
    )
    search.add_argument(
        "--alns-timelimit",
        type=float,
        default=defaults.alns_timelimit,
        help="Wall-clock budget for slab/NFP construction, greedy construction, and ALNS",
    )
    search.add_argument(
        "--max-alns-iterations",
        type=int,
        default=None,
        help="Override every preset ALNS stopping rule; 0 skips ALNS",
    )
    search.add_argument("--seed", type=int, default=defaults.seed, help="Random seed")
    search.add_argument(
        "--temperature-fraction",
        type=float,
        default=defaults.temperature_fraction,
        help="Initial simulated-annealing temperature as a fraction of the initial objective",
    )
    search.add_argument(
        "--cooling",
        type=float,
        default=defaults.cooling,
        help="Terminal temperature ratio T_end/T_0 at the end of the elapsed ALNS budget",
    )
    search.add_argument(
        "--destroy-profile",
        choices=[
            "standard",
            "dense_compact",
            "dense",
            "extreme_compact",
            "extreme",
        ],
        default=defaults.destroy_profile,
        help="Fixed-size destroy operator portfolio",
    )
    search.add_argument("--min-destroy", type=int, default=defaults.min_destroy)
    search.add_argument("--max-destroy", type=int, default=defaults.max_destroy)
    search.add_argument(
        "--initial-portfolio",
        choices=["single", "diverse"],
        default=defaults.initial_portfolio,
        help="Initial-construction portfolio",
    )
    search.add_argument("--update-interval", type=int, default=defaults.update_interval)
    search.add_argument(
        "--operator-exploration",
        type=float,
        default=defaults.smoothing,
        help="Total probability mixed uniformly across each operator portfolio",
    )
    search.add_argument(
        "--operator-reaction",
        type=float,
        default=defaults.operator_reaction,
    )
    search.add_argument(
        "--repair-threads",
        type=int,
        default=defaults.repair_threads,
        help="OpenMP workers for greedy bay/orientation candidate tasks",
    )
    nfp = parser.add_argument_group("NFP")
    nfp.add_argument(
        "--nfp-slab-scale-power",
        type=int,
        default=defaults.nfp_slab_scale_power,
        help="Slab discretization scale exponent",
    )
    nfp.add_argument(
        "--nfp-slab-scale-powers",
        nargs="*",
        type=int,
        default=None,
        help="Benchmark multiple slab scale powers, for example 0 1 2 3",
    )
    nfp.add_argument(
        "--nfp-threads",
        type=int,
        default=defaults.nfp_threads,
        help="Threads for Shapely slab preprocessing and eager native NFP construction",
    )
    nfp.add_argument(
        "--slab-batch-size",
        type=int,
        default=defaults.slab_batch_size,
        help="Row batch size for Shapely slab preprocessing",
    )

    execution = parser.add_argument_group("benchmark execution")
    execution.add_argument(
        "--config-grid",
        type=Path,
        default=None,
        help=(
            "JSON object mapping configuration names to SolverParams overrides; "
            "requires the default preset"
        ),
    )
    execution.add_argument(
        "--workers",
        type=int,
        default=2,
        help="Number of problem/configuration jobs to run concurrently",
    )
    execution.add_argument(
        "--log-level",
        choices=["DEBUG", "INFO", "WARNING", "ERROR"],
        default="WARNING",
        help="Solver logging verbosity",
    )
    execution.add_argument(
        "--json-output",
        type=Path,
        default=None,
        help="Optional path for complete benchmark results",
    )
    execution.add_argument(
        "--log-dir",
        type=Path,
        default=Path("tmp/benchmark_logs"),
        help="Base directory for timestamped per-job DEBUG logs",
    )
    return parser.parse_args()


def main() -> None:
    args = _parse_args()
    logging.basicConfig(
        level=getattr(logging, args.log_level),
        format="%(asctime)s %(levelname)s %(name)s: %(message)s",
    )

    repo_root = Path(__file__).resolve().parents[1]
    log_root = args.log_dir if args.log_dir.is_absolute() else repo_root / args.log_dir
    run_log_dir = log_root / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    run_log_dir.mkdir(parents=True, exist_ok=True)
    prob_dir = args.prob_dir or repo_root / "stage1_exercise_problems"
    prob_files = _problem_files(prob_dir, args.problems, args.max_problems)
    nfp_slab_scale_powers = _nfp_slab_scale_powers(
        args.nfp_slab_scale_power,
        args.nfp_slab_scale_powers,
    )
    configs = _configs(
        args.preset,
        args.alns_timelimit,
        args.seed,
        args.nfp_slab_scale_power,
        args.nfp_threads,
        args.repair_threads,
        args.slab_batch_size,
        args.temperature_fraction,
        args.cooling,
        args.destroy_profile,
        args.min_destroy,
        args.max_destroy,
        args.initial_portfolio,
        args.update_interval,
        args.operator_exploration,
        args.operator_reaction,
    )
    if args.max_alns_iterations is not None:
        configs = [
            (name, replace(params, max_alns_iterations=args.max_alns_iterations))
            for name, params in configs
        ]

    if args.config_grid is not None:
        if args.preset != "default" or len(configs) != 1:
            raise ValueError("--config-grid requires --preset default")
        configs = _load_config_grid(args.config_grid, configs[0][1])
    else:
        configs = _expand_nfp_slab_scale_configs(
            configs,
            nfp_slab_scale_powers,
        )

    print(f"Problems : {', '.join(path.name for path in prob_files)}")
    print(f"Preset   : {args.preset}")
    print("Collision: slab_nfp")
    if args.config_grid is not None:
        print(f"Grid JSON : {args.config_grid}")
        print("Settings  : vary by config; exact parameters are recorded in JSON and job logs")
    else:
        print(f"SA T0 frac: {args.temperature_fraction}")
        print(f"SA T/T0  : {args.cooling}")
        print(f"Destroy op: {args.destroy_profile}")
        print("Repair op : selected fixed portfolio")
        print(f"Initial   : release/official ({args.initial_portfolio})")
        print(
            f"Adaptation: update={args.update_interval} "
            f"exploration={args.operator_exploration:.3f} "
            f"reaction={args.operator_reaction:.3f}"
        )
        print(f"NFP n    : {', '.join(str(n) for n in nfp_slab_scale_powers)}")
        print(f"Repair n : {args.repair_threads}")
    alns_stops = ", ".join(
        f"{name}="
        + (
            f"{params.max_alns_iterations} iterations"
            if params.max_alns_iterations is not None
            else f"{params.alns_timelimit:.1f}s"
        )
        for name, params in configs
    )
    print(f"ALNS stop: {alns_stops}")
    print(f"Configs  : {', '.join(name for name, _params in configs)}")
    print(f"Logs     : {run_log_dir}")
    print("-" * 130)
    print(
        "config        problem        feas  objective      obj1    obj2    obj3  "
        "elapsed  iter  s/iter  imp/iter  accept worse  masks  nfp_s  nfp_tbl  forced"
    )
    print("-" * 130)

    rows = _run_benchmarks(
        configs,
        prob_files,
        max(1, args.workers),
        args.log_level,
        row_callback=_print_row,
        log_dir=run_log_dir,
    )

    print("-" * 130)
    for config_name, _params in configs:
        config_rows = [row for row in rows if row["config"] == config_name]
        if not config_rows:
            continue
        feasible_count = sum(1 for row in config_rows if row["feasible"])
        avg_obj = statistics.fmean(row["objective"] for row in config_rows)
        avg_elapsed = statistics.fmean(row["elapsed_seconds"] for row in config_rows)
        print(
            f"{config_name:<13} feasible={feasible_count}/{len(config_rows)} "
            f"avg_objective={avg_obj:.1f} avg_elapsed={avg_elapsed:.2f}s"
        )

    if args.json_output is not None:
        args.json_output.parent.mkdir(parents=True, exist_ok=True)
        payload = {
            "preset": args.preset,
            "prob_dir": str(prob_dir),
            "problems": [str(path) for path in prob_files],
            "configs": [{"name": name, "params": asdict(params)} for name, params in configs],
            "rows": rows,
        }
        with args.json_output.open("w", encoding="utf-8") as file:
            json.dump(payload, file, indent=2)


def _configs(
    preset: str,
    alns_timelimit: float,
    seed: int,
    nfp_slab_scale_power: int,
    nfp_threads: int,
    repair_threads: int,
    slab_batch_size: int,
    temperature_fraction: float,
    cooling: float,
    destroy_profile: Literal[
        "standard",
        "dense_compact",
        "dense",
        "extreme_compact",
        "extreme",
    ],
    min_destroy: int,
    max_destroy: int,
    initial_portfolio: Literal["single", "diverse"],
    update_interval: int,
    smoothing: float,
    operator_reaction: float,
) -> list[tuple[str, SolverParams]]:
    base = SolverParams(
        alns_timelimit=alns_timelimit,
        seed=seed,
        nfp_slab_scale_power=nfp_slab_scale_power,
        nfp_threads=nfp_threads,
        repair_threads=repair_threads,
        slab_batch_size=slab_batch_size,
        temperature_fraction=temperature_fraction,
        cooling=cooling,
        destroy_profile=destroy_profile,
        min_destroy=min_destroy,
        max_destroy=max_destroy,
        initial_portfolio=initial_portfolio,
        update_interval=update_interval,
        smoothing=smoothing,
        operator_reaction=operator_reaction,
    )
    if preset == "default":
        return [("default", base)]
    if preset == "smoke":
        return [
            (
                "greedy",
                replace(
                    base,
                    max_alns_iterations=0,
                    phi_num=2,
                    event_mode=EntryEventMode.EXITS_ONLY,
                ),
            ),
            (
                "alns_smoke",
                replace(
                    base,
                    alns_timelimit=min(1.0, base.alns_timelimit),
                    phi_num=2,
                    event_mode=EntryEventMode.EXPANDED,
                ),
            ),
        ]
    raise ValueError(f"unknown preset: {preset}")


def _problem_files(prob_dir: Path, problem_names: str, max_problems: int) -> list[Path]:
    if problem_names.strip():
        paths = [prob_dir / name.strip() for name in problem_names.split(",") if name.strip()]
    else:
        paths = sorted(prob_dir.glob("*.json"), key=lambda path: _natural_key(path.name))
        paths = paths[: max(1, max_problems)]

    missing = [path for path in paths if not path.exists()]
    if missing:
        raise FileNotFoundError(f"problem files not found: {missing}")
    return paths


def _nfp_slab_scale_powers(
    nfp_slab_scale_power: int,
    nfp_slab_scale_powers: list[int] | None,
) -> tuple[int, ...]:
    values = nfp_slab_scale_powers or [nfp_slab_scale_power]
    normalized = tuple(dict.fromkeys(max(0, int(value)) for value in values))
    return normalized or (max(0, int(nfp_slab_scale_power)),)


def _load_config_grid(path: Path, base: SolverParams) -> list[tuple[str, SolverParams]]:
    with path.open(encoding="utf-8") as file:
        payload = json.load(file)
    if not isinstance(payload, dict) or not payload:
        raise ValueError("config grid must be a non-empty JSON object")

    allowed = {field.name for field in fields(SolverParams)}
    configs: list[tuple[str, SolverParams]] = []
    for name, raw_overrides in payload.items():
        if not isinstance(name, str) or not name:
            raise ValueError("config grid names must be non-empty strings")
        if not isinstance(raw_overrides, dict):
            raise ValueError(f"config grid entry {name!r} must be an object")
        unknown = sorted(set(raw_overrides) - allowed)
        if unknown:
            raise ValueError(f"unknown SolverParams fields for {name!r}: {unknown}")
        configs.append((name, replace(base, **raw_overrides)))
    return configs


def _expand_nfp_slab_scale_configs(
    configs: list[tuple[str, SolverParams]],
    n_values: tuple[int, ...],
) -> list[tuple[str, SolverParams]]:
    if not n_values:
        return configs
    if len(n_values) == 1:
        single_n = n_values[0]
        single_configs: list[tuple[str, SolverParams]] = []
        for name, params in configs:
            single_configs.append((name, replace(params, nfp_slab_scale_power=single_n)))
        return single_configs

    expanded: list[tuple[str, SolverParams]] = []
    for name, params in configs:
        for n in n_values:
            expanded.append((f"{name}_n{n}", replace(params, nfp_slab_scale_power=n)))
    return expanded


def _natural_key(text: str) -> tuple[Any, ...]:
    return tuple(int(part) if part.isdigit() else part for part in re.split(r"(\d+)", text))


if __name__ == "__main__":
    main()
