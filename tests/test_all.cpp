#include "config.hpp"
#include "engine.hpp"
#include "grid.hpp"
#include "model.hpp"

#include <exception>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void test_configuration_validation() {
    traffic::SimulationConfig config;
    require(traffic::validate_config(config).empty(), "default configuration should be valid");
    require(config.grid_size == 500, "default world should be a 500 by 500 grid");
    require(config.max_speed == 5, "default maximum speed should be five cells per tick");
    require(config.random_slowdown_probability == 0.1,
            "default NaSch slowdown probability should be 0.1");

    config.arrival_rate = 1.1;
    require(!traffic::validate_config(config).empty(), "arrival rate above 1 should be rejected");

    config.arrival_rate = 0.2;
    config.grid_size = 49;
    require(!traffic::validate_config(config).empty(), "grid smaller than 50 should be rejected");

    config.grid_size = 500;
    config.random_slowdown_probability = -0.1;
    require(!traffic::validate_config(config).empty(), "negative slowdown probability should be rejected");
}

void test_grid_is_two_dimensional() {
    traffic::Grid grid(500, 0.0, 7);
    require(grid.size() == 500, "grid width should be 500 cells");
    require(grid.cells().size() == 250000, "grid should store all 250000 cells");
    require(grid.vehicle_count() == 0, "empty grid should contain no vehicles");
}

void test_fixed_signal_cycle() {
    traffic::SimulationConfig config;
    config.north_south_green_ticks = 2;
    config.east_west_green_ticks = 3;
    require(traffic::phase_at(0, config) == traffic::SignalPhase::NorthSouth, "cycle should start N/S green");
    require(traffic::phase_at(1, config) == traffic::SignalPhase::NorthSouth, "N/S phase duration should be honored");
    require(traffic::phase_at(2, config) == traffic::SignalPhase::EastWest, "E/W phase should follow N/S");
    require(traffic::phase_at(4, config) == traffic::SignalPhase::EastWest, "E/W phase duration should be honored");
    require(traffic::phase_at(5, config) == traffic::SignalPhase::NorthSouth, "signal cycle should repeat");
}

void test_red_signal_holds_vehicles() {
    traffic::SimulationConfig config;
    config.grid_size = 50;
    config.steps = 1;
    config.arrival_rate = 0.0;
    config.initial_density = 1.0;
    traffic::SimulationEngine engine(config);

    const std::uint32_t stop_progress = config.grid_size / 2 - 4;
    const traffic::Position east_stop = engine.grid().position(traffic::Approach::East, stop_progress);
    const auto vehicle_before = engine.grid().cell(east_stop.first, east_stop.second);
    require(vehicle_before.has_value(), "initial density should place an eastbound approach vehicle");

    engine.step();

    const traffic::Position east_after = engine.grid().position(traffic::Approach::East, stop_progress);
    const auto& stopped = engine.grid().cell(east_after.first, east_after.second);
    require(stopped.has_value(), "red signal should keep the front vehicle before the crossing");
    require(stopped->speed == 0, "red signal should stop the vehicle");
    require(stopped->waiting_ticks == 1, "stopped vehicle should accrue one waiting tick");
}

void test_green_signal_releases_front_vehicle() {
    traffic::SimulationConfig config;
    config.grid_size = 50;
    config.steps = 1;
    config.arrival_rate = 0.0;
    config.initial_density = 1.0;
    config.random_slowdown_probability = 0.0;
    traffic::SimulationEngine engine(config);

    engine.step();

    const std::uint32_t crossing_progress = config.grid_size / 2 - 3;
    const traffic::Position north_crossing =
        engine.grid().position(traffic::Approach::North, crossing_progress);
    require(engine.grid().cell(north_crossing.first, north_crossing.second).has_value(),
            "green signal should let a north approach vehicle enter the crossing");
    require(engine.metrics().departed() > 0, "vehicles reaching the opposite edge should exit");
}

void test_nasch_acceleration_and_slowdown() {
    traffic::SimulationConfig config;
    config.grid_size = 50;
    config.arrival_rate = 0.0;
    config.initial_density = 1.0;
    config.random_slowdown_probability = 0.0;
    traffic::SimulationEngine engine(config);

    const std::uint32_t start_progress = config.grid_size / 2 - 4;
    const std::uint64_t vehicle_id = 0x100000000ULL
        + static_cast<std::uint64_t>(traffic::index_of(traffic::Approach::North))
      * config.grid_size
        + start_progress;
    engine.step();
    engine.step();
    engine.step();

    bool reached_expected_speed = false;
    for (std::uint32_t progress = 0; progress < config.grid_size; ++progress) {
        const traffic::Position point = engine.grid().position(traffic::Approach::North, progress);
        const auto& vehicle = engine.grid().cell(point.first, point.second);
        if (vehicle.has_value() && vehicle->id == vehicle_id) {
    reached_expected_speed = vehicle->speed == 3;
    break;
        }
    }
    require(reached_expected_speed,
    "vehicle should accelerate by one cell per tick under free-flow NaSch conditions");

    config.random_slowdown_probability = 1.0;
    traffic::SimulationEngine slowed(config);
    slowed.step();
    const traffic::Position stopped_point =
        slowed.grid().position(traffic::Approach::North, start_progress);
    const auto& stopped = slowed.grid().cell(stopped_point.first, stopped_point.second);
    require(stopped.has_value() && stopped->id == vehicle_id && stopped->speed == 0,
    "slowdown probability of one should stop the vehicle deterministically");
}

