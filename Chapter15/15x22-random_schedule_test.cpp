// 15x22-random_schedule_test.cpp
// ==============================
// Seeded random schedules for a scenario too large to explore exhaustively.
// run_random() picks each queued item with a seeded generator instead of always
// taking the first one, and it returns the picks, which are the schedule. 
// When an invariant fails, the test prints the seed and the schedule. 
// Rerunning with that seed replays the failing schedule exactly:
//
//   ./15x22-random_schedule_test --gtest_also_run_disabled_tests
//   REPLAY_SEED=<seed> ./15x22-random_schedule_test
//   --gtest_also_run_disabled_tests
//
// std::mt19937 produces the same sequence on every standard library. 
// The pick uses a plain modulo instead of std::uniform_int_distribution, 
// whose output is implementation-defined, so a seed replays the same schedule 
// with GCC and Clang.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <future>
#include <iterator>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "inventory.hpp"
#include "manual_scheduler.hpp"

// Runs the queue to completion, choosing every item with a seeded generator.
std::vector<std::size_t> run_random(manual_scheduler& sched,
                                    std::uint32_t seed) {
    std::mt19937 rng{seed};
    std::vector<std::size_t> picks;
    while (sched.pending() > 0) {
        std::size_t pick = rng() % sched.pending();
        picks.push_back(pick);
        sched.run_nth(pick);
    }
    return picks;
}

// Six records over three items: 
// twelve queued steps, far too many orders to try.
constexpr const char* items[] = {"apple", "pear", "apple",
                                 "plum",  "pear", "apple"};

struct scenario {
    inventory inv;
    std::vector<std::future<void>> done;
};

template <class Record>
std::unique_ptr<scenario> start(manual_scheduler& sched, Record record_fn) {
    auto s = std::make_unique<scenario>();
    for (const char* item : items)
        s->done.push_back(tk::spawn(record_fn(sched, s->inv, item)));
    return s;
}

bool counted_all(scenario& s) {
    int total =
        s.inv.counts["apple"] + s.inv.counts["pear"] + s.inv.counts["plum"];
    return total == static_cast<int>(std::size(items));
}

struct failure {
    std::uint32_t seed;
    std::vector<std::size_t> schedule;
};

// Tries seeds 1 to count, or only REPLAY_SEED when it is set, and returns the
// first seed whose schedule breaks the invariant.
template <class Record>
std::optional<failure> first_failure(Record record_fn, std::uint32_t count) {
    std::uint32_t first = 1, last = count;
    if (const char* replay = std::getenv("REPLAY_SEED"))
        first = last = std::stoul(replay);
    for (std::uint32_t seed = first; seed <= last; ++seed) {
        manual_scheduler sched;
        auto s = start(sched, record_fn);
        auto schedule = run_random(sched, seed);
        if (!counted_all(*s)) return failure{seed, std::move(schedule)};
    }
    return std::nullopt;
}

std::string describe(const failure& f) {
    std::ostringstream out;
    out << "seed " << f.seed << ", schedule";
    for (std::size_t pick : f.schedule) out << ' ' << pick;
    out << "\nreplay with REPLAY_SEED=" << f.seed;
    return out.str();
}

TEST(RandomSchedules, RecordFixedHoldsForEverySeed) {
    auto f = first_failure(record_fixed, 10'000);
    EXPECT_FALSE(f.has_value()) << describe(*f);
}

TEST(RandomSchedules, DISABLED_RecordLosesAnUpdate) {
    auto f = first_failure(record, 10'000);
    EXPECT_FALSE(f.has_value())
        << describe(*f);  // prints the seed and the schedule
}
