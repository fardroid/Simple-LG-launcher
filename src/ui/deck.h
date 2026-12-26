// The order of a slideshow's pictures: as they are listed, or a shuffled deck, every picture once before any comes again and never
// the same one twice in a row.
#pragma once

#include <algorithm>
#include <random>
#include <string>
#include <vector>

class Deck {
public:
	void clear () { cards_.clear(); }
	/** A picture new to the slideshow comes before the others come again. */
	template <class Rng> void add (const std::string &file, Rng &rng) {
		if (!cards_.empty()) cards_.insert(cards_.begin() + rng() % (cards_.size() + 1), file);
	}
	/** The one after `last`; empty with no pictures. */
	template <class Rng> std::string next (const std::vector<std::string> &files, const std::string &last, bool shuffled, Rng &rng) {
		if (files.empty()) return "";
		if (!shuffled) {
			auto it = std::find(files.begin(), files.end(), last);
			return it == files.end() || it + 1 == files.end() ? files.front() : *(it + 1);
		}
		// (a picture taken off the TV since is not in it any more)
		cards_.erase(std::remove_if(cards_.begin(), cards_.end(), [&] (const std::string &c) { return std::find(files.begin(), files.end(), c) == files.end(); }), cards_.end());
		if (cards_.empty()) {
			cards_ = files;
			std::shuffle(cards_.begin(), cards_.end(), rng);
		}
		// the one on the screen may have come another way since (chosen on the phone, or in the list's order)
		if (cards_.size() > 1 && cards_.front() == last) std::swap(cards_[0], cards_[1 + rng() % (cards_.size() - 1)]);
		std::string out = cards_.front();
		cards_.erase(cards_.begin());
		if (out == last && files.size() > 1) return next(files, last, true, rng);          // it was the deck's only one left
		return out;
	}

private:
	std::vector<std::string> cards_;
};
