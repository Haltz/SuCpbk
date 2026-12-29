// g++ -std=c++17 tests/test_trace_bandwidth.cpp -o /tmp/test_trace_bandwidth
#include "../src/host/Trace_Bandwidth.h"
#include <cassert>
#include <limits>

int main()
{
    using Host_Components::Trace_Bandwidth;
    Trace_Bandwidth disabled;
    disabled.account(4096);
    assert(disabled.time_ns() == 0);

    Trace_Bandwidth flow(600);
    assert(flow.time_ns() == 0);
    flow.account(4096);
    assert(flow.time_ns() == 6826);
    flow.account(4096);
    assert(flow.time_ns() == 13653);
    flow.account(4096);
    assert(flow.time_ns() == 20480);
    flow.account(0);
    assert(flow.time_ns() == 20480);

    Trace_Bandwidth second(1400);
    uint64_t sum = 0;
    for (uint64_t i = 0; i < 1000000; ++i) {
        const uint64_t bytes = ((i % 33) + 1) * 4096;
        second.account(bytes);
        sum += bytes;
        assert(second.time_ns() == sum * 1000 / 1400);
    }
    assert(flow.time_ns() == 20480);

    bool refused = false;
    try {
        second.account(std::numeric_limits<uint64_t>::max());
    } catch (const std::overflow_error&) {
        refused = true;
    }
    assert(refused);
}
