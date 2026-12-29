#pragma once

#include <cstdint>
#include <limits>
#include <stdexcept>

namespace Host_Components {
// Decimal MB/s per trace. Schedule request i at floor(bytes_before_i * 1000 / rate) ns.
// Carry the fractional nanoseconds across requests, including replay boundaries.
class Trace_Bandwidth {
public:
	explicit Trace_Bandwidth(uint32_t mbps = 0) : rate(mbps) {}
	uint32_t mbps() const { return rate; }
	uint64_t time_ns() const { return clock_ns; }

	void account(uint64_t bytes)
	{
		if (!rate) return;
		constexpr auto limit = std::numeric_limits<uint64_t>::max();
		if (bytes > (limit - residual) / 1000)
			throw std::overflow_error("Trace request too large to pace");
		const uint64_t scaled = bytes * 1000 + residual;
		const uint64_t delay = scaled / rate;
		if (delay > limit - clock_ns)
			throw std::overflow_error("Paced trace exceeds simulator time range");
		clock_ns += delay;
		residual = scaled % rate;
	}

private:
	uint32_t rate;
	uint64_t clock_ns{0};
	uint64_t residual{0};
};
}
