// inventory.hpp
// =============
// The order-counting scenario shared by Sections 3 and 6. record() takes a
// mutex around each access, so it has no data race, but its read and its
// write are separated by a suspension point, so two concurrent records of the
// same item can lose an update. record_fixed() validates first and then does
// the whole read-modify-write under the lock with no suspension inside it.

#pragma once

#include <map>
#include <mutex>
#include <string>

#include "async_toolkit.hpp"

struct inventory {
    std::map<std::string, int> counts{{"apple", 0}, {"pear", 0}, {"plum", 0}};
    std::mutex mtx;
};

inline tk::task<> record(tk::executor& ex, inventory& inv, std::string item) {
    co_await tk::schedule_on(ex);
    int current;
    {
        std::lock_guard lk{inv.mtx};
        current = inv.counts.at(item);  // [1] Read
    }
    co_await tk::schedule_on(ex);  // [2] Validate the order
    std::lock_guard lk{inv.mtx};
    inv.counts.at(item) = current + 1;  // [3] Write a stale value
}

inline tk::task<> record_fixed(tk::executor& ex, inventory& inv,
                               std::string item) {
    co_await tk::schedule_on(ex);  // Run on the pool
    co_await tk::schedule_on(ex);  // Validate first, before taking the lock
    std::lock_guard lk{inv.mtx};
    ++inv.counts.at(item);  // No suspension inside the update
}
