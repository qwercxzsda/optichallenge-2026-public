#include "search/insertion/block_inserter.hpp"

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "core/solver_params.hpp"
#include "geometry/packed_nfp.hpp"
#include "search/collision/mask.hpp"
#include "search/collision/temporal.hpp"
#include "search/crane_order.hpp"
#include "search/insertion/block_order.hpp"
#include "search/insertion/candidate_order.hpp"
#include "search/insertion/forced_placement.hpp"
#include "search/insertion/position_cursor/diagonal.hpp"
#include "search/insertion/position_cursor/row_major.hpp"
#include "search/objective.hpp"
#include "search/operators/search_operator.hpp"
#include "search/random.hpp"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <memory>
#include <omp.h>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ogc {
namespace {

struct PlacementCandidate {
    Placement placement;
    CandidateScoreComponents score_components;
};

struct CandidateTask {
    std::int32_t bay_id;
    std::int32_t orientation_index;
    Domain domain;
};

struct CandidateTaskResult {
    std::vector<PlacementCandidate> candidates;
    std::exception_ptr exception;
};

struct CandidateBatchResult {
    std::vector<CandidateTaskResult> task_results;
    std::size_t earliest_zero_wait_task_index;
};

class CandidateWorkspace final {
  public:
    CandidateWorkspace() : mask_(stats_) {}

    // CollisionMask retains a reference to stats_, so this workspace must keep a stable address.
    CandidateWorkspace(const CandidateWorkspace&) = delete;
    CandidateWorkspace& operator=(const CandidateWorkspace&) = delete;
    CandidateWorkspace(CandidateWorkspace&&) = delete;
    CandidateWorkspace& operator=(CandidateWorkspace&&) = delete;

    [[nodiscard]] SolverStats& local_stats() noexcept {
        return stats_;
    }

    [[nodiscard]] CollisionMask& collision_mask() noexcept {
        return mask_;
    }

    void flush_counters_into(SolverStats& total);

  private:
    SolverStats stats_;
    CollisionMask mask_;
};

[[nodiscard]] std::size_t capped_count(std::size_t total, std::int32_t limit) {
    return limit < 0 ? total : std::min(total, static_cast<std::size_t>(limit));
}

void record_earlier_zero_wait_task(
    std::atomic<std::size_t>& earliest_task_index, std::size_t task_index
) {
    auto observed = earliest_task_index.load(std::memory_order_relaxed);
    while (task_index < observed &&
           !earliest_task_index.compare_exchange_weak(
               observed, task_index, std::memory_order_relaxed, std::memory_order_relaxed
           )) {
    }
}

void CandidateWorkspace::flush_counters_into(SolverStats& total) {
    total.add_candidate_counters(stats_);
    stats_ = SolverStats{};
}

} // namespace

class BlockInserter::Impl {
  public:
    Impl(
        const Problem& problem, const SolverParams& params, SolverStats& stats,
        const NfpCache& nfp_cache, Random& random, std::int32_t candidate_threads
    )
        : problem_(problem), params_(params), stats_(stats), nfp_cache_(nfp_cache), random_(random),
          candidate_thread_count_(candidate_threads), temporal_schedule_builder_(stats) {
        assert(candidate_thread_count_ > 0);
        candidate_workspaces_.reserve(static_cast<std::size_t>(candidate_thread_count_));
        for (std::int32_t thread = 0; thread < candidate_thread_count_; ++thread) {
            candidate_workspaces_.push_back(std::make_unique<CandidateWorkspace>());
        }
    }

