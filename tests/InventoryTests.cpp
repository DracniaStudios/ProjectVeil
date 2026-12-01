/**
 * Items, inventories, Chests and Trades (CONTEXT.md), on the server's side.
 *
 * Links veil_sim and nothing else, like the headless simulation test: every
 * rule here is the server's, so none of it may need a window.
 *
 *   Inventory  stacks fill to an item's maxStack before new ones start; what
 *              doesn't fit is handed back; removing takes from the last stack.
 *   Artifact   is an Item: an Unlock gives it, a higher tier replaces a lower,
 *              dropping it takes the held artifact and the tier away, picking it
 *              back up returns them.
 *   Drops      only what is carried, one stack at a time, picked up by anyone.
 *   Chests     open only within reach; items move as far as there is room; a
 *              player who walks away has it closed; contents survive a save.
 *   Trades     open once both ask; any offer change takes both acceptances
 *              back; the swap is all or nothing; a partner leaving ends it.
 *   Wipe       a Full wipe empties every inventory and ends every Trade.
 */

#include <raylib.h>   // types and inline math only

#include <Scene.h>
#include <sim/Items.h>
#include <net/Protocol.h>

#include <cstdio>
#include <string>
#include <vector>

#include "ItemTestScenes.h"

static int g_failures = 0;
static int g_checks = 0;

static void Check(bool condition, const std::string& what)
{
	++g_checks;
	if (!condition)
	{
		++g_failures;
		std::printf("  FAIL  %s\n", what.c_str());
	}
}

// Two players on nothing, standing still, and a Chest of 3 batteries in front of them
static SceneManagement::Scene* ItemScene()
{
	SceneManagement::Scene* scene = ChestRoom(Sim::ITEM_BATTERY, 3);
	Player* second = scene->AddPlayer(1);
	second->rigidBody3D.SetGravity(0, 0, 0);
	second->rigidBody3D.SyncBroadPhaseBox();
	return scene;
}

static void TestInventoryStacks()
{
	std::printf("Inventory: stacks, room and removal\n");
	Sim::Inventory inventory(3);

	Check(inventory.Add(Sim::ITEM_BATTERY, 15) == 0, "15 batteries fit in two stacks of 10");
	Check(inventory.StackCount() == 2 && inventory.Count(Sim::ITEM_BATTERY) == 15, "as 10 + 5");
	Check(inventory.Add(Sim::ITEM_BATTERY, 3) == 0 && inventory.StackCount() == 2, "3 more top up the second stack");
	Check(inventory.RoomFor(Sim::ITEM_BATTERY, 100) == 12, "room for 2 more in the second stack and 10 in the empty one");
	Check(inventory.Add(Sim::ITEM_KEY, 1) == 0 && inventory.Add(Sim::ITEM_KEY, 1) == 1, "a key fills the last stack; a second doesn't fit");
	Check(inventory.Add(Sim::ITEM_BATTERY, 5) == 3, "2 batteries fit, 3 come back");

	Check(inventory.Remove(Sim::ITEM_BATTERY, 15) == 15 && inventory.Count(Sim::ITEM_BATTERY) == 5, "removing 15 leaves 5");
	Check(inventory.StackCount() == 2, "and the emptied stack is gone");
	Check(inventory.Remove(Sim::ITEM_COIN, 4) == 0, "removing what isn't there removes nothing");

	Check(inventory.Add(-1, 3) == 3 && inventory.Add(Sim::ITEM_COUNT, 1) == 1, "an unknown item never goes in");

	Sim::Inventory loaded;
	loaded.SetStacks({ { Sim::ITEM_COIN, 50 }, { 999, 1 }, { Sim::ITEM_KEY, 0 }, { Sim::ITEM_KEY, 7 } });
	Check(loaded.StackCount() == 2 && loaded.Count(Sim::ITEM_COIN) == 50 && loaded.Count(Sim::ITEM_KEY) == 1,
		"SetStacks drops unknown items and empty stacks, and cuts a stack to its maxStack");

	// Transfer: as much as one holds and the other has room for
	Sim::Inventory from(2), to(1);
	from.Add(Sim::ITEM_BATTERY, 14);
	to.Add(Sim::ITEM_BATTERY, 7);
	Check(Sim::Transfer(from, to, Sim::ITEM_BATTERY, 9) == 3 && from.Count(Sim::ITEM_BATTERY) == 11 && to.Count(Sim::ITEM_BATTERY) == 10,
		"Transfer moves only what the other side has room for");
	Check(Sim::Transfer(from, to, Sim::ITEM_COIN, 5) == 0 && Sim::Transfer(from, to, Sim::ITEM_BATTERY, 0) == 0, "and nothing that isn't held, or none");

	// TrySwap: whole or not at all; what is given makes room for what comes back
	Sim::Inventory a(1), b(1);
	a.Add(Sim::ITEM_KEY, 1);
	b.Add(Sim::ITEM_COIN, 30);
	Check(Sim::TrySwap(a, { { Sim::ITEM_KEY, 1 } }, b, { { Sim::ITEM_COIN, 30 } }) && a.Count(Sim::ITEM_COIN) == 30 && b.Has(Sim::ITEM_KEY),
		"a swap between two full one-stack inventories fits: each stack leaves before the other arrives");
	const Sim::Inventory before = a;
	Check(!Sim::TrySwap(a, { { Sim::ITEM_COIN, 31 } }, b, {}) && a == before, "a swap of more than is held changes nothing");
}

