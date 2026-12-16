from __future__ import annotations

from dataclasses import asdict, dataclass

type StatValue = float | int | str | tuple[str, ...] | tuple[float, ...] | tuple[int, ...]


@dataclass(slots=True)
class SolverStats:
    """Diagnostics returned by native preprocessing and search."""

    initial_seconds: float = 0.0
    initial_solutions: int = 0
    initial_operator: str = ""
    alns_seconds: float = 0.0
    destroy_seconds: float = 0.0
    repair_seconds: float = 0.0
    slab_creation_seconds: float = 0.0
    phi_seconds: float = 0.0
    nfp_seconds: float = 0.0
    iterations: int = 0
    accepted: int = 0
    accepted_worse: int = 0
    improved: int = 0
    masks_built: int = 0
    masks_updated: int = 0
    relation_words: int = 0
    nfp_plane_words_loaded: int = 0
    mask_words_added: int = 0
    mask_words_subtracted: int = 0
    free_word_requests: int = 0
    free_word_hits: int = 0
    free_word_derivations: int = 0
    cursor_domain_cells: int = 0
    cursor_words_visited: int = 0
    cursor_positions_emitted: int = 0
    cycle_candidates_tested: int = 0
    crane_cache_requests: int = 0
    crane_cache_builds: int = 0
    reachability_nfp_lookups: int = 0
    cycle_nfp_lookups: int = 0
    cycle_fast_path_queries: int = 0
    cycle_fallback_queries: int = 0
    cycle_rejects: int = 0
    nfp_tables_built: int = 0
    feasibility_seconds: float = 0.0
    alns_start_objective: float = 0.0
    alns_best_objective: float = 0.0
    alns_total_improvement: float = 0.0
    alns_seconds_per_iteration: float = 0.0
    alns_improvement_per_iteration: float = 0.0
    alns_initial_temperature: float = 0.0
    alns_final_temperature: float = 0.0
    alns_budget_seconds: float = 0.0
    bounding_box_scores_computed: int = 0
    destroy_operator_names: tuple[str, ...] = ()
    destroy_operator_repair_seconds: tuple[float, ...] = ()
    destroy_operator_iterations: tuple[int, ...] = ()
    destroy_operator_rewards: tuple[float, ...] = ()
    destroy_operator_final_weights: tuple[float, ...] = ()
    destroy_operator_removal_counts: tuple[int, ...] = ()
    repair_operator_names: tuple[str, ...] = ()
    repair_operator_seconds: tuple[float, ...] = ()
    repair_operator_iterations: tuple[int, ...] = ()
    repair_operator_rewards: tuple[float, ...] = ()
    repair_operator_improvements: tuple[int, ...] = ()
    repair_operator_final_weights: tuple[float, ...] = ()
    candidates_generated: int = 0
    forced_placements: int = 0
    feasibility_fallbacks: int = 0
    candidate_tasks: int = 0
    candidate_tasks_started: int = 0
    candidate_tasks_skipped: int = 0
    temporal_dense_schedules: int = 0
    temporal_sparse_fallback_schedules: int = 0
    temporal_wide_horizon_fallback_schedules: int = 0
    schedule_compression_seconds: float = 0.0
    schedule_compression_objective_reduction: float = 0.0
    schedule_compression_calls: int = 0

    def as_dict(self) -> dict[str, StatValue]:
        return asdict(self)
