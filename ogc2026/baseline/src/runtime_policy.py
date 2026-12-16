from __future__ import annotations

from dataclasses import dataclass, replace
from typing import Any, Literal

from src.core.config import EntryEventMode, ScheduleCompressionMode, SolverParams

type ProblemProfile = Literal[
    "default",
    "geometry",
    "large",
    "large_preference",
    "multi_bay",
    "multi_bay_blocker",
]


@dataclass(frozen=True, slots=True)
class _ProblemFeatures:
    block_count: int
    bay_count: int
    mean_orientations: float
    schedule_density: float
    mean_slack: float
    preference_penalty_weight: float


def _extract_problem_features(problem_data: dict[str, Any]) -> _ProblemFeatures:
    blocks = problem_data["blocks"]
    bays = problem_data["bays"]
    block_count = len(blocks)
    bay_count = len(bays)
    mean_orientations = (
        sum(len(block["shape"]) for block in blocks) / block_count if blocks else 0.0
    )
    if blocks and bays:
        durations = [max(1, int(block["processing_time"])) for block in blocks]
        horizon = max(int(block["due_date"]) for block in blocks) - min(
            int(block["release_time"]) for block in blocks
        )
        schedule_density = sum(durations) / (bay_count * max(1, horizon))
        mean_slack = (
            sum(
                int(block["due_date"]) - int(block["release_time"]) - duration
                for block, duration in zip(blocks, durations, strict=True)
            )
            / block_count
        )
    else:
        schedule_density = 0.0
        mean_slack = 0.0
    return _ProblemFeatures(
        block_count=block_count,
        bay_count=bay_count,
        mean_orientations=mean_orientations,
        schedule_density=schedule_density,
        mean_slack=mean_slack,
        preference_penalty_weight=float(problem_data.get("weights", {}).get("w3", 0.0)),
    )


def _classify_problem(features: _ProblemFeatures) -> ProblemProfile:
    """Classify tuned solver behavior from coarse instance features."""

    if features.mean_orientations >= 9.0:
        return "geometry"
    if features.block_count >= 240:
        if features.mean_orientations >= 7.5 and features.preference_penalty_weight >= 500.0:
            return "large_preference"
        return "large"
    if features.bay_count >= 3:
        if features.block_count <= 150 or features.schedule_density < 8.0:
            return "multi_bay_blocker"
        return "multi_bay"
    return "default"


def solver_params(problem_data: dict[str, Any], timelimit: float) -> SolverParams:
    """Select the tuned ALNS policy without relying on a problem name."""

    defaults = SolverParams()
    alns_timelimit = max(0.1, float(timelimit))
    features = _extract_problem_features(problem_data)
    profile = _classify_problem(features)
    is_geometry_profile = profile == "geometry"
    is_multi_bay_profile = profile in ("multi_bay", "multi_bay_blocker")
    is_multi_bay_blocker_profile = profile == "multi_bay_blocker"
    has_extreme_schedule_density = features.block_count >= 240 and features.schedule_density >= 13.0
    has_dense_schedule = features.schedule_density > 8.5 or features.mean_slack > 3.0

    # Thresholds and branch order are frozen tuning policy, not general problem taxonomy.
    destroy_profile = defaults.destroy_profile
    update_interval = defaults.update_interval
    if has_extreme_schedule_density:
        destroy_profile = "extreme_compact" if alns_timelimit < 450.0 else "extreme"
    elif has_dense_schedule:
        destroy_profile = "dense_compact" if alns_timelimit < 120.0 else "dense"
        if alns_timelimit >= 120.0:
            update_interval = 50

    return replace(
        defaults,
        alns_timelimit=alns_timelimit,
        destroy_profile=destroy_profile,
        schedule_compression=(
            ScheduleCompressionMode.STRICT_BESTS_AND_FINAL
            if profile == "large"
            else ScheduleCompressionMode.FINAL_ONLY
        ),
        ranked_zero_wait_repair_order=is_geometry_profile,
        include_long_full_bbox_repair=is_multi_bay_profile,
        include_global_preference_destroy=is_multi_bay_blocker_profile,
        include_target_bay_blocker_destroy=is_multi_bay_blocker_profile,
        event_mode=(EntryEventMode.SPARSIFYING if is_geometry_profile else defaults.event_mode),
        repair_noise_weight=10.0,
        repair_reaction=0.1 if is_multi_bay_profile else None,
        cooling=0.01 if is_geometry_profile else defaults.cooling,
        update_interval=update_interval,
    )
