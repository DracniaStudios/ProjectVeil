#pragma once
#ifndef SAVE_ITEM_STACKS_JSON_H
#define SAVE_ITEM_STACKS_JSON_H

// Stacks of Items in a save, as [{ "Item": id, "Count": n }, ...]: a Chest's
// contents in the World save, the player's inventory in the Game save.

#include <sim/Items.h>

#include <nlohmann/json.hpp>

#include <vector>

namespace SaveSystem {

	inline nlohmann::json StacksToJson(const std::vector<Sim::ItemStack>& stacks)
	{
		nlohmann::json out = nlohmann::json::array();
		for (const Sim::ItemStack& stack : stacks) { out.push_back({ { "Item", stack.item }, { "Count", stack.count } }); }
		return out;
	}

	// Anything that isn't a stack is skipped. Unknown items and bad counts come
	// through as they are: Sim::Inventory::SetStacks drops them.
	inline std::vector<Sim::ItemStack> StacksFromJson(const nlohmann::json& in)
	{
		std::vector<Sim::ItemStack> stacks;
		if (!in.is_array()) { return stacks; }
		for (const nlohmann::json& stack : in)
		{
			if (stack.is_object()) { stacks.push_back({ stack.value("Item", -1), stack.value("Count", 0) }); }
		}
		return stacks;
	}
}

#endif
