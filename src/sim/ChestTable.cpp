#include "ChestTable.h"

#include <gameMap.h>
#include <net/Protocol.h>

#include <algorithm>

namespace Sim {

	bool ChestTable::Build(const GameMap& map)
	{
		ids.clear();
		map.ForEachInteractable([&](const InteractableObject& object) {
			if (object.interactType == INTERACT_CHEST) { ids.push_back(object.id); }
		});
		std::sort(ids.begin(), ids.end());

		if (static_cast<int>(ids.size()) <= Net::kMaxChests) { return true; }
		ids.resize(static_cast<std::size_t>(Net::kMaxChests));
		return false;
	}

	int ChestTable::IndexOf(std::uint64_t chestId) const
	{
		const auto it = std::lower_bound(ids.begin(), ids.end(), chestId);
		return (it != ids.end() && *it == chestId) ? static_cast<int>(it - ids.begin()) : -1;
	}
}