    [[nodiscard]] std::vector<Placement> insert_blocks(
        const std::vector<Placement>& existing_placements, std::vector<std::int32_t> block_ids,
        const SearchOperator& search_operator
    ) {
        auto placements = existing_placements;
        placements.reserve(existing_placements.size() + block_ids.size());
        std::vector<std::vector<Placement>> placements_by_bay(problem_.bays.size());
        for (auto& bay_placements : placements_by_bay) {
            bay_placements.reserve(existing_placements.size() + block_ids.size());
        }
        for (const auto& placement : placements) {
            placements_by_bay[static_cast<std::size_t>(placement.bay_id)].push_back(placement);
        }
        auto current_bay_workloads = bay_workloads(problem_, placements);
        block_ids =
            ordered_block_ids(problem_, std::move(block_ids), search_operator.block_order, random_);
        apply_ranked_window_order(
            block_ids, search_operator.block_order_window_size,
            search_operator.block_order_rank_decay, random_
        );
        auto use_fallback_for_remaining_blocks = false;
        for (const auto block_id : block_ids) {
            Placement chosen;
            if (!use_fallback_for_remaining_blocks) {
                try {
                    chosen = select_best_candidate(
                        placements_by_bay, current_bay_workloads, block_id, search_operator
                    );
                } catch (...) {
                    use_fallback_for_remaining_blocks = true;
                }
            }
            if (use_fallback_for_remaining_blocks) {
                chosen = force_empty_bay_placement(problem_, stats_, placements_by_bay, block_id);
            }
            placements.push_back(chosen);
            placements_by_bay[static_cast<std::size_t>(chosen.bay_id)].push_back(chosen);
            current_bay_workloads[static_cast<std::size_t>(chosen.bay_id)] +=
                problem_.blocks[static_cast<std::size_t>(chosen.block_id)].workload;
        }
        return placements;
    }

  private:
    [[nodiscard]] Placement select_best_candidate(
        const std::vector<std::vector<Placement>>& placements_by_bay,
        const std::vector<double>& current_bay_workloads, std::int32_t block_id,
        const SearchOperator& search_operator
    ) {
        const auto start = Clock::now();
        auto candidates = generate_block_candidates(
            placements_by_bay, current_bay_workloads, block_id, search_operator
        );
        auto best_candidate = candidates.cbegin();
        auto best_score =
            candidate_selection_score(best_candidate->score_components, search_operator);
        for (auto candidate = std::next(best_candidate); candidate != candidates.cend();
             ++candidate) {
            const auto score =
                candidate_selection_score(candidate->score_components, search_operator);
            if (score < best_score) {
                best_candidate = candidate;
                best_score = score;
            }
        }
        const auto best = best_candidate->placement;
        stats_.phi_seconds += elapsed_seconds(start);
        return best;
    }

    [[nodiscard]] double candidate_selection_score(
        const CandidateScoreComponents& components, const SearchOperator& search_operator
    ) {
        auto score = candidate_score(problem_, components, search_operator);
        if (search_operator.candidate_noise_weight <= 0.0) {
            return score;
        }
        // Selection runs after the ordered task merge, so this shared draw is
        // scheduling-independent.
        score += search_operator.candidate_noise_weight * random_.unit();
        return score;
    }

    [[nodiscard]] std::vector<CandidateTask> build_candidate_tasks(
        const Block& block, const std::vector<double>& current_bay_workloads,
        double current_unfloored_imbalance, const SearchOperator& search_operator
    ) const {
        const auto bay_order = ordered_bay_ids(
            problem_, block, current_bay_workloads, current_unfloored_imbalance, search_operator
        );
        const auto orientation_order =
            ordered_orientation_indices(problem_, block, search_operator);
        const auto restricted_bays = capped_count(bay_order.size(), search_operator.bay_limit);
        const auto restricted_orientations =
            capped_count(orientation_order.size(), search_operator.orientation_limit);

        const auto preferred_task_capacity = restricted_bays * restricted_orientations;
        const auto total_task_capacity = bay_order.size() * orientation_order.size();
        std::vector<CandidateTask> preferred_tasks;
        std::vector<CandidateTask> fallback_tasks;
        preferred_tasks.reserve(preferred_task_capacity);
        fallback_tasks.reserve(total_task_capacity - preferred_task_capacity);
        for (std::size_t bay_rank = 0; bay_rank < bay_order.size(); ++bay_rank) {
            const auto bay_id = bay_order[bay_rank];
            for (std::size_t orientation_rank = 0; orientation_rank < orientation_order.size();
                 ++orientation_rank) {
                const auto orientation_index = orientation_order[orientation_rank];
                const auto global_orientation_id =
                    block.global_orientation_ids[static_cast<std::size_t>(orientation_index)];
                const auto domain = orientation_domain(
                    problem_.bays[static_cast<std::size_t>(bay_id)],
                    problem_.orientations[static_cast<std::size_t>(global_orientation_id)]
                );
                if (domain.empty()) {
                    continue;
                }
                auto& destination =
                    bay_rank < restricted_bays && orientation_rank < restricted_orientations
                        ? preferred_tasks
                        : fallback_tasks;
                destination.push_back({bay_id, orientation_index, domain});
            }
        }

        // Limits are soft: search the preferred rank window whenever it contains any fitting
        // orientation, and widen to all remaining pairs only when that window is geometrically
        // empty.
        auto tasks =
            preferred_tasks.empty() ? std::move(fallback_tasks) : std::move(preferred_tasks);
        if (tasks.empty()) {
            throw std::logic_error(
                "candidate search has no bay/orientation with a non-empty containment domain"
            );
        }
        return tasks;
    }

