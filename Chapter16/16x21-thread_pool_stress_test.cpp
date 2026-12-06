// 16x21-thread_pool_stress_test.cpp
// =================================
// The order counter on real threads. 
// The manual scheduler runs one step at a time on one thread, so steps never 
// overlap and a data race cannot happen there. 
// This test runs thousands of tasks on tk::thread_pool, where steps do overlap. 
// Build it with -fsanitize=thread (CMake builds the 16x21-thread_pool_stress_test-tsan 
// target) so that TSan checks every overlapping access: record_fixed() must count 
// every order and produce no report. 
// The DISABLED_ test shows that record() still loses updates on real threads, 
// which TSan cannot report. It fails on most runs, not on every run:
//
//   ./16x21-thread_pool_stress_test-tsan --gtest_also_run_disabled_tests

#include <gtest/gtest.h>

#include <future>
#include <mutex>
#include <vector>

#include "inventory.hpp"

constexpr int tasks = 3000;
constexpr int rounds = 10;

template <class Record>
int count_orders(Record record_fn) {
    inventory inv;    // Declared first, so the pool is joined before it is destroyed
    {
        tk::thread_pool pool{4};
        const char* items[] = {"apple", "pear", "plum"};
        std::vector<std::future<void>> done;
        done.reserve(tasks);
        for (int i = 0; i < tasks; ++i)
            done.push_back(tk::spawn(record_fn(pool, inv, items[i % 3])));
        for (auto& f : done) f.get();
    }
    std::lock_guard lk{inv.mtx};
    return inv.counts["apple"] + inv.counts["pear"] + inv.counts["plum"];
}

TEST(ThreadPoolStress, RecordFixedCountsEveryOrder) {
    for (int round = 0; round < rounds; ++round)
        EXPECT_EQ(count_orders(record_fixed), tasks) << "round " << round;
}

TEST(ThreadPoolStress, DISABLED_RecordLosesUpdatesOnRealThreads) {
    EXPECT_EQ(count_orders(record),
              tasks);    // No data race, so TSan stays silent
}
