// ==========================================================================================================================================================================================================================================═
// PML Performance Benchmarks — minimal repeatable workload set
// ==========================================================================================================================================================================================================================================═
//
// Measures evaluator / macro / environment / kwargs / scene-graph / text render
// hot paths through the public PMLRuntime API.  Each workload runs a warmup
// pass and then N timed passes; the best (minimum) wall time is reported.
//
// Usage:  pml-bench [runs]
// ==========================================================================================================================================================================================================================================═

#include "pml/api/api.h"
#include "pml/backend/registry.h"
#ifdef PML_USE_SKIA
#include "pml/backend/skia/skia_backend_internal.h"
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <memory>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

struct Workload {
    std::string name;
    // Build source for run index (lets macro workloads use fresh macro names
    // so the expander sees an as-yet-unbound macro, matching a fresh program).
    std::string (*make_source)(int run_index);
    int iterations = 1;
};

double time_workload(const Workload& w, int runs, bool& ok) {
    pml::PMLRuntime rt;
    auto execute_once = [&](int run_index) -> bool {
        auto r = rt.execute(w.make_source(run_index), "<bench>");
        if (!r.success) {
            std::fprintf(stderr, "[%s] execute failed: %s\n", w.name.c_str(),
                         r.error.has_value() ? r.error->dump().c_str() : "unknown");
            return false;
        }
        return true;
    };

    // Warmup pass (not timed).
    if (!execute_once(-1)) {
        ok = false;
        return 0.0;
    }

    double best_ms = 1e100;
    for (int i = 0; i < runs; ++i) {
        auto t0 = Clock::now();
        if (!execute_once(i)) {
            ok = false;
            return 0.0;
        }
        auto t1 = Clock::now();
        double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        if (ms < best_ms) best_ms = ms;
    }
    return best_ms;
}

// ---- Workload source builders --------------------------------------------------------------------------------------------

std::string call_loop_source(int) {
    return R"(
(define (sum-loop n acc)
  (if (= n 0) acc (sum-loop (- n 1) (+ acc n))))
(sum-loop 1200 0)
)";
}

std::string env_loop_source(int) {
    return R"(
(for (i 0 1200)
  (let ((a (+ i 1)) (b (* i 2)))
    (+ a b)))
)";
}

std::string macro_source(int run_index) {
    // Unique macro name per timed run so it is not already bound in the
    // persistent runtime environment when expansion begins.
    std::string name = std::format("inc-bench-{}", run_index);
    return std::format(R"(
(defmacro {} (x) `(+ ,x 1))
(for (i 0 600) ({} i))
)", name, name);
}

std::string kwargs_source(int) {
    return R"(
(canvas 200 200)
(for (i 0 800)
  (add (circle 10 20 5 :fill "#ff0000" :stroke "#000000" :stroke-width 2 :opacity 0.5)))
)";
}

std::string scene_graph_source(int) {
    return R"(
(canvas 200 200)
(define base-rect (rect 0 0 100 50 :fill "#123456" :stroke "#abcdef" :stroke-width 3))
(for (i 0 1200)
  (add (translate-object (fill base-rect "#ff0000") i 10)))
)";
}

std::string draw_text_source(int) {
    return R"(
(canvas 320 160)
(for (i 0 30)
  (add (text 10 24 "Hello World text sample" :fill "#000000" :font-size 18)))
(render "build/bench_text.png")
)";
}

}  // namespace

int main(int argc, char** argv) {
    int runs = 5;
    std::string filter;
    if (argc > 1) {
        runs = std::atoi(argv[1]);
        if (runs < 1) runs = 1;
    }
    if (argc > 2) filter = argv[2];

    const std::vector<Workload> workloads = {
        {"call-loop", call_loop_source, 1},
        {"env-loop", env_loop_source, 1},
        {"macro-expand", macro_source, 1},
        {"kwargs", kwargs_source, 1},
        {"scene-graph", scene_graph_source, 1},
        {"draw-text", draw_text_source, 1},
    };

    bool all_ok = true;
#ifdef PML_USE_SKIA
    // Pull the Skia backend TU in from the static library and make it active
    // so the text-rendering workload exercises real rasterization.
    [[maybe_unused]] auto force_link = std::make_unique<pml::SkiaBackend>();
    pml::BackendRegistry::instance().set_active("skia");
#endif
    for (const auto& w : workloads) {
        if (!filter.empty() && w.name.find(filter) == std::string::npos) continue;
        bool ok = true;
        double ms = time_workload(w, runs, ok);
        if (!ok) {
            all_ok = false;
            std::printf("%-14s FAILED\n", w.name.c_str());
            continue;
        }
        std::printf("%-14s %8.2f ms (min of %d runs)\n", w.name.c_str(), ms, runs);
        std::fflush(stdout);
    }
    return all_ok ? 0 : 1;
}
