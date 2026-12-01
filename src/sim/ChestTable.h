#pragma once
#ifndef SIM_CHEST_TABLE_H
#define SIM_CHEST_TABLE_H

// The Chests of a World save (CONTEXT.md: Chest), as StationTable holds its Task
// stations: built at load from the authored Chests, sorted by id, on Host and
// client alike, so the wire names a Chest by its index here (Player::openChest,
// Net::ItemStateMsg). At most Net::kMaxChests.

#include <cstdint>
#include <vector>

struct GameMap;

namespace Sim {

	class ChestTable
	{
	public:
		// Builds the table from a map's Chests, sorted by id. False when the map
		// has more than the protocol carries (Net::kMaxChests, rule P-3): only the
		// first ones are kept.
		bool Build(const GameMap& map);

		int Count() const { return static_cast<int>(ids.size()); }
		bool IsValidIndex(int index) const { return index >= 0 && index < Count(); }
		std::uint64_t IdAt(int index) const { return ids[static_cast<std::size_t>(index)]; }

		// The index of a Chest id, or -1
		int IndexOf(std::uint64_t chestId) const;

	private:
		std::vector<std::uint64_t> ids;
	};
}

#endif
