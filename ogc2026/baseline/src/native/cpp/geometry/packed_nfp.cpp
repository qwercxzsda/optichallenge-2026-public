#include "geometry/packed_nfp.hpp"

#include "core/column_major_array.hpp"
#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "geometry/constants.hpp"
#include "geometry/slab.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace ogc {
namespace {

[[nodiscard]] std::int32_t padded_open_lower_bound(double boundary) noexcept {
    return static_cast<std::int32_t>(std::floor(boundary - GEOMETRY_EPS)) + 1;
}

[[nodiscard]] std::int32_t padded_open_upper_bound(double boundary) noexcept {
    return static_cast<std::int32_t>(std::ceil(boundary + GEOMETRY_EPS)) - 1;
}

struct NfpBuildTask {
    std::int32_t first_global_orientation_id;
    std::int32_t second_global_orientation_id;
    std::size_t slot;
};

[[nodiscard]] constexpr std::uint8_t
group_relation(const SlabGeometryGroup& first, const SlabGeometryGroup& second) noexcept {
    return static_cast<std::uint8_t>(
        (first.max_layer_index >= second.min_layer_index ? NFP_FIRST_ABOVE : NFP_NONE) |
        (first.min_layer_index <= second.max_layer_index ? NFP_FIRST_BELOW : NFP_NONE)
    );
}

[[nodiscard]] std::uint64_t lower_bit_mask(std::size_t bit_count) noexcept {
    return bit_count == 64U ? ~std::uint64_t{0} : (std::uint64_t{1} << bit_count) - 1U;
}

#if !defined(OGC2026_NFP_SIMD_ROWS)
#if defined(__AVX512F__)
#define OGC2026_NFP_SIMD_ROWS 8
#elif defined(__AVX2__) || defined(__ARM_NEON) || defined(__ARM_NEON__)
#define OGC2026_NFP_SIMD_ROWS 4
#else
#define OGC2026_NFP_SIMD_ROWS 0
#endif
#endif

static_assert(
    OGC2026_NFP_SIMD_ROWS == 0 || OGC2026_NFP_SIMD_ROWS == 4 || OGC2026_NFP_SIMD_ROWS == 8
);

#if OGC2026_NFP_SIMD_ROWS > 0
inline constexpr std::int32_t NFP_SIMD_ROWS = OGC2026_NFP_SIMD_ROWS;

using EndpointVector =
    std::int32_t __attribute__((vector_size(OGC2026_NFP_SIMD_ROWS * sizeof(std::int32_t))));
using PackedWordVector =
    std::uint64_t __attribute__((vector_size(OGC2026_NFP_SIMD_ROWS * sizeof(std::uint64_t))));

template <typename Vector, typename Value> [[nodiscard]] Vector splat(Value value) noexcept {
    if constexpr (NFP_SIMD_ROWS == 4) {
        return Vector{value, value, value, value};
    } else {
        return Vector{value, value, value, value, value, value, value, value};
    }
}

[[nodiscard]] EndpointVector load_endpoints(const std::int32_t* values) noexcept {
    EndpointVector result;
    std::memcpy(&result, values, sizeof(result));
    return result;
}

void store_packed_words(std::uint64_t* values, PackedWordVector words) noexcept {
    std::memcpy(values, &words, sizeof(words));
}
#endif

/// Accumulate half-open x intervals by storing their furthest endpoint at each start cell.
/// A prefix maximum later converts those sparse endpoints into packed membership bits.
class RowIntervalAccumulator {
  public:
    RowIntervalAccumulator(std::int32_t width, std::int32_t height)
        : width_(width), height_(height) {
        for (auto& plane : endpoints_) {
            plane.assign(static_cast<std::size_t>(width), static_cast<std::size_t>(height), 0);
        }
    }

