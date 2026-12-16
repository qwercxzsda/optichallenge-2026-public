from __future__ import annotations

from dataclasses import dataclass
from enum import IntEnum, StrEnum
from typing import Literal


class EntryEventMode(IntEnum):
    """Candidate entry-time boundaries retained by block insertion."""

    EXITS_ONLY = 0
    EXPANDED = 1
    SPARSIFYING = 2


class ScheduleCompressionMode(StrEnum):
    """Points at which relation-preserving schedule compression runs."""

    DISABLED = "disabled"
    FINAL_ONLY = "final_only"
    STRICT_BESTS_AND_FINAL = "strict_bests_and_final"


@dataclass(frozen=True, slots=True)
class SolverParams:
    """Configuration shared by every solver phase."""

    alns_timelimit: float = 90.0
    seed: int = 2026
    max_alns_iterations: int | None = None
    min_destroy: int = 12
    max_destroy: int = 20
    # README phi: maximum feasible positions retained for one bay/orientation task.
    phi_num: int = 3
    event_mode: EntryEventMode = EntryEventMode.EXPANDED
    # README kappa position order: 0 is diagonal; 1 is row-major.
    kappa_mode: Literal[0, 1] = 0
    nfp_slab_scale_power: int = 3
    nfp_threads: int = 4
    repair_threads: int = 4
    slab_batch_size: int = 8192
    initial_portfolio: Literal["single", "diverse"] = "diverse"
    schedule_compression: ScheduleCompressionMode = ScheduleCompressionMode.DISABLED
    ranked_zero_wait_repair_order: bool = False
    include_long_full_bbox_repair: bool = False
    include_global_preference_destroy: bool = False
    include_target_bay_blocker_destroy: bool = False
    destroy_profile: Literal[
        "standard",
        "dense_compact",
        "dense",
        "extreme_compact",
        "extreme",
    ] = "standard"
    objective_weight: float = 1.0
    slack_weight: float = 0.01
    compactness_weight: float = 0.001
    bbox_growth_scale: float = 200.0
    block_area_scale: float = 160.0
    repair_noise_weight: float = 0.0
    temperature_fraction: float = 0.01
    cooling: float = 0.001
    update_interval: int = 20
    smoothing: float = 0.12
    # Reaction factor for destroy-operator weights.
    operator_reaction: float = 0.25
    # None makes repair adaptation inherit operator_reaction.
    repair_reaction: float | None = None
    reward_best: float = 8.0
    reward_improving: float = 3.0
    reward_equal: float = 0.25
    reward_worse: float = 0.1