    [[nodiscard]] std::vector<TemporalCollisionSchedule> build_candidate_schedules(
        const Block& block, const std::vector<std::vector<Placement>>& placements_by_bay,
        const std::vector<CandidateTask>& tasks
    ) {
        std::vector<TemporalCollisionSchedule> schedules_by_bay(problem_.bays.size());
        std::vector<bool> has_schedule(problem_.bays.size(), false);
        for (const auto& task : tasks) {
            const auto bay_index = static_cast<std::size_t>(task.bay_id);
            if (!has_schedule[bay_index]) {
                const auto& bay_placements = placements_by_bay[bay_index];
                schedules_by_bay[bay_index] =
                    temporal_schedule_builder_.build(block, bay_placements, params_.event_mode);
                has_schedule[bay_index] = true;
            }
        }
        return schedules_by_bay;
    }

    [[nodiscard]] CandidateBatchResult execute_candidate_tasks(
        const std::vector<std::vector<Placement>>& placements_by_bay,
        const std::vector<double>& current_bay_workloads, std::int32_t block_id,
        double current_unfloored_imbalance, const SearchOperator& search_operator,
        const std::vector<CandidateTask>& tasks,
        const std::vector<TemporalCollisionSchedule>& schedules_by_bay
    ) {
        assert(!tasks.empty());
        stats_.candidate_tasks += static_cast<std::int64_t>(tasks.size());
        // This stores the earliest ranked task that found a release-time placement.  Later tasks
        // cannot beat that zero-wait result and may stop without affecting deterministic merging.
        std::atomic<std::size_t> earliest_zero_wait_task_index(tasks.size());
        std::vector<CandidateTaskResult> task_results(tasks.size());
        const auto task_count = static_cast<std::int64_t>(tasks.size());
        const auto release_time = problem_.blocks[static_cast<std::size_t>(block_id)].release_time;

#pragma omp parallel for num_threads(candidate_thread_count_)                                      \
    schedule(dynamic, 1) if (candidate_thread_count_ > 1)
        for (std::int64_t raw_task_index = 0; raw_task_index < task_count; ++raw_task_index) {
            const auto task_index = static_cast<std::size_t>(raw_task_index);
            auto& workspace =
                *candidate_workspaces_[static_cast<std::size_t>(omp_get_thread_num())];
            auto& local_stats = workspace.local_stats();
            auto& task_result = task_results[task_index];
            if (search_operator.stop_on_zero_wait &&
                task_index > earliest_zero_wait_task_index.load(std::memory_order_relaxed)) {
                ++local_stats.candidate_tasks_skipped;
                continue;
            }
            ++local_stats.candidate_tasks_started;
            const auto& task = tasks[task_index];
            try {
                const auto& collision_schedule =
                    schedules_by_bay[static_cast<std::size_t>(task.bay_id)];
                const auto& placements = placements_by_bay[static_cast<std::size_t>(task.bay_id)];
                task_result.candidates = generate_orientation_candidates(
                    placements, current_bay_workloads, block_id, task, current_unfloored_imbalance,
                    collision_schedule, search_operator, workspace.collision_mask(), local_stats
                );
                if (search_operator.stop_on_zero_wait && !task_result.candidates.empty() &&
                    task_result.candidates.front().placement.entry == release_time) {
                    record_earlier_zero_wait_task(earliest_zero_wait_task_index, task_index);
                }
            } catch (...) {
                task_result.exception = std::current_exception();
            }
        }

        for (auto& workspace : candidate_workspaces_) {
            // No clocks are sampled inside candidate workspaces. Reduce structural counters only;
            // `phi_seconds` measures the complete candidate search and serial scoring step.
            workspace->flush_counters_into(stats_);
        }
        return {
            std::move(task_results), earliest_zero_wait_task_index.load(std::memory_order_relaxed)
        };
    }