    template <std::uint8_t Relation>
    void add(std::int32_t dy_idx, std::int32_t dx_idx_start, std::int32_t dx_idx_stop) noexcept {
        static_assert(Relation != NFP_NONE && Relation <= NFP_SPATIAL);
        const auto row = static_cast<std::size_t>(dy_idx);
        const auto column = static_cast<std::size_t>(dx_idx_start);
        const auto endpoint = dx_idx_stop + 1;
        if constexpr ((Relation & NFP_FIRST_ABOVE) != 0U) {
            auto& value = endpoints_[NFP_FIRST_ABOVE_PLANE](column, row);
            value = std::max(value, endpoint);
        }
        if constexpr ((Relation & NFP_FIRST_BELOW) != 0U) {
            auto& value = endpoints_[NFP_FIRST_BELOW_PLANE](column, row);
            value = std::max(value, endpoint);
        }
    }

    void write_to(PackedNfpTable& table) const noexcept {
        assert(table.dx_count == width_ && table.dy_count == height_);
        for (std::size_t plane = 0; plane < NFP_PLANE_COUNT; ++plane) {
            auto first_row = std::int32_t{0};
#if OGC2026_NFP_SIMD_ROWS > 0
            for (; first_row + NFP_SIMD_ROWS <= height_; first_row += NFP_SIMD_ROWS) {
                auto reach = EndpointVector{};
                for (std::size_t word_column = 0; word_column < table.words_per_row();
                     ++word_column) {
                    const auto x_begin = static_cast<std::int32_t>(word_column * 64U);
                    const auto x_end = std::min(x_begin + 64, width_);
                    auto packed = PackedWordVector{};
                    for (auto x = x_begin; x < x_end; ++x) {
                        const auto candidate = load_endpoints(
                            endpoints_[plane].column_data(static_cast<std::size_t>(x)) + first_row
                        );
                        const auto farther = candidate > reach;
                        reach = (farther & candidate) | (~farther & reach);
                        const auto bits = splat<PackedWordVector>(
                            std::uint64_t{1} << static_cast<std::size_t>(x - x_begin)
                        );
                        packed |= __builtin_convertvector(
                                      reach > splat<EndpointVector>(x), PackedWordVector
                                  ) &
                                  bits;
                    }
                    store_packed_words(
                        table.planes[plane].column_data(word_column) + first_row, packed
                    );
                }
            }
#endif
            for (; first_row < height_; ++first_row) {
                auto reach = std::int32_t{0};
                for (std::size_t word_column = 0; word_column < table.words_per_row();
                     ++word_column) {
                    const auto x_begin = static_cast<std::int32_t>(word_column * 64U);
                    const auto x_end = std::min(x_begin + 64, width_);
                    auto packed = std::uint64_t{0};
                    for (auto x = x_begin; x < x_end; ++x) {
                        reach = std::max(
                            reach,
                            endpoints_[plane](
                                static_cast<std::size_t>(x), static_cast<std::size_t>(first_row)
                            )
                        );
                        packed |= static_cast<std::uint64_t>(reach > x)
                                  << static_cast<std::size_t>(x - x_begin);
                    }
                    table.planes[plane](word_column, static_cast<std::size_t>(first_row)) = packed;
                }
            }
        }
    }

