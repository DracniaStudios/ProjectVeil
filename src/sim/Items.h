#pragma once
#ifndef SIM_ITEMS_H
#define SIM_ITEMS_H

// Items, stacks and inventories (CONTEXT.md: Item, Inventory, Chest, Trade).
//
// An Item is known only by its ItemId: two of the same id are the same thing,
// so they stack. Every inventory, Chest and Trade offer holds Stacks of
// {ItemId, count}, at most an item's maxStack in one stack. Plain data with no
// engine type, so the protocol and the server share it.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace Sim {

	// Wire values: never renumber, only append (a Snapshot carries them)
	enum ItemId : int {
		ITEM_ARTIFACT_0 = 0, // the Artifact, one id per tier: its tier is its id
		ITEM_ARTIFACT_1,
		ITEM_ARTIFACT_2,
		ITEM_ARTIFACT_3,
		ITEM_ARTIFACT_4,
		ITEM_ARTIFACT_5,
		ITEM_BATTERY,
		ITEM_BANDAGE,
		ITEM_KEY,
		ITEM_COIN,
		ITEM_COUNT
	};

	inline constexpr int kArtifactTiers = 6;
	inline constexpr int kMaxStackSize = 99;     // no item stacks higher (the wire's limit)
	inline constexpr int kInventorySlots = 12;   // stacks a player or a Chest holds
	inline constexpr int kTradeSlots = 6;        // stacks one side of a Trade offers
	inline constexpr int kMaxOfferCount = kMaxStackSize * kInventorySlots; // the most of one item a whole inventory holds

	struct ItemDef
	{
		const char* name = "";
		const char* model = "";            // asset name; empty draws a coloured cube
		int maxStack = 1;
		std::uint8_t r = 255, g = 255, b = 255; // the cube's colour, with no model
	};

	inline constexpr bool IsValidItem(int id) { return id >= 0 && id < ITEM_COUNT; }
	inline constexpr bool IsArtifact(int id) { return id >= ITEM_ARTIFACT_0 && id <= ITEM_ARTIFACT_5; }
	inline constexpr int ArtifactItemForTier(int tier) { return ITEM_ARTIFACT_0 + tier; }

	// The item's definition; an invalid id gets a nameless placeholder
	const ItemDef& GetItemDef(int id);

	// Its display name, "Unknown" for an invalid id
	const char* ItemName(int id);

	struct ItemStack
	{
		int item = 0;
		int count = 0;

		bool operator==(const ItemStack&) const = default;
	};

	/**
	 * Stacks of items, at most `capacity` of them. A player's inventory and a
	 * Chest are both one. Adding fills the stacks of that item already there
	 * before starting new ones; removing takes from the last stack first. Empty
	 * stacks never stay: a stack that reaches 0 is gone.
	 */
	class Inventory
	{
	public:
		explicit Inventory(int capacity = kInventorySlots) : capacity(capacity) {}

		// Adds up to `count` of an item and returns how many didn't fit
		int Add(int item, int count);

		// How many of `count` would fit, without adding them
		int RoomFor(int item, int count) const;

		// Removes up to `count` of an item and returns how many were removed
		int Remove(int item, int count);

		// Every one of an item, across its stacks
		int Count(int item) const;
		bool Has(int item, int count = 1) const { return Count(item) >= count; }

		void Clear() { stacks.clear(); }
		bool Empty() const { return stacks.empty(); }
		int Capacity() const { return capacity; }
		int StackCount() const { return static_cast<int>(stacks.size()); }
		const std::vector<ItemStack>& Stacks() const { return stacks; }

		// Replaces every stack, for a client applying the server's state and for
		// loading. Invalid items and counts are dropped, and stacks past the
		// capacity are cut.
		void SetStacks(const std::vector<ItemStack>& from);

		bool operator==(const Inventory& other) const { return stacks == other.stacks; }

	private:
		int capacity = kInventorySlots;
		std::vector<ItemStack> stacks;
	};

	// Moves up to `count` of an item from one inventory to another: as much as
	// `from` holds and `to` has room for. Returns how many moved.
	int Transfer(Inventory& from, Inventory& to, int item, int count);

	// Two offers change hands, all or nothing: `a` gives `aGives` to `b`, and `b`
	// gives `bGives` to `a`. Worked out whole on copies first; false, with neither
	// inventory changed, when either lacks what it gives or has no room for what
	// it gets.
	bool TrySwap(Inventory& a, const std::vector<ItemStack>& aGives, Inventory& b, const std::vector<ItemStack>& bGives);

	/**
	 * One player's side of a Trade (CONTEXT.md). A player asks a partner; the
	 * Trade is open once each has asked the other. Each side offers stacks; any
	 * change to either offer takes both acceptances back, and the swap happens
	 * on the server the tick the second side accepts.
	 */
	struct TradeState
	{
		int partner = -1;      // the Slot asked, or -1 for no Trade
		bool accepted = false;
		std::vector<ItemStack> offer; // one stack per item, at most kTradeSlots

		// How many of an item this side offers
		int Offered(int item) const;

		void Clear() { partner = -1; accepted = false; offer.clear(); }
		bool operator==(const TradeState&) const = default;
	};

	// What a client asks of items: its inventory, a Chest or a Trade. The Slot is
	// the connection's (P-5), never part of the request.
	enum class ItemAction : std::uint8_t {
		Drop,        // item, count: out of the inventory, into the world in front of the player
		ChestPut,    // item, count: into the open Chest
		ChestTake,   // item, count: out of the open Chest
		ChestClose,
		TradeAsk,    // target: the Slot to trade with (asking back opens the Trade)
		TradeOffer,  // item, count: this side now offers `count` of item (0 takes it back)
		TradeAccept,
		TradeCancel,
		Count
	};

	struct ItemRequest
	{
		ItemAction action = ItemAction::Drop;
		int item = 0;
		int count = 0;
		int target = 0;
	};

	const char* ItemActionName(ItemAction action);
}

#endif
