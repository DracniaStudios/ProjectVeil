// The Scene's Items: pickups, drops, Chests and Trades (CONTEXT.md). The
// server's half: every change here runs inside a tick on the server, and a
// joined client is told the result by the item state (Net::ItemStateMsg). How
// items move is Sim's (sim/Items.h); this finds the players, Chests and
// pickups the moves apply to.

#include "Scene.h"

#include <net/Protocol.h>

#include <algorithm>
#include <cmath>
#include <iostream>

namespace SceneManagement {

	namespace {
		constexpr float kDropDistance = 1.2f; // in front of the player

		float PlanarDistance(Vector3 a, Vector3 b) { return Vector2Distance(Vector2{ a.x, a.z }, Vector2{ b.x, b.z }); }

		// What's offered can't be more than what's carried: an offer the inventory
		// no longer covers shrinks, and both sides' acceptances are taken back. Run
		// after every change to an inventory.
		void ClampOffer(Scene& scene, Player& player)
		{
			bool changed = false;
			for (Sim::ItemStack& stack : player.trade.offer)
			{
				const int held = player.inventory.Count(stack.item);
				if (stack.count > held) { stack.count = held; changed = true; }
			}
			std::erase_if(player.trade.offer, [](const Sim::ItemStack& stack) { return stack.count <= 0; });
			if (!changed) { return; }

			player.trade.accepted = false;
			if (Player* partner = scene.PlayerInSlot(player.trade.partner)) { partner->trade.accepted = false; }
		}

		// A Trade's end: the offer stays, ready for the next ask; only what it
		// was agreed with goes
		void EndTrade(Player& player)
		{
			player.trade.partner = -1;
			player.trade.accepted = false;
		}
	}

	bool Scene::GiveArtifact(Player& player, int tier)
	{
		tier = std::clamp(std::max(player.ArtifactTier(), tier), 0, Sim::kArtifactTiers - 1);
		const int artifactItem = Sim::ArtifactItemForTier(tier);
		if (player.inventory.Has(artifactItem)) { return true; }

		// The new tier takes the place of any lower one
		Sim::Inventory upgraded = player.inventory;
		for (int lower = 0; lower < tier; ++lower) { upgraded.Remove(Sim::ArtifactItemForTier(lower), Sim::kMaxStackSize); }
		if (upgraded.Add(artifactItem, 1) != 0)
		{
			std::cout << "[Items] Slot " << Sim::SlotForPlayerId(player.id) << " has no room for the Artifact\n";
			return false;
		}

		player.inventory = upgraded;
		ClampOffer(*this, player);
		return true;
	}

	int Scene::PickUpItem(Player& player, InteractableObject& item)
	{
		if (item.interactType != INTERACT_ITEM || !item.isInteractable || item.pendingDestroy) { return 0; }
		if (!Sim::IsValidItem(item.ItemId()))
		{
			std::cerr << "[Items] " << item.name << " (" << item.id << ") holds no item this build knows (" << item.ItemId() << ")\n";
			return 0;
		}

		const int count = item.ItemCount();
		const int taken = count - player.inventory.Add(item.ItemId(), count);
		std::cout << "[Items] Slot " << Sim::SlotForPlayerId(player.id) << " picked up " << taken << " of " << count << " "
			<< Sim::ItemName(item.ItemId()) << "\n";
		if (taken <= 0) { return 0; }

		if (taken == count)
		{
			// Removed at the end of the frame: this runs inside the Item's own onInteract
			item.isInteractable = false;
			item.Destroy();
		}
		else
		{
			item.activator = count - taken;
		}

		ClampOffer(*this, player);
		return taken;
	}

	InteractableObject* Scene::DropItem(int slot, int item, int count)
	{
		Player* player = PlayerInSlot(slot);
		if (player == nullptr || !player->isEnabled || !Sim::IsValidItem(item) || count <= 0) { return nullptr; }
		// One stack at a time, so a dropped Item is never more than one stack
		if (count > Sim::GetItemDef(item).maxStack || !player->inventory.Has(item, count)) { return nullptr; }

		// On the floor in front of the player, along the look's ground direction
		InteractableObject* laid = LayItem(*player, item, count, PlayerCamera::LookDirection(player->lookYaw, 0.0f));
		if (laid == nullptr) { return nullptr; }

		player->inventory.Remove(item, count);
		ClampOffer(*this, *player);
		std::cout << "[Items] Slot " << slot << " dropped " << count << " " << Sim::ItemName(item) << " (" << laid->id << ")\n";
		return laid;
	}

	int Scene::DroppedItemCount() const
	{
		int dropped = 0;
		gameMap.ForEachInteractable([&](const InteractableObject& object) {
			if (object.dropped && !object.pendingDestroy) { ++dropped; }
		});
		return dropped;
	}

