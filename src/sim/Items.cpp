#include "Items.h"

#include <algorithm>

namespace Sim {

	namespace {
		constexpr std::array<ItemDef, ITEM_COUNT> kItems = { {
			{ "Artifact I",   "RubixCube0", 1 },
			{ "Artifact II",  "RubixCube1", 1 },
			{ "Artifact III", "RubixCube2", 1 },
			{ "Artifact IV",  "RubixCube3", 1 },
			{ "Artifact V",   "RubixCube4", 1 },
			{ "Artifact VI",  "RubixCube5", 1 },
			{ "Battery",      "", 10, 230, 200, 60 },
			{ "Bandage",      "", 5, 235, 235, 225 },
			{ "Old Key",      "", 1, 180, 140, 70 },
			{ "Coin",         "", kMaxStackSize, 250, 210, 40 },
		} };

		constexpr ItemDef kUnknown = { "Unknown", "", 1, 255, 0, 255 };

		static_assert(kArtifactTiers == ITEM_ARTIFACT_5 - ITEM_ARTIFACT_0 + 1, "one Artifact item per tier");
		static_assert(std::all_of(kItems.begin(), kItems.end(), [](const ItemDef& d) { return d.maxStack >= 1 && d.maxStack <= kMaxStackSize; }),
			"every stack fits on the wire");
	}

	const ItemDef& GetItemDef(int id) { return IsValidItem(id) ? kItems[static_cast<std::size_t>(id)] : kUnknown; }

	const char* ItemName(int id) { return GetItemDef(id).name; }

	int Inventory::RoomFor(int item, int count) const
	{
		if (!IsValidItem(item) || count <= 0) { return 0; }
		const int maxStack = GetItemDef(item).maxStack;

		int room = 0;
		for (const ItemStack& stack : stacks)
		{
			if (stack.item == item) { room += maxStack - stack.count; }
		}
		room += (capacity - StackCount()) * maxStack;
		return std::min(room, count);
	}

	int Inventory::Add(int item, int count)
	{
		if (!IsValidItem(item) || count <= 0) { return std::max(count, 0); }
		const int maxStack = GetItemDef(item).maxStack;

		for (ItemStack& stack : stacks)
		{
			if (count == 0) { break; }
			if (stack.item != item) { continue; }
			const int moved = std::min(count, maxStack - stack.count);
			stack.count += moved;
			count -= moved;
		}
		while (count > 0 && StackCount() < capacity)
		{
			const int moved = std::min(count, maxStack);
			stacks.push_back({ item, moved });
			count -= moved;
		}
		return count;
	}

	int Inventory::Remove(int item, int count)
	{
		if (count <= 0) { return 0; }
		int removed = 0;
		for (auto it = stacks.rbegin(); it != stacks.rend() && removed < count; ++it)
		{
			if (it->item != item) { continue; }
			const int taken = std::min(count - removed, it->count);
			it->count -= taken;
			removed += taken;
		}
		std::erase_if(stacks, [](const ItemStack& stack) { return stack.count <= 0; });
		return removed;
	}

	int Inventory::Count(int item) const
	{
		int total = 0;
		for (const ItemStack& stack : stacks) { if (stack.item == item) { total += stack.count; } }
		return total;
	}

	void Inventory::SetStacks(const std::vector<ItemStack>& from)
	{
		stacks.clear();
		for (const ItemStack& stack : from)
		{
			if (StackCount() >= capacity) { break; }
			if (!IsValidItem(stack.item) || stack.count <= 0) { continue; }
			stacks.push_back({ stack.item, std::min(stack.count, GetItemDef(stack.item).maxStack) });
		}
	}

	int Transfer(Inventory& from, Inventory& to, int item, int count)
	{
		if (!IsValidItem(item) || count <= 0) { return 0; }
		const int moved = to.RoomFor(item, std::min(count, from.Count(item)));
		if (moved <= 0) { return 0; }
		from.Remove(item, moved);
		to.Add(item, moved);
		return moved;
	}

	bool TrySwap(Inventory& a, const std::vector<ItemStack>& aGives, Inventory& b, const std::vector<ItemStack>& bGives)
	{
		// Everything given leaves before anything arrives, so a stack given away
		// makes room for one received
		Inventory aAfter = a;
		Inventory bAfter = b;
		bool fits = true;
		for (const ItemStack& stack : aGives) { fits = fits && aAfter.Remove(stack.item, stack.count) == stack.count; }
		for (const ItemStack& stack : bGives) { fits = fits && bAfter.Remove(stack.item, stack.count) == stack.count; }
		for (const ItemStack& stack : bGives) { fits = fits && aAfter.Add(stack.item, stack.count) == 0; }
		for (const ItemStack& stack : aGives) { fits = fits && bAfter.Add(stack.item, stack.count) == 0; }
		if (!fits) { return false; }

		a = std::move(aAfter);
		b = std::move(bAfter);
		return true;
	}

	int TradeState::Offered(int item) const
	{
		for (const ItemStack& stack : offer) { if (stack.item == item) { return stack.count; } }
		return 0;
	}

	const char* ItemActionName(ItemAction action)
	{
		switch (action)
		{
		case ItemAction::Drop:        return "Drop";
		case ItemAction::ChestPut:    return "ChestPut";
		case ItemAction::ChestTake:   return "ChestTake";
		case ItemAction::ChestClose:  return "ChestClose";
		case ItemAction::TradeAsk:    return "TradeAsk";
		case ItemAction::TradeOffer:  return "TradeOffer";
		case ItemAction::TradeAccept: return "TradeAccept";
		case ItemAction::TradeCancel: return "TradeCancel";
		default:                      return "Unknown";
		}
	}
}
