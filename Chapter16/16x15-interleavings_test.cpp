// 16x15-interleavings_test.cpp
// ============================
// Exhaustive exploration of schedules. explore() replays a scenario from
// scratch once for every order in which the manual scheduler's queued items can
// be run, and counts the schedules that break an invariant. 
// Two records of the same item have six schedules; four of them lose an update.

#include <gtest/gtest.h>

#include <cstddef>
#include <future>
#include <memory>
#include <vector>

#include "inventory.hpp"
#include "manual_scheduler.hpp"

struct explored {
    int schedules = 0;
    int failures = 0;
};

// Setup(sched) returns the scenario's state
// Check(state) tests the invariant
template <class Setup, class Check>
explored explore(Setup setup, Check check) {
    explored result;
    std::vector<std::vector<std::size_t>> todo{{}};  // Schedule prefixes
    while (!todo.empty()) {
        auto prefix = std::move(todo.back());
        todo.pop_back();
        manual_scheduler sched;
        auto state = setup(sched);
        std::vector<std::size_t> taken;
        while (sched.pending() > 0) {
            std::size_t pick = 0;
            if (taken.size() < prefix.size()) {
                pick = prefix[taken.size()];
            } else {  // New branch point
                for (std::size_t alt = 1; alt < sched.pending(); ++alt) {
                    auto branch = taken;
                    branch.push_back(alt);
                    todo.push_back(std::move(branch));
                }
            }
            taken.push_back(pick);
            sched.run_nth(pick);
        }
        ++result.schedules;
        if (!check(*state)) ++result.failures;
    }
    return result;
}

struct two_records {
    inventory inv;
    std::future<void> a, b;
};

template <class Record>
auto two_records_of(Record record_fn) {
    return [record_fn](manual_scheduler& sched) {
        auto s = std::make_unique<two_records>();
        s->a = tk::spawn(record_fn(sched, s->inv, "apple"));
        s->b = tk::spawn(record_fn(sched, s->inv, "apple"));
        return s;
    };
}

bool counted_both(two_records& s) { return s.inv.counts["apple"] == 2; }

TEST(Interleavings, RecordLosesUpdatesInFourOfSix) {
    auto r = explore(two_records_of(record), counted_both);
    EXPECT_EQ(r.schedules, 6);
    EXPECT_EQ(r.failures, 4);
}

TEST(Interleavings, RecordFixedIsCorrectInEverySchedule) {
    auto r = explore(two_records_of(record_fixed), counted_both);
    EXPECT_EQ(r.schedules, 6);
    EXPECT_EQ(r.failures, 0);
}