  private:
    std::int32_t width_;
    std::int32_t height_;
    std::array<ColumnMajorArray2D<std::int32_t>, NFP_PLANE_COUNT> endpoints_;
};

template <std::uint8_t Relation>
void accumulate_slab_pair(
    RowIntervalAccumulator& intervals, const Domain& domain, const SlabLayer& first,
    const SlabLayer& second, std::int32_t scale
) {
    assert(scale > 0);
    assert(first.residue_offsets.size() == static_cast<std::size_t>(scale) + 1U);
    assert(second.residue_offsets.size() == static_cast<std::size_t>(scale) + 1U);
    const auto dx_count = domain.width();

    // Equal y residues are the only scaled scanlines whose difference is an integer translation.
    // Searching sorted runs avoids testing every displacement cell against every polygon segment.
    for (std::int32_t residue = 0; residue < scale; ++residue) {
        const auto first_begin =
            static_cast<std::size_t>(first.residue_offsets[static_cast<std::size_t>(residue)]);
        const auto first_end =
            static_cast<std::size_t>(first.residue_offsets[static_cast<std::size_t>(residue) + 1]);
        const auto second_begin_offset =
            static_cast<std::size_t>(second.residue_offsets[static_cast<std::size_t>(residue)]);
        const auto second_end_offset =
            static_cast<std::size_t>(second.residue_offsets[static_cast<std::size_t>(residue) + 1]);
        auto second_lo = second_begin_offset;
        auto second_hi = second_begin_offset;

        for (auto first_run = first_begin; first_run < first_end; ++first_run) {
            const auto ay = first.slab_row[first_run];
            const auto ax0 = first.x0[first_run];
            const auto ax1 = first.x1[first_run];
            const auto second_y_min = ay - domain.y_hi;
            const auto second_y_max = ay - domain.y_lo;
            // Both y bounds increase with ay, so each pointer only advances within a residue.
            while (second_lo < second_end_offset && second.slab_row[second_lo] < second_y_min) {
                ++second_lo;
            }
            second_hi = std::max(second_hi, second_lo);
            while (second_hi < second_end_offset && second.slab_row[second_hi] <= second_y_max) {
                ++second_hi;
            }
            for (auto second_idx = second_lo; second_idx < second_hi; ++second_idx) {
                // The sweep bounds guarantee dy is inside the domain.
                const auto dy = ay - second.slab_row[second_idx];
                const auto dy_idx = dy - domain.y_lo;
                const auto dx_start = ax0 - second.x1[second_idx];
                const auto dx_stop = ax1 - second.x0[second_idx];
                const auto dx_idx_start = std::max(
                    static_cast<std::int32_t>(std::ceil(dx_start - GEOMETRY_EPS)) - domain.x_lo, 0
                );
                const auto dx_idx_stop = std::min(
                    static_cast<std::int32_t>(std::floor(dx_stop + GEOMETRY_EPS)) - domain.x_lo,
                    dx_count - 1
                );
                if (dx_idx_start > dx_idx_stop) {
                    continue;
                }
                intervals.add<Relation>(dy_idx, dx_idx_start, dx_idx_stop);
            }
        }
    }
}

void accumulate_slab_pair(
    RowIntervalAccumulator& intervals, const Domain& domain, const SlabLayer& first,
    const SlabLayer& second, std::int32_t scale, std::uint8_t relation
) {
    switch (relation) {
    case NFP_FIRST_ABOVE:
        accumulate_slab_pair<NFP_FIRST_ABOVE>(intervals, domain, first, second, scale);
        return;
    case NFP_FIRST_BELOW:
        accumulate_slab_pair<NFP_FIRST_BELOW>(intervals, domain, first, second, scale);
        return;
    case NFP_SPATIAL:
        accumulate_slab_pair<NFP_SPATIAL>(intervals, domain, first, second, scale);
        return;
    default:
        assert(false);
        return;
    }
}

} // namespace

