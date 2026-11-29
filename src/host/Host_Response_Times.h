#pragma once

#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace Host_Components
{
	// Build the report only after collection. Each completed host I/O occupies one slot.
	class Sorted_Response_Times
	{
	public:
		explicit Sorted_Response_Times(std::vector<uint64_t>& samples) : samples(samples)
		{
			std::sort(samples.begin(), samples.end());
		}

		// Probability in basis points (9900 = P99). Use integer arithmetic for ceil(N*p).
		uint64_t percentile_ns(unsigned basis_points) const
		{
			if (samples.empty() || basis_points == 0 || basis_points > 10000)
				throw std::invalid_argument("Percentile requires samples and a probability in (0, 1]");
			const uint64_t n = samples.size();
			const uint64_t rank = n / 10000 * basis_points + (n % 10000 * basis_points + 9999) / 10000;
			return samples[rank - 1];
		}

		// Preserve the latency-in-microseconds, cumulative-probability format.
		std::string cdf_us() const
		{
			if (samples.empty())
				return "0,0;";

			std::ostringstream out;
			out << std::setprecision(std::numeric_limits<double>::max_digits10);
			auto next = samples.begin();
			auto append = [&](uint64_t ns) {
				if (next == samples.end() || ns < *next)
					return; // Already emitted this latency and all samples tied at it.
				next = std::upper_bound(next, samples.end(), ns);
				out << ns / 1000 << '.' << std::setfill('0') << std::setw(3) << ns % 1000
				    << ',' << static_cast<double>(next - samples.begin()) / samples.size() << ';';
			};
			append(samples.front());
			for (unsigned bp = 100; bp <= 9900; bp += 100)
				append(percentile_ns(bp));
			append(percentile_ns(9990));
			append(percentile_ns(9999));
			append(samples.back());
			return out.str();
		}

	private:
		const std::vector<uint64_t>& samples;
	};
}