static void TestArtifactIsAnItem()
{
	std::printf("Artifact: given, upgraded, dropped and picked back up as an Item\n");
	SceneManagement::Scene* scene = ItemScene();
	Player& player = *scene->PlayerInSlot(0);

	Check(scene->GiveArtifact(player, 1) && player.inventory.Has(Sim::ITEM_ARTIFACT_1), "an Unlock of tier 1 gives Artifact II");
	Check(player.ArtifactTier() == 1, "and the player's tier is 1");
	player.UpdateArtifact(*scene, 0.0f);
	Check(player.artifact.has_value(), "which it holds once its artifact is updated");

	Check(scene->GiveArtifact(player, 3) && player.inventory.Has(Sim::ITEM_ARTIFACT_3), "tier 3 gives Artifact IV");
	Check(!player.inventory.Has(Sim::ITEM_ARTIFACT_1) && player.inventory.StackCount() == 1, "in place of Artifact II");
	Check(player.ArtifactTier() == 3, "and the tier follows");
	Check(scene->GiveArtifact(player, 0) && player.inventory.Has(Sim::ITEM_ARTIFACT_3) && player.ArtifactTier() == 3, "a lower Unlock changes nothing");

	InteractableObject* dropped = scene->DropItem(0, Sim::ITEM_ARTIFACT_3, 1);
	Check(dropped != nullptr && dropped->dropped && dropped->ItemId() == Sim::ITEM_ARTIFACT_3, "dropping it lays Artifact IV in the world");
	Check(player.ArtifactTier() == -1, "and the player no longer has its tier");
	player.UpdateArtifact(*scene, 0.0f);
	Check(!player.artifact.has_value() && player.artifactMode == 0, "nor holds it");

	Player& other = *scene->PlayerInSlot(1);
	Check(dropped != nullptr && scene->PickUpItem(other, *dropped) == 1, "the other player picks it up");
	Check(other.ArtifactTier() == 3, "and holds it at tier 3");
	Check(dropped != nullptr && dropped->pendingDestroy, "and it leaves the world at the end of the frame");

	// No room: a full inventory keeps its stacks and the pickup stays
	Player& full = *scene->PlayerInSlot(0);
	for (int i = 0; i < Sim::kInventorySlots; ++i) { full.inventory.Add(Sim::ITEM_KEY, 1); }
	Check(!scene->GiveArtifact(full, 2) && !full.inventory.Has(Sim::ITEM_ARTIFACT_2), "a full inventory has no room for an Artifact");

	SceneManagement::Scene_delete(scene);
}