NfpCache::NfpCache(const Problem& problem, SolverStats& stats, std::int32_t thread_count)
    : problem_(problem), table_slots_(table_slot_count(problem.orientations.size())) {
    const auto start = Clock::now();
    std::vector<NfpBuildTask> tasks;
    tasks.reserve(table_slots_.size());
    for (std::size_t first_block = 0; first_block < problem_.blocks.size(); ++first_block) {
        const auto& first_global_orientation_ids =
            problem_.blocks[first_block].global_orientation_ids;
        for (std::size_t second_block = first_block + 1; second_block < problem_.blocks.size();
             ++second_block) {
            const auto& second_global_orientation_ids =
                problem_.blocks[second_block].global_orientation_ids;
            for (const auto first_global_orientation_id : first_global_orientation_ids) {
                for (const auto second_global_orientation_id : second_global_orientation_ids) {
                    tasks.push_back({
                        first_global_orientation_id,
                        second_global_orientation_id,
                        table_slot_index(first_global_orientation_id, second_global_orientation_id),
                    });
                }
            }
        }
    }

    auto built_storage_bytes = std::uint64_t{0};
    if (!tasks.empty()) {
        std::atomic<bool> build_failed{false};
        std::exception_ptr build_exception;
        std::mutex exception_mutex;
        [[maybe_unused]] const auto worker_count = std::min<std::int32_t>(
            std::clamp<std::int32_t>(thread_count, 1, 4),
            static_cast<std::int32_t>(std::min<std::size_t>(tasks.size(), 4U))
        );

#pragma omp parallel for num_threads(worker_count) schedule(dynamic, 64)                           \
    reduction(+ : built_storage_bytes)
        for (std::ptrdiff_t task_index = 0; task_index < static_cast<std::ptrdiff_t>(tasks.size());
             ++task_index) {
            if (build_failed.load(std::memory_order_relaxed)) {
                continue;
            }
            try {
                const auto& task = tasks[static_cast<std::size_t>(task_index)];
                auto table = build_packed_nfp_table(
                    problem_,
                    problem_
                        .orientations[static_cast<std::size_t>(task.first_global_orientation_id)],
                    problem_
                        .orientations[static_cast<std::size_t>(task.second_global_orientation_id)]
                );
                built_storage_bytes += table->storage_bytes();
                table_slots_[task.slot] = std::move(table);
            } catch (...) {
                build_failed.store(true, std::memory_order_relaxed);
                const std::scoped_lock lock(exception_mutex);
                if (build_exception == nullptr) {
                    build_exception = std::current_exception();
                }
            }
        }
        if (build_exception != nullptr) {
            std::rethrow_exception(build_exception);
        }
    }

    storage_bytes_ = static_cast<std::size_t>(built_storage_bytes);
    stats.nfp_seconds += elapsed_seconds(start);
    stats.nfp_tables_built += static_cast<std::int64_t>(tasks.size());
}

std::uint64_t NfpWordReader::valid_word_mask(std::int32_t word_offset) const noexcept {
    const auto requested_lo = first_output_dx_ + static_cast<std::int64_t>(word_offset) * 64;
    const auto valid_lo = std::max(requested_lo, static_cast<std::int64_t>(output_dx_lo_));
    const auto valid_hi = std::min(requested_lo + 63, static_cast<std::int64_t>(output_dx_hi_));
    if (valid_lo > valid_hi) {
        return 0;
    }
    const auto bit_count = static_cast<std::size_t>(valid_hi - valid_lo + 1);
    const auto output_shift = static_cast<std::size_t>(valid_lo - requested_lo);
    return lower_bit_mask(bit_count) << output_shift;
}