	InteractableObject* Scene::LayItem(const Player& player, int item, int count, Vector3 direction)
	{
		const int dropped = DroppedItemCount();
		if (dropped >= Net::kMaxDrops)
		{
			std::cout << "[Items] Can't lay " << Sim::ItemName(item) << ": the world already holds " << dropped << " dropped Items\n";
			return nullptr;
		}

		// On the floor, kDropDistance from the player along `direction`
		Vector3 at = Vector3Add(player.getPosition(), Vector3Scale(direction, kDropDistance));
		at.y = player.rigidBody3D.broadPhaseBox.min.y + InteractableObject::DroppedItemScale(item) * 0.5f;
		return gameMap.SpawnInteractable(InteractableObject::MakeDroppedItem(item, count, at));
	}

	int Scene::DropEverything(int slot)
	{
		Player* player = PlayerInSlot(slot);
		if (player == nullptr) { return 0; }

		// Every stack on the floor around where the player stood, evenly spaced, so
		// none lies on another. A stack past the world's limit of dropped Items is
		// lost: a client couldn't be told about it.
		const std::vector<Sim::ItemStack> stacks = player->inventory.Stacks();
		int laid = 0;
		for (std::size_t i = 0; i < stacks.size(); ++i)
		{
			const float angle = 2.0f * PI * static_cast<float>(i) / static_cast<float>(stacks.size());
			const Vector3 direction = { std::sin(angle), 0.0f, std::cos(angle) };
			if (LayItem(*player, stacks[i].item, stacks[i].count, direction) != nullptr) { ++laid; }
			else { std::cerr << "[Items] Slot " << slot << " left; " << stacks[i].count << " " << Sim::ItemName(stacks[i].item) << " didn't fit in the world and are lost\n"; }
		}

		ClearItems(slot);
		if (laid > 0) { std::cout << "[Items] Slot " << slot << " left and dropped " << laid << " stack(s)\n"; }
		return laid;
	}

	void Scene::ClearItems(int slot)
	{
		Player* player = PlayerInSlot(slot);
		if (player == nullptr) { return; }

		CancelTrade(slot);
		player->trade.Clear();
		player->inventory.Clear();
		player->openChest = -1;
	}

	int Scene::ChestIndexOf(std::uint64_t chestId)
	{
		int index = chests.IndexOf(chestId);
		if (index < 0)
		{
			chests.Build(gameMap);
			index = chests.IndexOf(chestId);
		}
		return index;
	}

	InteractableObject* Scene::ChestAt(int index)
	{
		if (!chests.IsValidIndex(index)) { return nullptr; }
		InteractableObject* chest = gameMap.FindInteractable(chests.IdAt(index));
		return (chest != nullptr && chest->interactType == INTERACT_CHEST) ? chest : nullptr;
	}

	bool Scene::OpenChest(int slot, int index)
	{
		Player* player = PlayerInSlot(slot);
		InteractableObject* chest = ChestAt(index);
		if (player == nullptr || !player->isEnabled || chest == nullptr || !chest->isEnabled)
		{
			std::cout << "[Items] Slot " << slot << " can't open Chest " << index << "\n";
			return false;
		}
		if (PlanarDistance(player->getPosition(), chest->getPosition()) > kChestReach)
		{
			std::cout << "[Items] Slot " << slot << " is too far from Chest " << index << "\n";
			return false;
		}
		player->openChest = index;
		std::cout << "[Items] Slot " << slot << " opened Chest " << index << " (" << chest->id << ")\n";
		return true;
	}

	void Scene::CloseChest(int slot)
	{
		if (Player* player = PlayerInSlot(slot)) { player->openChest = -1; }
	}

	int Scene::PutInChest(int slot, int item, int count)
	{
		Player* player = PlayerInSlot(slot);
		InteractableObject* chest = player != nullptr ? ChestAt(player->openChest) : nullptr;
		if (chest == nullptr) { return 0; }

		const int moved = Sim::Transfer(player->inventory, chest->items, item, count);
		ClampOffer(*this, *player);
		return moved;
	}

	int Scene::TakeFromChest(int slot, int item, int count)
	{
		Player* player = PlayerInSlot(slot);
		InteractableObject* chest = player != nullptr ? ChestAt(player->openChest) : nullptr;
		if (chest == nullptr) { return 0; }

		const int moved = Sim::Transfer(chest->items, player->inventory, item, count);
		ClampOffer(*this, *player);
		return moved;
	}

	bool Scene::TradeOpen(int slot) const
	{
		const Player* player = PlayerInSlot(slot);
		if (player == nullptr) { return false; }
		const Player* partner = PlayerInSlot(player->trade.partner);
		return partner != nullptr && partner->trade.partner == slot;
	}

	bool Scene::TradeAskWaiting(int asker, int asked) const
	{
		const Player* player = PlayerInSlot(asker);
		return asker != asked && player != nullptr && player->trade.partner == asked && !TradeOpen(asker);
	}

	int Scene::TradeAskFrom(int slot) const
	{
		for (int other = 0; other < Sim::kMaxPlayers; ++other)
		{
			if (TradeAskWaiting(other, slot)) { return other; }
		}
		return -1;
	}

