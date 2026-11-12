#include "engine.hpp"

#include "rng.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>

namespace traffic {
namespace {

SimulationConfig checked_config(SimulationConfig config) {
    const std::string error = validate_config(config);
    if (!error.empty()) {
        throw std::invalid_argument(error);
    }
#ifndef _OPENMP
    if (config.use_openmp) {
        throw std::runtime_error("OpenMP was requested, but this build does not include OpenMP support");
    }
#endif
    return config;
}

bool same_axis(Approach left, Approach right) noexcept {
    const bool left_ns = left == Approach::North || left == Approach::South;
    const bool right_ns = right == Approach::North || right == Approach::South;
    return left_ns == right_ns;
}

} // namespace

SimulationEngine::SimulationEngine(SimulationConfig config)
    : config_(checked_config(config)),
      current_(config_.grid_size, config_.initial_density, config_.seed),
      next_(config_.grid_size, 0.0, config_.seed) {}

void SimulationEngine::step() {
    next_.clear();
    std::array<std::uint64_t, 4> departures{};
    std::array<std::uint64_t, 4> departure_waits{};
    const SignalPhase phase = phase_at(tick_, config_);
    const std::uint32_t size = config_.grid_size;
    const std::uint32_t crossing_start = size / 2 - 3;
    std::array<bool, 4> perpendicular_occupied{};

    for (Approach approach : all_approaches) {
        for (Approach other : all_approaches) {
            if (same_axis(approach, other)) {
                continue;
            }
            for (std::uint32_t progress = size / 2 - 3; progress <= size / 2 + 3; ++progress) {
                const Position point = current_.position(other, progress);
                if (current_.cell(point.first, point.second).has_value()) {
                    perpendicular_occupied[index_of(approach)] = true;
                    break;
                }
            }
            if (perpendicular_occupied[index_of(approach)]) {
                break;
            }
        }
    }

#ifdef _OPENMP
#pragma omp parallel for schedule(static) num_threads(4) if(config_.use_openmp)
#endif
    for (int direction_index = 0; direction_index < 4; ++direction_index) {
        const auto direction = static_cast<Approach>(direction_index);
        const bool red = !is_green(direction, phase);
        const bool crossing_blocked = perpendicular_occupied[static_cast<std::size_t>(direction_index)];

        for (std::uint32_t progress = size; progress-- > 0;) {
            const Position source_point = current_.position(direction, progress);
            const auto& source = current_.cell(source_point.first, source_point.second);
            if (!source.has_value() || source->approach != direction) {
                continue;
            }

            Vehicle vehicle = *source;
            std::uint32_t speed = std::min(vehicle.speed + 1U, config_.max_speed);
            const std::uint64_t random_key = 0x300000000ULL
                ^ (tick_ * 0x9e3779b97f4a7c15ULL) ^ vehicle.id;
            if (speed > 0
                && rng::event(config_.seed, random_key, config_.random_slowdown_probability)) {
                --speed;
            }

            std::uint32_t gap = speed;
            for (std::uint32_t distance = 1; distance <= speed; ++distance) {
                const std::uint32_t ahead = progress + distance;
                if (ahead >= size) {
                    break;
                }
                const Position ahead_point = current_.position(direction, ahead);
                if (current_.cell(ahead_point.first, ahead_point.second).has_value()) {
                    gap = distance - 1;
                    break;
                }
            }
            speed = std::min(speed, gap);

            if (progress < crossing_start && (red || crossing_blocked)) {
                const std::uint32_t distance_to_stop = crossing_start - 1 - progress;
                speed = std::min(speed, distance_to_stop);
            }

            if (progress + speed >= size) {
                ++departures[static_cast<std::size_t>(direction_index)];
                departure_waits[static_cast<std::size_t>(direction_index)] += vehicle.waiting_ticks;
                continue;
            }

            if (speed == 0) {
                ++vehicle.waiting_ticks;
            }
            vehicle.speed = speed;
            const Position destination = current_.position(direction, progress + speed);
            next_.cell(destination.first, destination.second) = vehicle;
        }

        const std::uint64_t arrival_key = 0x200000000ULL
            + tick_ * 4ULL + static_cast<std::uint64_t>(direction_index);
        const Position entrance = current_.position(direction, 0);
        auto& entrance_cell = next_.cell(entrance.first, entrance.second);
        if (!entrance_cell.has_value()
            && rng::event(config_.seed, arrival_key, config_.arrival_rate)) {
            entrance_cell = Vehicle{0, arrival_key | (1ULL << 63U), 0, direction};
        }
    }

    for (std::size_t direction = 0; direction < departures.size(); ++direction) {
        metrics_.record_departures(departures[direction], departure_waits[direction]);
    }
    current_.swap(next_);
    metrics_.record_queue(static_cast<std::uint64_t>(current_.stopped_count()));
    ++tick_;
}

void SimulationEngine::run_steps(std::uint64_t count) {
    for (std::uint64_t step_index = 0; step_index < count; ++step_index) {
        step();
    }
}

const SimulationConfig& SimulationEngine::config() const noexcept {
    return config_;
}

const Grid& SimulationEngine::grid() const noexcept {
    return current_;
}

const TrafficMetrics& SimulationEngine::metrics() const noexcept {
    return metrics_;
}

std::uint64_t SimulationEngine::tick() const noexcept {
    return tick_;
}

SignalPhase SimulationEngine::current_phase() const noexcept {
    return phase_at(tick_, config_);
}

std::uint64_t SimulationEngine::state_hash() const noexcept {
    std::uint64_t hash = 14695981039346656037ULL;
    const auto mix_byte = [&hash](std::uint8_t byte) {
        hash ^= byte;
        hash *= 1099511628211ULL;
    };

    for (unsigned int shift = 0; shift < 64; shift += 8) {
        mix_byte(static_cast<std::uint8_t>((tick_ >> shift) & 0xffU));
    }
    for (unsigned int shift = 0; shift < 32; shift += 8) {
        mix_byte(static_cast<std::uint8_t>((config_.grid_size >> shift) & 0xffU));
    }
    for (const auto& cell : current_.cells()) {
        mix_byte(cell.has_value() ? 1U : 0U);
        if (!cell.has_value()) {
            continue;
        }
        for (unsigned int shift = 0; shift < 64; shift += 8) {
            mix_byte(static_cast<std::uint8_t>((cell->id >> shift) & 0xffU));
            mix_byte(static_cast<std::uint8_t>((cell->waiting_ticks >> shift) & 0xffU));
        }
        for (unsigned int shift = 0; shift < 32; shift += 8) {
            mix_byte(static_cast<std::uint8_t>((cell->speed >> shift) & 0xffU));
        }
        mix_byte(static_cast<std::uint8_t>(cell->approach));
    }
    return hash;
}

} // namespace traffic
