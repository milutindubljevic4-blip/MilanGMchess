#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

struct SMPConfig {
    int threads = 3;
    int hash_mb = 64;
    int eval_blend = 0; // 0 = cisti klasicni/taljevski eval
};

template <typename BoardT, typename SearchFn>
inline uint32_t run_lazy_smp(const BoardT& root,
                             int max_depth,
                             int64_t movetime_ms,
                             const SMPConfig& cfg,
                             std::atomic<bool>& stop_flag,
                             SearchFn&& search_best) {
    stop_flag.store(false);
    int num_threads = std::clamp(cfg.threads, 1, 8);
    if (num_threads <= 1 || max_depth <= 2) {
        uint32_t best = search_best(root, max_depth, movetime_ms, 0);
        stop_flag.store(true);
        return best;
    }

    std::vector<std::thread> workers;
    int helpers = num_threads - 1;
    workers.reserve(static_cast<size_t>(helpers));

    for (int t = 1; t <= helpers; ++t) {
        workers.emplace_back([&, t]() {
            BoardT tb = root;
            int delta_d = (t % 3 == 1) ? 1 : ((t % 3 == 2) ? 0 : -1);
            int hd = std::max(1, std::min(max_depth + 1, max_depth + delta_d));
            (void)search_best(tb, hd, movetime_ms, t);
        });
    }

    uint32_t best = search_best(root, max_depth, movetime_ms, 0);
    stop_flag.store(true);
    for (auto& th : workers) {
        if (th.joinable()) th.join();
    }
    return best;
}
