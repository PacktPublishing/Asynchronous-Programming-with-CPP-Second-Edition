// 16x03-racy_aggregator.cpp
// =========================
// Order events are counted per item by tasks spread over a thread pool. 
// Each task reads a count, suspends for a validation step, and writes the 
// count back. record_racy() has a data race that ThreadSanitizer reports.
// record_locked() takes a mutex around each access: the data race is gone 
// and TSan is silent, but the read and the write are still separated by a
// suspension point, so updates are still lost. Section 6 reproduces that
// second bug deterministically.
//
// Build with -fsanitize=thread to see the report (CMake does this for the
// 16x03-racy_aggregator-tsan target).

#include <future>
#include <print>
#include <string>
#include <vector>

#include "inventory.hpp"

tk::task<> record_racy(tk::executor& pool, inventory& inv, std::string item) {
    co_await tk::schedule_on(pool);
    int current = inv.counts.at(item);    // [1] Read
    co_await tk::schedule_on(pool);     // [2] Validate the order
    inv.counts.at(item) = current + 1;    // [3] Write
}

template <class Record>
int run(Record record_fn) {
    tk::thread_pool pool{4};
    inventory inv;
    const char* items[] = {"apple", "pear", "plum"};
    std::vector<std::future<void>> done;
    for (int i = 0; i < 3000; ++i)
        done.push_back(tk::spawn(record_fn(pool, inv, items[i % 3])));
    for (auto& f : done) f.get();
    std::lock_guard lk{inv.mtx};
    return inv.counts["apple"] + inv.counts["pear"] + inv.counts["plum"];
}

int main() {
    std::println("racy:   {} of 3000 orders counted", run(record_racy));
    std::println("locked: {} of 3000 orders counted", run(record));
    std::println("fixed:  {} of 3000 orders counted", run(record_fixed));
}
