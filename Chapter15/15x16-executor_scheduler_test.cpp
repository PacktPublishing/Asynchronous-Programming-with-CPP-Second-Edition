// 15x16-executor_scheduler_test.cpp
// =================================
// Section 3's lost update, written as a Chapter 13 sender pipeline 
// that is generic over its scheduler. 
// In production it would run on a thread pool's scheduler. 
// Here the same function runs on the manual scheduler, wrapped in 
// executor_scheduler, and loses the update on every run.
//
// Requires NVIDIA stdexec; CMake builds it only when STDEXEC_FOUND.

#include <gtest/gtest.h>

#include <string>

#include "executor_scheduler.hpp"
#include "inventory.hpp"
#include "manual_scheduler.hpp"

ex::sender auto record_pipeline(ex::scheduler auto sched, inventory& inv,
                                std::string item) {
    return ex::schedule(sched) | ex::then([&inv, item] {  // Read
               std::lock_guard lk{inv.mtx};
               return inv.counts.at(item);
           }) |
           ex::continues_on(sched)                 // Validate the order
           | ex::then([&inv, item](int current) {  // Write a stale value
                 std::lock_guard lk{inv.mtx};
                 inv.counts.at(item) = current + 1;
             });
}

TEST(ExecutorScheduler, PipelineReplaysTheLostUpdate) {
    manual_scheduler sched;
    inventory inv;
    executor_scheduler s{sched};                   // [1] The same queue, behind the concept
    ex::counting_scope scope;

    auto a =
        ex::spawn_future(record_pipeline(s, inv, "apple"), scope.get_token());
    auto b =
        ex::spawn_future(record_pipeline(s, inv, "apple"), scope.get_token());
    EXPECT_EQ(sched.pending(), 2u);        // [2] Both started, nothing run
    EXPECT_EQ(sched.run_all(), 4u);        // [3] Two hops each

    ex::sync_wait(
        ex::when_all(std::move(a), std::move(b)));  // [4] Already complete
    ex::sync_wait(scope.join());
    EXPECT_EQ(inv.counts["apple"], 1);              // One update lost, every run
}