NfpWordRows NfpWordReader::word_rows(
    std::uint8_t required_planes, std::int64_t first_output_dy, std::int32_t output_word_offset,
    std::int32_t output_row_count, std::int64_t* source_words
) const noexcept {
    assert(table_ != nullptr);
    assert(required_planes != NFP_NONE && (required_planes & ~NFP_SPATIAL) == 0);
    assert(output_row_count > 0);

    const auto stored_plane_mask =
        reverse_output_ ? reverse_nfp_relation(required_planes) : required_planes;
    const auto stored_first_dy = reverse_output_ ? -first_output_dy : first_output_dy;
    const auto first_stored_row = stored_first_dy - table_->dy_lo;
    [[maybe_unused]] const auto last_stored_row =
        first_stored_row + (reverse_output_ ? 1 - output_row_count : output_row_count - 1);
    const auto stored_column =
        static_cast<std::int64_t>(initial_stored_column_) +
        static_cast<std::int64_t>(stored_column_stride_) * output_word_offset;
    const auto stored_column_count = static_cast<std::int64_t>(table_->words_per_row());
    const auto primary_valid = stored_column >= 0 && stored_column < stored_column_count;
    const auto safe_primary_column =
        std::clamp<std::int64_t>(stored_column, 0, stored_column_count - 1);
    const auto primary_mask = std::uint64_t{0} - static_cast<std::uint64_t>(primary_valid);
    const auto valid_output_bits = valid_word_mask(output_word_offset);
    assert(first_stored_row >= 0 && first_stored_row < table_->dy_count);
    assert(last_stored_row >= 0 && last_stored_row < table_->dy_count);
    assert(valid_output_bits != 0);

    const auto row = static_cast<std::size_t>(first_stored_row);
    const auto primary_column = static_cast<std::size_t>(safe_primary_column);
    const auto* const primary_above =
        table_->planes[NFP_FIRST_ABOVE_PLANE].column_data(primary_column) + row;
    const auto* const primary_below =
        table_->planes[NFP_FIRST_BELOW_PLANE].column_data(primary_column) + row;
    const auto spill_column = stored_column + 1;
    const auto spill_valid = spill_column >= 0 && spill_column < stored_column_count;
    const auto safe_spill_column =
        std::clamp<std::int64_t>(spill_column, 0, stored_column_count - 1);
    const auto spill_mask = std::uint64_t{0} - static_cast<std::uint64_t>(spill_valid);
    const auto spill_column_index = static_cast<std::size_t>(safe_spill_column);
    const auto* const spill_above =
        table_->planes[NFP_FIRST_ABOVE_PLANE].column_data(spill_column_index) + row;
    const auto* const spill_below =
        table_->planes[NFP_FIRST_BELOW_PLANE].column_data(spill_column_index) + row;

    if (source_words != nullptr) {
        const auto plane_count =
            static_cast<std::int64_t>((stored_plane_mask & NFP_FIRST_ABOVE) != 0U) +
            static_cast<std::int64_t>((stored_plane_mask & NFP_FIRST_BELOW) != 0U);
        *source_words += plane_count * output_row_count * (bit_shift_ == 0U ? 1 : 2);
    }
    return {
        .primary_columns = {primary_above, primary_below},
        .spill_columns = {spill_above, spill_below},
        .stored_row_stride = reverse_output_ ? -1 : 1,
        .bit_shift = bit_shift_,
        .primary_mask = primary_mask,
        .spill_mask = spill_mask,
        .valid_output_bits = valid_output_bits,
        .stored_plane_mask = stored_plane_mask,
        .reverse_output = reverse_output_,
    };
}

NfpWordReader NfpWordReader::create(const NfpRelation& relation, std::int64_t first_dx) noexcept {
    const auto* const table = relation.table();
    assert(table != nullptr);
    const auto domain = relation.domain();
    const auto requested_lo = first_dx;
    assert(requested_lo <= domain.x_hi && requested_lo + 63 >= domain.x_lo);

    const auto stored_dx = relation.reverse() ? -requested_lo - 63 : requested_lo;
    const auto dx_idx = stored_dx - table->dx_lo;
    auto first_column = dx_idx / 64;
    auto bit_shift = dx_idx % 64;
    if (bit_shift < 0) {
        bit_shift += 64;
        --first_column;
    }

    NfpWordReader reader;
    reader.table_ = table;
    reader.bit_shift_ = static_cast<std::size_t>(bit_shift);
    reader.initial_stored_column_ = static_cast<std::int32_t>(first_column);
    reader.stored_column_stride_ = relation.reverse() ? -1 : 1;
    reader.first_output_dx_ = first_dx;
    reader.output_dx_lo_ = domain.x_lo;
    reader.output_dx_hi_ = domain.x_hi;
    reader.reverse_output_ = relation.reverse();
    return reader;
}

Domain NfpRelation::domain() const noexcept {
    if (table_ == nullptr) {
        return {};
    }
    if (!reverse_) {
        return {table_->dx_lo, table_->dx_hi(), table_->dy_lo, table_->dy_hi()};
    }
    return {-table_->dx_hi(), -table_->dx_lo, -table_->dy_hi(), -table_->dy_lo};
}