void test_seed_reproducibility() {
    traffic::SimulationConfig config;
    config.grid_size = 100;
    config.steps = 160;
    config.seed = 987654;

    traffic::SimulationEngine first(config);
    traffic::SimulationEngine second(config);
    first.run_steps(config.steps);
    second.run_steps(config.steps);

    require(first.state_hash() == second.state_hash(), "same seed should reproduce the same state");
    require(first.metrics().departed() == second.metrics().departed(),
            "same seed should reproduce throughput");
    require(first.metrics().average_waiting_time() == second.metrics().average_waiting_time(),
            "same seed should reproduce average wait");
}

void test_openmp_matches_sequential() {
    traffic::SimulationConfig sequential_config;
    sequential_config.grid_size = 100;
    sequential_config.steps = 250;
    sequential_config.seed = 13579;
    traffic::SimulationConfig parallel_config = sequential_config;
    parallel_config.use_openmp = true;

    traffic::SimulationEngine sequential(sequential_config);
    traffic::SimulationEngine parallel(parallel_config);
    sequential.run_steps(sequential_config.steps);
    parallel.run_steps(parallel_config.steps);

    require(sequential.grid().same_state(parallel.grid()),
            "OpenMP and sequential modes should have identical cell state");
    require(sequential.metrics().departed() == parallel.metrics().departed(),
            "OpenMP and sequential modes should have identical throughput");
    require(sequential.metrics().average_waiting_time() == parallel.metrics().average_waiting_time(),
            "OpenMP and sequential modes should have identical average wait");
}

void test_crossing_never_duplicates_vehicles() {
    traffic::SimulationConfig config;
    config.grid_size = 50;
    config.steps = 150;
    config.arrival_rate = 1.0;
    config.initial_density = 1.0;
    config.north_south_green_ticks = 3;
    config.east_west_green_ticks = 3;
    traffic::SimulationEngine engine(config);

    for (std::uint64_t tick = 0; tick < config.steps; ++tick) {
        engine.step();
        std::unordered_map<std::uint64_t, std::size_t> vehicle_offsets;
        std::size_t offset = 0;
        for (const auto& cell : engine.grid().cells()) {
            if (cell.has_value()) {
                const auto inserted = vehicle_offsets.emplace(cell->id, offset);
                if (!inserted.second) {
                    const std::size_t first = inserted.first->second;
                    throw std::runtime_error("vehicle " + std::to_string(cell->id)
                        + " duplicated at tick " + std::to_string(tick + 1)
                        + " first x=" + std::to_string(first % config.grid_size)
                        + " y=" + std::to_string(first / config.grid_size)
                        + " x=" + std::to_string(offset % config.grid_size)
                        + " y=" + std::to_string(offset / config.grid_size));
                }
            }
            ++offset;
        }
    }
}

void test_empty_scenario_stays_empty() {
    traffic::SimulationConfig config;
    config.grid_size = 50;
    config.steps = 40;
    config.arrival_rate = 0.0;
    config.initial_density = 0.0;
    traffic::SimulationEngine engine(config);
    engine.run_steps(config.steps);
    require(engine.grid().vehicle_count() == 0, "zero density and zero arrivals should remain empty");
    require(engine.metrics().departed() == 0, "empty scenario should have no throughput");
    require(engine.metrics().average_queue_length() == 0.0, "empty scenario should have zero queue");
}

} // namespace

int main() {
    const std::vector<std::pair<std::string, std::function<void()>>> tests{
        {"configuration validation", test_configuration_validation},
        {"two-dimensional grid", test_grid_is_two_dimensional},
        {"fixed signal cycle", test_fixed_signal_cycle},
        {"red signal", test_red_signal_holds_vehicles},
        {"green signal", test_green_signal_releases_front_vehicle},
        {"NaSch acceleration and slowdown", test_nasch_acceleration_and_slowdown},
        {"seed reproducibility", test_seed_reproducibility},
        {"OpenMP parity", test_openmp_matches_sequential},
        {"crossing vehicle uniqueness", test_crossing_never_duplicates_vehicles},
        {"empty scenario", test_empty_scenario_stays_empty}
    };

    std::size_t failed = 0;
    for (const auto& test : tests) {
        try {
            test.second();
            std::cout << "[PASS] " << test.first << '\n';
        } catch (const std::exception& error) {
            ++failed;
            std::cerr << "[FAIL] " << test.first << ": " << error.what() << '\n';
        }
    }
    std::cout << tests.size() - failed << '/' << tests.size() << " tests passed\n";
    return failed == 0 ? 0 : 1;
}
