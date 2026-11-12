#pragma once

#include "rng.hpp"
#include "types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

namespace traffic {

class Grid {
public:
    Grid(std::uint32_t size, double initial_density, std::uint64_t seed)
        : size_(size), cells_(static_cast<std::size_t>(size) * size) {
        const std::uint32_t center = size_ / 2;
        const std::uint32_t crossing_start = center - 3;
        const std::uint32_t crossing_end = center + 3;
        for (Approach approach : all_approaches) {
            for (std::uint32_t progress = 0; progress < size_; ++progress) {
                if (progress >= crossing_start && progress <= crossing_end) {
                    continue;
                }
                const std::uint64_t key = 0x100000000ULL
                    + static_cast<std::uint64_t>(index_of(approach)) * size_ + progress;
                if (rng::event(seed, key, initial_density)) {
                    const Position point = position(approach, progress);
                    auto& target = cell(point.first, point.second);
                    if (!target.has_value()) {
                        target = Vehicle{0, key, 0, approach};
                    }
                }
            }
        }
    }

    std::uint32_t size() const noexcept {
        return size_;
    }

    static Position position(Approach approach, std::uint32_t progress,
                             std::uint32_t size) noexcept {
        const std::uint32_t center = size / 2;
        switch (approach) {
        case Approach::North: return {center - 2, progress};
        case Approach::East: return {size - 1 - progress, center - 2};
        case Approach::South: return {center + 2, size - 1 - progress};
        case Approach::West: return {progress, center + 2};
        }
        return {};
    }

    Position position(Approach approach, std::uint32_t progress) const noexcept {
        return position(approach, progress, size_);
    }

    const std::optional<Vehicle>& cell(std::uint32_t x, std::uint32_t y) const {
        return cells_.at(offset(x, y));
    }

    std::optional<Vehicle>& cell(std::uint32_t x, std::uint32_t y) {
        return cells_.at(offset(x, y));
    }

    const std::vector<std::optional<Vehicle>>& cells() const noexcept {
        return cells_;
    }

    static bool in_crossing(Approach, std::uint32_t progress,
                            std::uint32_t size) noexcept {
        const std::uint32_t center = size / 2;
        return progress >= center - 3 && progress <= center + 3;
    }

    void clear() noexcept {
        for (auto& current_cell : cells_) {
            current_cell.reset();
        }
    }

    void swap(Grid& other) noexcept {
        cells_.swap(other.cells_);
    }

    std::size_t vehicle_count() const noexcept {
        std::size_t count = 0;
        for (const auto& current_cell : cells_) {
            count += current_cell.has_value() ? 1U : 0U;
        }
        return count;
    }

    std::size_t stopped_count() const noexcept {
        std::size_t count = 0;
        for (const auto& current_cell : cells_) {
            count += current_cell.has_value() && current_cell->speed == 0 ? 1U : 0U;
        }
        return count;
    }

    bool same_state(const Grid& other) const noexcept {
        return size_ == other.size_ && cells_ == other.cells_;
    }

private:
    std::size_t offset(std::uint32_t x, std::uint32_t y) const {
        if (x >= size_ || y >= size_) {
            throw std::out_of_range("Grid coordinates are outside the configured grid");
        }
        return static_cast<std::size_t>(y) * size_ + x;
    }

    std::uint32_t size_;
    std::vector<std::optional<Vehicle>> cells_;
};

} // namespace traffic