NfpRelation NfpCache::relation(
    std::int32_t first_block_id, std::int32_t first_orient_idx, std::int32_t second_block_id,
    std::int32_t second_orient_idx
) const {
    if (first_block_id == second_block_id) {
        return {};
    }
    // Store one table per canonical orientation pair. Reversed views negate displacement and swap
    // ABOVE/BELOW, cutting both preprocessing time and memory approximately in half.
    const auto reverse = first_block_id > second_block_id;
    if (reverse) {
        std::swap(first_block_id, second_block_id);
        std::swap(first_orient_idx, second_orient_idx);
    }
    const auto first_global_orientation_id =
        problem_.blocks[static_cast<std::size_t>(first_block_id)]
            .global_orientation_ids[static_cast<std::size_t>(first_orient_idx)];
    const auto second_global_orientation_id =
        problem_.blocks[static_cast<std::size_t>(second_block_id)]
            .global_orientation_ids[static_cast<std::size_t>(second_orient_idx)];
    const auto& slot =
        table_slots_[table_slot_index(first_global_orientation_id, second_global_orientation_id)];
    assert(slot != nullptr);
    return {slot.get(), reverse};
}

std::uint8_t NfpCache::value(const Placement& first, const Placement& second) const {
    const auto lookup =
        relation(first.block_id, first.orient_idx, second.block_id, second.orient_idx);
    return lookup.value_at(
        static_cast<std::int64_t>(second.x) - first.x, static_cast<std::int64_t>(second.y) - first.y
    );
}

std::size_t NfpCache::storage_bytes() const noexcept {
    return storage_bytes_;
}

std::size_t NfpCache::table_slot_count(std::size_t orientation_count) noexcept {
    return orientation_count < 2U ? 0U : orientation_count * (orientation_count - 1U) / 2U;
}

std::size_t NfpCache::table_slot_index(
    std::int32_t first_global_orientation_id, std::int32_t second_global_orientation_id
) const noexcept {
    const auto first = static_cast<std::size_t>(
        std::min(first_global_orientation_id, second_global_orientation_id)
    );
    const auto second = static_cast<std::size_t>(
        std::max(first_global_orientation_id, second_global_orientation_id)
    );
    const auto orientation_count = problem_.orientations.size();
    assert(first < second && second < orientation_count);
    // Flatten the strict upper triangle row by row, excluding self-pairs.
    return first * (2U * orientation_count - first - 1U) / 2U + second - first - 1U;
}

std::unique_ptr<PackedNfpTable> build_packed_nfp_table(
    const Problem& problem, const Orientation& first, const Orientation& second
) {
    const auto domain = nfp_domain(first.bbox, second.bbox);
    auto table = std::make_unique<PackedNfpTable>();
    table->dx_lo = domain.x_lo;
    table->dy_lo = domain.y_lo;
    if (domain.empty()) {
        return table;
    }
    table->dx_count = domain.width();
    table->dy_count = domain.height();
    for (auto& plane : table->planes) {
        plane.assign(table->words_per_row(), static_cast<std::size_t>(table->dy_count), 0);
    }

    RowIntervalAccumulator intervals(table->dx_count, table->dy_count);
    for (const auto& first_group : first.layer_groups) {
        for (const auto& second_group : second.layer_groups) {
            const auto& first_layer = first.layers[first_group.min_layer_index];
            const auto& second_layer = second.layers[second_group.min_layer_index];
            accumulate_slab_pair(
                intervals, domain, first_layer, second_layer, problem.slab_scale,
                group_relation(first_group, second_group)
            );
        }
    }
    intervals.write_to(*table);
    return table;
}

Domain
nfp_domain(const std::array<double, 4>& first, const std::array<double, 4>& second) noexcept {
    return {
        padded_open_lower_bound(first[0] - second[2]),
        padded_open_upper_bound(first[2] - second[0]),
        padded_open_lower_bound(first[1] - second[3]),
        padded_open_upper_bound(first[3] - second[1]),
    };
}

} // namespace ogc