    [[nodiscard]] std::vector<PlacementCandidate> merge_candidate_results(
        const std::vector<CandidateTask>& tasks, CandidateBatchResult batch
    ) const {
        for (const auto& task_result : batch.task_results) {
            if (task_result.exception) {
                std::rethrow_exception(task_result.exception);
            }
        }

        const auto merge_count = std::min(tasks.size(), batch.earliest_zero_wait_task_index + 1U);
        auto merged_candidate_count = std::size_t{0};
        for (std::size_t task_index = 0; task_index < merge_count; ++task_index) {
            const auto& candidates = batch.task_results[task_index].candidates;
            if (candidates.empty()) {
                const auto& task = tasks[task_index];
                throw std::logic_error(
                    "viable bay/orientation task (" + std::to_string(task.bay_id) + ", " +
                    std::to_string(task.orientation_index) + ") produced no candidate"
                );
            }
            merged_candidate_count += candidates.size();
        }

        std::vector<PlacementCandidate> result;
        result.reserve(merged_candidate_count);
        for (std::size_t task_index = 0; task_index < merge_count; ++task_index) {
            auto& candidates = batch.task_results[task_index].candidates;
            result.insert(
                result.end(), std::make_move_iterator(candidates.begin()),
                std::make_move_iterator(candidates.end())
            );
        }
        return result;
    }

    [[nodiscard]] std::vector<PlacementCandidate> generate_block_candidates(
        const std::vector<std::vector<Placement>>& placements_by_bay,
        const std::vector<double>& current_bay_workloads, std::int32_t block_id,
        const SearchOperator& search_operator
    ) {
        const auto& block = problem_.blocks[static_cast<std::size_t>(block_id)];
        const auto current_unfloored_imbalance =
            unfloored_workload_imbalance(problem_, current_bay_workloads);
        const auto tasks = build_candidate_tasks(
            block, current_bay_workloads, current_unfloored_imbalance, search_operator
        );
        const auto schedules_by_bay = build_candidate_schedules(block, placements_by_bay, tasks);
        auto batch = execute_candidate_tasks(
            placements_by_bay, current_bay_workloads, block_id, current_unfloored_imbalance,
            search_operator, tasks, schedules_by_bay
        );
        auto result = merge_candidate_results(tasks, std::move(batch));
        stats_.candidates_generated += static_cast<std::int64_t>(result.size());
        return result;
    }