static void TestDrops()
{
	std::printf("Drops: only what is carried, a stack at a time, picked up as far as there is room\n");
	SceneManagement::Scene* scene = ItemScene();
	Player& player = *scene->PlayerInSlot(0);
	player.inventory.Add(Sim::ITEM_BATTERY, 15);

	Check(scene->DropItem(0, Sim::ITEM_COIN, 1) == nullptr, "nothing not carried can be dropped");
	Check(scene->DropItem(0, Sim::ITEM_BATTERY, 11) == nullptr, "nor more than one stack at once");
	Check(scene->DropItem(0, Sim::ITEM_BATTERY, 0) == nullptr, "nor none");

	InteractableObject* laid = scene->DropItem(0, Sim::ITEM_BATTERY, 4);
	Check(laid != nullptr && laid->ItemCount() == 4 && player.inventory.Count(Sim::ITEM_BATTERY) == 11, "4 batteries dropped, 11 kept");
	Check(laid != nullptr && laid->getPosition().z > player.getPosition().z, "in front of the player");
	Check(scene->DroppedItemCount() == 1, "the world holds one dropped Item");

	// An Item placed after the World save loaded (the World Editor) is no drop
	InteractableObject placed(INTERACT_ITEM, Sim::ITEM_COIN, 5);
	const InteractableObject* spawned = scene->gameMap.SpawnInteractable(placed);
	Check(spawned != nullptr && !spawned->dropped && scene->DroppedItemCount() == 1, "an Item placed by hand doesn't count against the drop limit");

	// Picked up by a player with room for only some of them
	Player& other = *scene->PlayerInSlot(1);
	for (int i = 0; i < Sim::kInventorySlots - 1; ++i) { other.inventory.Add(Sim::ITEM_KEY, 1); }
	other.inventory.Add(Sim::ITEM_BATTERY, 8);
	Check(laid != nullptr && scene->PickUpItem(other, *laid) == 2, "a player with room for 2 takes 2");
	Check(laid != nullptr && !laid->pendingDestroy && laid->ItemCount() == 2, "and 2 are left lying there");

	SceneManagement::Scene_delete(scene);
}

static void TestChests()
{
	std::printf("Chests: reach, moving items, closing, saving\n");
	SceneManagement::Scene* scene = ItemScene();
	Player& player = *scene->PlayerInSlot(0);
	InteractableObject* chest = scene->ChestAt(0);
	Check(chest != nullptr && scene->chests.Count() == 1, "the scene lists its Chest");
	if (chest == nullptr) { SceneManagement::Scene_delete(scene); return; }

	player.rigidBody3D.Teleport(Vector3(0, 1, 40));
	Check(!scene->OpenChest(0, 0) && player.openChest == -1, "a Chest out of reach doesn't open");
	player.rigidBody3D.Teleport(Vector3(0, 1, 1));
	Check(scene->OpenChest(0, 0) && player.openChest == 0, "within reach it opens");
	Check(!scene->OpenChest(0, 5), "a Chest that doesn't exist doesn't");

	Check(scene->TakeFromChest(0, Sim::ITEM_BATTERY, 2) == 2, "2 batteries taken");
	Check(player.inventory.Count(Sim::ITEM_BATTERY) == 2 && chest->items.Count(Sim::ITEM_BATTERY) == 1, "2 carried, 1 left in the Chest");
	Check(scene->TakeFromChest(0, Sim::ITEM_BATTERY, 9) == 1, "asking for 9 takes the 1 there is");

	player.inventory.Add(Sim::ITEM_COIN, 40);
	Check(scene->PutInChest(0, Sim::ITEM_COIN, 30) == 30 && chest->items.Count(Sim::ITEM_COIN) == 30, "30 coins put in");
	Check(scene->PutInChest(0, Sim::ITEM_KEY, 1) == 0, "nothing not carried goes in");

	// A Chest full of keys has no room
	for (int i = 0; i < Sim::kInventorySlots; ++i) { chest->items.Add(Sim::ITEM_KEY, 1); }
	Check(scene->PutInChest(0, Sim::ITEM_BATTERY, 1) == 0, "a full Chest takes no more");

	// Walking away closes it on the server
	player.rigidBody3D.Teleport(Vector3(0, 1, 40));
	scene->UpdateItemReach();
	Check(player.openChest == -1, "walking away closes it");
	Check(scene->TakeFromChest(0, Sim::ITEM_COIN, 1) == 0, "and nothing comes out of a closed Chest");

	// Contents are part of the World save
	Json saved = chest->formatToJson();
	InteractableObject loaded;
	Check(loaded.loadFromJson(saved) && loaded.items == chest->items && loaded.interactType == INTERACT_CHEST, "a Chest's contents survive a save and load");

	SceneManagement::Scene_delete(scene);
}

