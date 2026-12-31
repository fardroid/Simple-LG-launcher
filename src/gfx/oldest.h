// What to let go of a cache that got too big: the entries used longest ago.
#pragma once

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

/** `entries`: when each was used last (a growing number) and its size. The entries used before the number given back have to go for
 *  the rest to be at most `most` in all (0: none has to). */
inline unsigned oldest_to_drop (std::vector<std::pair<unsigned, size_t>> entries, size_t most) {
	std::sort(entries.begin(), entries.end(), [] (const auto &a, const auto &b) { return a.first > b.first; });
	size_t sum = 0;
	for (auto &e : entries) {
		sum += e.second;
		if (sum > most) return e.first + 1;
	}
	return 0;
}