	bool Scene::AskTrade(int slot, int partnerSlot)
	{
		Player* player = PlayerInSlot(slot);
		Player* partner = PlayerInSlot(partnerSlot);
		if (player == nullptr || partner == nullptr || slot == partnerSlot) { return false; }
		if (player->trade.partner == partnerSlot) { return true; } // asking twice changes nothing

		if (TradeOpen(slot) || TradeOpen(partnerSlot))
		{
			std::cout << "[Trade] Slot " << slot << " can't ask Slot " << partnerSlot << ": one of them is already trading\n";
			return false;
		}

		// A new ask replaces an unanswered one. The offer made so far goes with it.
		player->trade.partner = partnerSlot;
		player->trade.accepted = false;

		if (partner->trade.partner == slot)
		{
			partner->trade.accepted = false;
			std::cout << "[Trade] Slots " << partnerSlot << " and " << slot << " are trading\n";
		}
		else
		{
			std::cout << "[Trade] Slot " << slot << " asked Slot " << partnerSlot << " to trade\n";
		}
		return true;
	}

	bool Scene::SetTradeOffer(int slot, int item, int count)
	{
		// An offer can be made before asking anyone, and while waiting for an answer
		Player* found = PlayerInSlot(slot);
		if (found == nullptr || !Sim::IsValidItem(item)) { return false; }
		Player& player = *found;

		const int held = std::min(player.inventory.Count(item), Sim::kMaxOfferCount);
		if (count > 0 && held == 0) { return false; } // nothing of it to offer
		count = std::clamp(count, 0, held);
		auto it = std::find_if(player.trade.offer.begin(), player.trade.offer.end(), [&](const Sim::ItemStack& s) { return s.item == item; });
		const int before = it != player.trade.offer.end() ? it->count : 0;
		if (count == before) { return true; }

		if (count == 0) { player.trade.offer.erase(it); }
		else if (it != player.trade.offer.end()) { it->count = count; }
		else if (static_cast<int>(player.trade.offer.size()) >= Sim::kTradeSlots) { return false; }
		else { player.trade.offer.push_back({ item, count }); }

		// Whatever was accepted was a different offer
		player.trade.accepted = false;
		if (TradeOpen(slot)) { PlayerInSlot(player.trade.partner)->trade.accepted = false; }
		return true;
	}

	bool Scene::AcceptTrade(int slot)
	{
		if (!TradeOpen(slot)) { return false; }
		Player& player = *PlayerInSlot(slot);
		const int partnerSlot = player.trade.partner;
		Player& partner = *PlayerInSlot(partnerSlot);

		player.trade.accepted = true;
		if (!partner.trade.accepted) { return false; }

		// Both accepted: the offers change hands whole, or not at all
		if (!Sim::TrySwap(player.inventory, player.trade.offer, partner.inventory, partner.trade.offer))
		{
			std::cout << "[Trade] Slots " << slot << " and " << partnerSlot << " can't swap: an offer is missing or an inventory is full\n";
			player.trade.accepted = false;
			partner.trade.accepted = false;
			return false;
		}

		player.trade.Clear();
		partner.trade.Clear();
		std::cout << "[Trade] Slots " << slot << " and " << partnerSlot << " traded\n";
		return true;
	}

	void Scene::CancelTrade(int slot)
	{
		Player* player = PlayerInSlot(slot);
		if (player != nullptr && player->trade.partner >= 0)
		{
			std::cout << "[Trade] Slot " << slot << " ended its Trade with Slot " << player->trade.partner << "\n";
			EndTrade(*player);
		}

		// Whoever asked this Slot, or was trading with it, is turned down
		ForEachPlayer([&](int, Player& other) {
			if (other.trade.partner == slot) { EndTrade(other); }
		});
	}

	void Scene::HandleItemRequest(int slot, const Sim::ItemRequest& request)
	{
		switch (request.action)
		{
		case Sim::ItemAction::Drop:        DropItem(slot, request.item, request.count); break;
		case Sim::ItemAction::ChestPut:    PutInChest(slot, request.item, request.count); break;
		case Sim::ItemAction::ChestTake:   TakeFromChest(slot, request.item, request.count); break;
		case Sim::ItemAction::ChestClose:  CloseChest(slot); break;
		case Sim::ItemAction::TradeAsk:    AskTrade(slot, request.target); break;
		case Sim::ItemAction::TradeOffer:  SetTradeOffer(slot, request.item, request.count); break;
		case Sim::ItemAction::TradeAccept: AcceptTrade(slot); break;
		case Sim::ItemAction::TradeCancel: CancelTrade(slot); break;
		default: break;
		}
	}

	void Scene::UpdateItemReach()
	{
		ForEachPlayer([&](int slot, Player& player) {
			if (player.openChest >= 0)
			{
				const InteractableObject* chest = ChestAt(player.openChest);
				if (chest == nullptr || !chest->isEnabled || !player.isEnabled
					|| PlanarDistance(player.getPosition(), chest->getPosition()) > kChestReach)
				{
					player.openChest = -1;
				}
			}

			if (player.trade.partner >= 0 && PlayerInSlot(player.trade.partner) == nullptr)
			{
				std::cout << "[Trade] Slot " << slot << "'s partner left\n";
				EndTrade(player);
			}
		});
	}
}