    [[nodiscard]] std::vector<PlacementCandidate> generate_orientation_candidates(
        const std::vector<Placement>& placements, const std::vector<double>& current_bay_workloads,
        std::int32_t block_id, const CandidateTask& task, double current_unfloored_imbalance,
        const TemporalCollisionSchedule& collision_schedule, const SearchOperator& search_operator,
        CollisionMask& mask, SolverStats& local_stats
    ) {
        assert(collision_schedule.size() > 0);
        mask.build(
            task.domain, nfp_cache_, placements, block_id, task.orientation_index,
            collision_schedule[0]
        );
        ++local_stats.masks_built;

        // Event times are ascending, allowing the collision mask to update rather than rebuild.
        // Only the earliest event that yields feasible positions contributes candidates.
        const auto include_bbox_components = search_operator.requires_bounding_box_scores();
        // Reserve the configured per-task candidate cap once for the temporal scan.
        std::vector<PlacementCandidate> candidates;
        candidates.reserve(static_cast<std::size_t>(params_.phi_num));
        for (std::size_t event_index = 0; event_index < collision_schedule.size(); ++event_index) {
            const auto event = collision_schedule[event_index];
            if (event_index != 0) {
                mask.update(event);
                ++local_stats.masks_updated;
            }
            std::optional<CraneOrderCache> crane_cache;
            const auto visit = [&](std::int32_t x, std::int32_t y) {
                Placement candidate{
                    block_id, task.bay_id, task.orientation_index, x, y, event.entry, event.exit,
                };
                ++local_stats.cycle_candidates_tested;
                ++local_stats.crane_cache_requests;
                if (!crane_cache) {
                    crane_cache.emplace(
                        CraneOrderCache{
                            build_event_reachability(
                                problem_, nfp_cache_, placements, task.bay_id, event.entry,
                                CraneEvent::entry, local_stats
                            ),
                            build_event_reachability(
                                problem_, nfp_cache_, placements, task.bay_id, event.exit,
                                CraneEvent::exit, local_stats
                            ),
                        }
                    );
                    ++local_stats.crane_cache_builds;
                }
                const auto& cache = *crane_cache;
                const auto candidate_bbox = placement_bbox(problem_, candidate);
                const auto preserves_order =
                    candidate_preserves_event_order(
                        nfp_cache_, cache.entry, candidate, candidate_bbox, local_stats
                    ) &&
                    candidate_preserves_event_order(
                        nfp_cache_, cache.exit, candidate, candidate_bbox, local_stats
                    );
                if (!preserves_order) {
                    return false;
                }
                candidates.push_back(
                    {candidate, candidate_score_components(
                                    problem_, candidate, current_bay_workloads,
                                    current_unfloored_imbalance, placements, include_bbox_components
                                )}
                );
                if (include_bbox_components) {
                    ++local_stats.bounding_box_scores_computed;
                }
                return static_cast<std::int32_t>(candidates.size()) >= params_.phi_num;
            };
            visit_free_positions(mask, local_stats, visit);
            if (!candidates.empty()) {
                return candidates;
            }
        }
        return {};
    }

    template <typename Cursor, typename Visitor>
    void visit_free_positions_with_cursor(
        const CollisionMask& mask, SolverStats& local_stats, Visitor& visitor
    ) {
        Cursor cursor(mask);
        std::int32_t x = 0;
        std::int32_t y = 0;
        while (cursor.next(x, y)) {
            ++local_stats.cursor_positions_emitted;
            if (visitor(x, y)) {
                return;
            }
        }
    }

    template <typename Visitor>
    void
    visit_free_positions(const CollisionMask& mask, SolverStats& local_stats, Visitor& visitor) {
#if OGC2026_ENABLE_HOT_DIAGNOSTICS
        const auto& domain = mask.domain();
        local_stats.cursor_domain_cells +=
            static_cast<std::int64_t>(domain.width()) * static_cast<std::int64_t>(domain.height());
#endif
        switch (params_.kappa_mode) {
        case 0:
            visit_free_positions_with_cursor<DiagonalFreePositionCursor>(
                mask, local_stats, visitor
            );
            return;
        case 1:
            visit_free_positions_with_cursor<RowMajorFreePositionCursor>(
                mask, local_stats, visitor
            );
            return;
        default:
            return;
        }
    }

    const Problem& problem_;
    const SolverParams& params_;
    SolverStats& stats_;
    const NfpCache& nfp_cache_;
    Random& random_;
    std::int32_t candidate_thread_count_;
    TemporalCollisionScheduleBuilder temporal_schedule_builder_;
    std::vector<std::unique_ptr<CandidateWorkspace>> candidate_workspaces_;
};

BlockInserter::BlockInserter(
    const Problem& problem, const SolverParams& params, SolverStats& stats,
    const NfpCache& nfp_cache, Random& random, std::int32_t candidate_threads
)
    : impl_(std::make_unique<Impl>(problem, params, stats, nfp_cache, random, candidate_threads)) {}

BlockInserter::~BlockInserter() = default;

std::vector<Placement> BlockInserter::insert_blocks(
    const std::vector<Placement>& existing_placements, std::vector<std::int32_t> block_ids,
    const SearchOperator& search_operator
) {
    return impl_->insert_blocks(existing_placements, std::move(block_ids), search_operator);
}

} // namespace ogc