static void TestTrades()
{
	std::printf("Trades: asking, offering, accepting, refusing and leaving\n");
	SceneManagement::Scene* scene = ItemScene();
	Player& a = *scene->PlayerInSlot(0);
	Player& b = *scene->PlayerInSlot(1);
	a.inventory.Add(Sim::ITEM_BATTERY, 6);
	b.inventory.Add(Sim::ITEM_COIN, 20);

	Check(scene->SetTradeOffer(0, Sim::ITEM_BATTERY, 2) && a.trade.Offered(Sim::ITEM_BATTERY) == 2, "an offer can be made before asking anyone");
	Check(!scene->AcceptTrade(0) && !a.trade.accepted, "but not accepted with nobody to trade with");
	Check(!scene->AskTrade(0, 0) && !scene->AskTrade(0, 7), "a Slot can't ask itself or an empty Slot");

	Check(scene->AskTrade(0, 1) && !scene->TradeOpen(0), "Slot 0 asks Slot 1; the Trade isn't open yet");
	Check(scene->TradeAskWaiting(0, 1) && scene->TradeAskFrom(1) == 0 && scene->TradeAskFrom(0) == -1, "Slot 1 sees Slot 0's ask waiting");
	Check(a.trade.Offered(Sim::ITEM_BATTERY) == 2, "the offer made before asking stands");
	Check(scene->AskTrade(1, 0) && scene->TradeOpen(0) && scene->TradeOpen(1), "Slot 1 asks back and it opens for both");
	Check(!scene->TradeAskWaiting(0, 1) && scene->TradeAskFrom(1) == -1, "and the ask is answered");
	Check(a.trade.Offered(Sim::ITEM_BATTERY) == 2, "and still stands once it opens");

	Check(scene->SetTradeOffer(0, Sim::ITEM_BATTERY, 99) && a.trade.Offered(Sim::ITEM_BATTERY) == 6, "an offer is cut to what is carried");
	Check(scene->SetTradeOffer(1, Sim::ITEM_COIN, 15), "Slot 1 offers 15 coins");
	Check(!scene->SetTradeOffer(1, Sim::ITEM_KEY, 1) && b.trade.offer.size() == 1, "nothing not carried is offered");

	Check(!scene->AcceptTrade(0) && a.trade.accepted, "Slot 0 accepts; nothing swaps until both have");
	Check(scene->SetTradeOffer(1, Sim::ITEM_COIN, 10) && !a.trade.accepted && !b.trade.accepted, "changing an offer takes both acceptances back");

	Check(!scene->AcceptTrade(0), "Slot 0 accepts again");
	Check(scene->AcceptTrade(1), "Slot 1 accepts and they swap");
	Check(a.inventory.Count(Sim::ITEM_BATTERY) == 0 && a.inventory.Count(Sim::ITEM_COIN) == 10, "Slot 0 has the coins");
	Check(b.inventory.Count(Sim::ITEM_BATTERY) == 6 && b.inventory.Count(Sim::ITEM_COIN) == 10, "Slot 1 has the batteries and the rest of its coins");
	Check(a.trade.partner == -1 && b.trade.partner == -1, "and the Trade is over");

	// All or nothing: Slot 1 has no room for what Slot 0 offers
	for (int i = b.inventory.StackCount(); i < Sim::kInventorySlots; ++i) { b.inventory.Add(Sim::ITEM_KEY, 1); }
	a.inventory.Add(Sim::ITEM_BANDAGE, 2);
	scene->AskTrade(0, 1);
	scene->AskTrade(1, 0);
	scene->SetTradeOffer(0, Sim::ITEM_BANDAGE, 2);
	scene->AcceptTrade(0);
	Check(!scene->AcceptTrade(1), "a swap that doesn't fit is refused");
	Check(a.inventory.Count(Sim::ITEM_BANDAGE) == 2 && !b.inventory.Has(Sim::ITEM_BANDAGE), "and nothing moved");
	Check(!a.trade.accepted && !b.trade.accepted && scene->TradeOpen(0), "both acceptances are taken back; the Trade stays open");

	// An offer the inventory stops covering shrinks
	scene->SetTradeOffer(0, Sim::ITEM_COIN, 10);
	a.trade.accepted = true;
	scene->DropItem(0, Sim::ITEM_COIN, 4);
	Check(a.trade.Offered(Sim::ITEM_COIN) == 6 && !a.trade.accepted, "dropping offered coins shrinks the offer and takes the acceptance back");

	scene->CancelTrade(1);
	Check(a.trade.partner == -1 && b.trade.partner == -1, "either side can end it, for both");
	Check(a.trade.Offered(Sim::ITEM_COIN) == 6, "and the offer stays, ready for the next ask");

	// Turning down an ask, and a partner who leaves
	scene->AskTrade(0, 1);
	scene->CancelTrade(1);
	Check(a.trade.partner == -1, "the asked Slot can turn the ask down");
	scene->AskTrade(0, 1);
	scene->AskTrade(1, 0);
	scene->RemovePlayer(1);
	Check(a.trade.partner == -1, "a Trade ends when the partner leaves");

	SceneManagement::Scene_delete(scene);
}

