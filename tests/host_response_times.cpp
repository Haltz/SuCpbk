#include "../src/host/Host_Response_Times.h"
#include <cassert>
#include <cstdio>

using Host_Components::Sorted_Response_Times;

int main()
{
	std::vector<uint64_t> empty;
	assert(Sorted_Response_Times(empty).cdf_us() == "0,0;");

	std::vector<uint64_t> ties{1999, 1001, 1001, 1001, 1001};
	Sorted_Response_Times small(ties);
	assert(small.percentile_ns(8000) == 1001);
	assert(small.percentile_ns(8001) == 1999);
	assert(small.percentile_ns(9990) == 1999);
	// Both durations used to share a microsecond bucket. Check F(1.001 us)=4/5.
	std::istringstream cdf(small.cdf_us());
	double latency, probability;
	char comma, semicolon;
	cdf >> latency >> comma >> probability >> semicolon;
	assert(comma == ',' && semicolon == ';' && latency == 1.001 && probability == 0.8);
	cdf >> latency >> comma >> probability >> semicolon;
	assert(latency == 1.999 && probability == 1 && cdf.peek() == EOF);

	std::vector<uint64_t> sequence;
	for (unsigned ns = 10001; ns != 0; --ns)
		sequence.push_back(ns);
	Sorted_Response_Times long_run(sequence);
	assert(long_run.percentile_ns(9000) == 9001);
	assert(long_run.percentile_ns(9500) == 9501);
	assert(long_run.percentile_ns(9900) == 9901);
	assert(long_run.percentile_ns(9990) == 9991);
	assert(long_run.percentile_ns(9999) == 10000);
	assert(long_run.percentile_ns(10000) == 10001);

	// Repeated reporting must not lose counts; later completions remain visible.
	ties.push_back(0);
	assert(Sorted_Response_Times(ties).percentile_ns(1) == 0);
}