static void TestLeavingDropsEverything()
{
	std::printf("Leaving: a player's stacks lie on the floor around where they stood\n");
	SceneManagement::Scene* scene = ItemScene();
	Player& leaver = *scene->PlayerInSlot(1);
	scene->GiveArtifact(leaver, 1);
	leaver.inventory.Add(Sim::ITEM_BATTERY, 15); // two stacks
	leaver.inventory.Add(Sim::ITEM_COIN, 7);
	scene->AskTrade(0, 1);
	scene->AskTrade(1, 0);
	const Vector3 stood = leaver.getPosition();

	Check(scene->DropEverything(1) == 4, "four stacks are laid");
	Check(leaver.inventory.Empty() && leaver.ArtifactTier() == -1, "nothing is left carried");
	Check(scene->PlayerInSlot(0)->trade.partner == -1, "the Trade with them is over");

	int batteries = 0, coins = 0, artifacts = 0;
	bool allNear = true, apart = true;
	std::vector<Vector3> spots;
	scene->gameMap.ForEachInteractable([&](const InteractableObject& o) {
		if (!o.dropped) { return; }
		if (o.ItemId() == Sim::ITEM_BATTERY) { batteries += o.ItemCount(); }
		if (o.ItemId() == Sim::ITEM_COIN) { coins += o.ItemCount(); }
		if (o.ItemId() == Sim::ITEM_ARTIFACT_1) { ++artifacts; }
		const Vector3 at = o.getPosition();
		allNear = allNear && Vector2Distance(Vector2{ at.x, at.z }, Vector2{ stood.x, stood.z }) < 2.0f;
		for (const Vector3& other : spots) { apart = apart && Vector3Distance(at, other) > 0.3f; }
		spots.push_back(at);
	});
	Check(batteries == 15 && coins == 7 && artifacts == 1, "every item they carried is in the world");
	Check(allNear, "around where they stood");
	Check(apart, "none on top of another");

	// The world's limit holds: a leaver past it loses what doesn't fit
	SceneManagement::Scene* crowded = ItemScene();
	Player& dropper = *crowded->PlayerInSlot(0);
	for (int i = 0; i < Net::kMaxDrops - 2; ++i)
	{
		dropper.inventory.Add(Sim::ITEM_KEY, 1);
		crowded->DropItem(0, Sim::ITEM_KEY, 1);
	}
	Player& late = *crowded->PlayerInSlot(1);
	late.inventory.Add(Sim::ITEM_BATTERY, 10);
	late.inventory.Add(Sim::ITEM_COIN, 10);
	late.inventory.Add(Sim::ITEM_BANDAGE, 5);
	Check(crowded->DropEverything(1) == 2 && crowded->DroppedItemCount() == Net::kMaxDrops, "only as many as the limit allows are laid");
	Check(late.inventory.Empty(), "and the inventory is emptied either way");

	SceneManagement::Scene_delete(crowded);
	SceneManagement::Scene_delete(scene);
}

static void TestFullWipe()
{
	std::printf("Full wipe: inventories emptied, Trades and Chests closed\n");
	SceneManagement::Scene* scene = ItemScene();
	Player& a = *scene->PlayerInSlot(0);
	scene->GiveArtifact(a, 2);
	a.inventory.Add(Sim::ITEM_COIN, 5);
	scene->AskTrade(0, 1);
	scene->AskTrade(1, 0);
	scene->OpenChest(0, 0);

	scene->FullWipe();
	Check(a.inventory.Empty() && a.ArtifactTier() == -1 && a.artifactMode == 0, "the inventory and the artifact are gone");
	Check(a.trade.partner == -1 && scene->PlayerInSlot(1)->trade.partner == -1, "the Trade is over");
	Check(a.openChest == -1, "the Chest is closed");

	SceneManagement::Scene_delete(scene);
}

int main()
{
	std::printf("Inventory tests\n\n");

	TestInventoryStacks();
	TestArtifactIsAnItem();
	TestDrops();
	TestChests();
	TestTrades();
	TestLeavingDropsEverything();
	TestFullWipe();

	std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
	return g_failures == 0 ? 0 : 1;
}
