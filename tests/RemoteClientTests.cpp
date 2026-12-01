/**
 * A joined client on its own copy of the world, against a Host (MultiplayerSplitPlan.md
 * N5; rules P-5, P-6, S-3; CONTEXT.md Items).
 *
 *   Artifact   taken on the server, held on the joined client's screen, opens
 *              its terminals, and a catch takes it back on both ends.
 *   Items      inventory, drops, a Chest and a Trade with the Host, all decided
 *              by the server and shown on the joined client; leaving drops what
 *              was carried.
 *   Look       turns the server never applied don't move the crosshair off the
 *              server's ray; a terminal aimed at from the client's own view is
 *              the one the server grants.
 */

#include <raylib.h>

#include <Scene.h>
#include <AssetManager.h>
#include <Client/ClientWorld.h>
#include <Client/GamePresentation.h>
#include <Client/LocalPlayer.h>
#include <net/Protocol.h>
#include <sim/FixedTick.h>
#include <sim/ServerWorld.h>
#include <UIEngine.h>
#include <UI/Overlays.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "ItemTestScenes.h"
#include "NetTestHarness.h"
#include "TestWindow.h"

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

static InteractableObject* FindInteractableNamed(SceneManagement::Scene& scene, const std::string& name, InteractionType type)
{
	InteractableObject* found = nullptr;
	scene.gameMap.ForEachInteractable([&](InteractableObject& object) {
		if (found == nullptr && object.interactType == type && object.name == name) { found = &object; }
	});
	return found;
}

// One command with Interact pressed, applied by the server with the Slot's player
// standing at `at` and looking along (yaw, pitch). Every other client is polled
// so its inbox doesn't grow.
static void InteractOverTheWire(Sim::ServerWorld& server, SceneManagement::Scene& serverScene, Client::ClientWorld& client,
	SceneManagement::Scene& clientScene, Client::ClientWorld& host, Vector3 at, float yaw, float pitch, std::uint32_t& seq)
{
	if (Player* player = serverScene.PlayerInSlot(client.Slot()))
	{
		player->rigidBody3D.Teleport(at);
		player->rigidBody3D.SetVelocity(Vector3Zero());
		player->SetLookAngles(yaw, pitch);
	}
	Sim::PlayerCommand press = {};
	press.sequence = ++seq;
	press.buttons = Sim::BUTTON_INTERACT;
	client.SendCommand(press);
	server.Tick(Sim::kTickDelta);
	host.Poll(nullptr);
	client.Poll(&clientScene);
}

static void TickBoth(Sim::ServerWorld& server, Client::ClientWorld& client, SceneManagement::Scene& clientScene,
	Client::ClientWorld& host, int ticks, std::uint32_t& seq)
{
	for (int i = 0; i < ticks; ++i)
	{
		Sim::PlayerCommand idle = {};
		idle.sequence = ++seq;
		client.SendCommand(idle);
		server.Tick(Sim::kTickDelta);
		host.Poll(nullptr);
		client.Poll(&clientScene);
	}
	client.ApplySnapshots(clientScene, 0.0);
}

static void TestRemoteClientArtifact()
{
	std::printf("A joined client's artifact: taken on the server, held on its own screen, opens its terminals\n");

	// The Host's scene, and the joined client's own copy of the World save
	SceneManagement::Scene* serverScene = ChunkScene();
	SceneManagement::Scene* clientScene = ChunkScene();

	Hub hub;
	Sim::ServerConfig config;
	config.maxPlayers = 2;
	Sim::ServerWorld server(hub.server, config);
	server.AttachScene(serverScene);
	server.ApplyWorldState();

	// The Host's own client takes Slot 0; it draws the server's scene, so it is
	// polled with no scene of its own here
	Hub::ClientEnd& hostEnd = hub.NewClient();
	Client::ClientWorld host(hostEnd, false);
	host.Connect("x", serverScene->contentHash, "Host", serverScene->stations.Count());
	for (int i = 0; i < 4; ++i) { server.Tick(Sim::kTickDelta); host.Poll(nullptr); }

	Hub::ClientEnd& joinEnd = hub.NewClient();
	Client::ClientWorld client(joinEnd, true);
	client.Connect("x", clientScene->contentHash, "Joiner", clientScene->stations.Count());
	for (int i = 0; i < 4; ++i) { server.Tick(Sim::kTickDelta); host.Poll(nullptr); client.Poll(clientScene); }
	Check(host.Slot() == 0 && client.Slot() == 1, "the Host is Slot 0 and the joined client Slot 1");
	Client::SetLocalSlot(client.Slot());

	std::uint32_t seq = 0;
	TickBoth(server, client, *clientScene, host, 4, seq);

	// --- The pickup -------------------------------------------------------
	InteractableObject* pickup = FindInteractableNamed(*serverScene, "Artifact", INTERACT_UNLOCK);
	const std::uint64_t pickupId = pickup != nullptr ? pickup->id : 0;
	Check(pickup != nullptr && clientScene->gameMap.FindInteractable(pickupId) != nullptr, "both copies of chunk_1 have the artifact pickup");

	// Eye level with the pickup at (0, 3, 0), three units back, looking down +Z
	InteractOverTheWire(server, *serverScene, client, *clientScene, host, Vector3(0, 2, -3), 0.0f, 0.0f, seq);
	TickBoth(server, client, *clientScene, host, 6, seq);

	const Player* serverPlayer = serverScene->PlayerInSlot(1);
	Check(serverPlayer != nullptr && serverPlayer->ArtifactTier() == MINI_GAME_FLAPPY_BIRD_ID && serverPlayer->artifact.has_value(),
		"the server gave Slot 1 the artifact, tier 0");
	Check(serverScene->gameMap.FindInteractable(pickupId) == nullptr, "and the pickup is gone from the Host's world");

	const Player* clientPlayer = clientScene->PlayerInSlot(1);
	Check(clientPlayer != nullptr && clientPlayer->artifact.has_value(), "the joined client holds the artifact on its own screen");
	Check(clientPlayer != nullptr && clientPlayer->ArtifactTier() == MINI_GAME_FLAPPY_BIRD_ID, "at the server's tier");
	Check(clientScene->gameMap.FindInteractable(pickupId) == nullptr
		|| !clientScene->gameMap.FindInteractable(pickupId)->isEnabled, "and the pickup is gone from the client's world too");

	// --- A tier-0 terminal ------------------------------------------------
	InteractableObject* terminal = FindInteractableNamed(*serverScene, "Stalker Door Terminal", INTERACT_MINIGAME);
	Check(terminal != nullptr && terminal->variation == MINI_GAME_FLAPPY_BIRD_ID && !terminal->isCompleted,
		"chunk_1 has the Stalker Door Terminal, tier 0 and open");
	const int index = terminal != nullptr ? serverScene->stations.IndexOf(terminal->id) : -1;

	// Three units in front of it, looking at the middle of its body
	if (terminal != nullptr)
	{
		const BoundingBox box = terminal->rigidBody3D.broadPhaseBox;
		const Vector3 centre = Vector3Scale(Vector3Add(box.min, box.max), 0.5f);
		const Vector3 at = Vector3(centre.x, terminal->getPosition().y, box.min.z - 3.0f);
		const Vector3 eye = Vector3(at.x, at.y + 1.0f, at.z); // half the player's height of 2
		const Vector3 d = Vector3Subtract(centre, eye);
		const float yaw = std::atan2(d.x, d.z);
		const float pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
		InteractOverTheWire(server, *serverScene, client, *clientScene, host, at, yaw, pitch, seq);
	}
	TickBoth(server, client, *clientScene, host, 2, seq);

	Check(index >= 0 && serverScene->stations.At(index).holder == 1, "the server grants the terminal to Slot 1");
	Check(clientScene->miniGameSession.IsRunning() && clientScene->overlays.IsOpen(Overlay::MiniGame), "and its MiniGame opens on the joined client");
	Check(!serverScene->miniGameSession.IsRunning(), "but not on the Host's screen");

	// --- A catch takes the artifact back, on both screens ------------------
	clientScene->QuitMiniGame();
	client.SendStationRequests(*clientScene);
	serverScene->RaiseCatch(serverScene->PlayerInSlot(1)->id);
	TickBoth(server, client, *clientScene, host, 6, seq);
	Check(!serverScene->PlayerInSlot(1)->artifact.has_value(), "the Full wipe takes the artifact back on the server");
	Check(!clientScene->PlayerInSlot(1)->artifact.has_value() && clientScene->PlayerInSlot(1)->ArtifactTier() == -1, "and on the joined client");
	Check(clientScene->gameMap.FindInteractable(pickupId) != nullptr && clientScene->gameMap.FindInteractable(pickupId)->isEnabled,
		"and the pickup is back in the client's world");

	Client::SetLocalSlot(0);
	SceneManagement::Scene_delete(clientScene);
	SceneManagement::Scene_delete(serverScene);
}

static void TestRemoteClientItems()
{
	std::printf("A joined client's Items: inventory, drops, a Chest and a Trade with the Host, all decided by the server\n");

	// The same room on the Host and the joined client: one Chest of 3 bandages
	SceneManagement::Scene* serverScene = ChestRoom(Sim::ITEM_BANDAGE, 3);
	SceneManagement::Scene* clientScene = ChestRoom(Sim::ITEM_BANDAGE, 3);
	Check(serverScene->contentHash == clientScene->contentHash, "both copies of the room hash the same");

	// And 8 batteries placed by hand in both, under the same id: a World save
	// pickup as far as the item state is concerned
	const auto placeBatteries = [](SceneManagement::Scene& scene) {
		InteractableObject batteries(INTERACT_ITEM, Sim::ITEM_BATTERY, 8);
		batteries.name = "Batteries";
		batteries.rigidBody3D.Teleport(Vector3(-6, 1, 0));
		return scene.gameMap.SpawnInteractable(batteries)->id;
	};
	const std::uint64_t batteriesId = placeBatteries(*serverScene);
	Check(placeBatteries(*clientScene) == batteriesId, "both copies place the batteries under the same id");

	Hub hub;
	Sim::ServerConfig config;
	config.maxPlayers = 2;
	Sim::ServerWorld server(hub.server, config);
	server.AttachScene(serverScene);
	server.ApplyWorldState();

	Hub::ClientEnd& hostEnd = hub.NewClient();
	Client::ClientWorld host(hostEnd, false);
	host.Connect("x", serverScene->contentHash, "Host", serverScene->stations.Count());
	for (int i = 0; i < 4; ++i) { server.Tick(Sim::kTickDelta); host.Poll(nullptr); }

	Hub::ClientEnd& joinEnd = hub.NewClient();
	Client::ClientWorld client(joinEnd, true);
	client.Connect("x", clientScene->contentHash, "Joiner", clientScene->stations.Count());
	for (int i = 0; i < 4; ++i) { server.Tick(Sim::kTickDelta); host.Poll(nullptr); client.Poll(clientScene); }
	Check(client.Slot() == 1, "the joined client is Slot 1");
	Client::SetLocalSlot(client.Slot());

	std::uint32_t seq = 0;
	TickBoth(server, client, *clientScene, host, 4, seq);
	Player* serverHost = serverScene->PlayerInSlot(0);
	Player* serverJoiner = serverScene->PlayerInSlot(1);
	Check(serverJoiner != nullptr && clientScene->PlayerInSlot(1) != nullptr, "Slot 1 has a player on both ends");
	if (serverJoiner == nullptr || clientScene->PlayerInSlot(1) == nullptr) { Client::SetLocalSlot(0); SceneManagement::Scene_delete(clientScene); SceneManagement::Scene_delete(serverScene); return; }
	serverJoiner->rigidBody3D.SetGravity(0, 0, 0);

	const auto ask = [&](Sim::ItemAction action, int item = 0, int count = 0, int target = 0) {
		clientScene->itemRequests.push_back({ action, item, count, target });
		client.SendItemRequests(*clientScene);
		TickBoth(server, client, *clientScene, host, 3, seq);
	};

	// --- The inventory follows the server ------------------------------------
	serverJoiner->inventory.Add(Sim::ITEM_BATTERY, 7);
	TickBoth(server, client, *clientScene, host, 3, seq);
	Check(client.ItemStatesReceived() > 0, "the joined client receives item state");
	Check(clientScene->PlayerInSlot(1)->inventory.Count(Sim::ITEM_BATTERY) == 7, "and its inventory shows the server's 7 batteries");

	// --- A drop, seen by the client, picked up by the Host -------------------
	ask(Sim::ItemAction::Drop, Sim::ITEM_BATTERY, 3);
	Check(serverJoiner->inventory.Count(Sim::ITEM_BATTERY) == 4, "the server took 3 batteries from Slot 1");
	InteractableObject* serverDrop = nullptr;
	serverScene->gameMap.ForEachInteractable([&](InteractableObject& o) { if (o.dropped) { serverDrop = &o; } });
	Check(serverDrop != nullptr && serverDrop->ItemCount() == 3, "and laid them in the Host's world");
	const std::uint64_t dropId = serverDrop != nullptr ? serverDrop->id : 0;
	const InteractableObject* clientDrop = clientScene->gameMap.FindInteractable(dropId);
	Check(clientDrop != nullptr && clientDrop->dropped && clientDrop->ItemId() == Sim::ITEM_BATTERY,
		"the joined client sees them under the same id");
	Check(clientDrop != nullptr && Vector3Distance(clientDrop->getPosition(), serverDrop->getPosition()) < 0.01f, "in the same place");
	Check(clientScene->PlayerInSlot(1)->inventory.Count(Sim::ITEM_BATTERY) == 4, "with 4 left in its inventory");

	if (serverDrop != nullptr) { serverScene->PickUpItem(*serverHost, *serverDrop); }
	TickBoth(server, client, *clientScene, host, 3, seq);
	Check(serverHost->inventory.Count(Sim::ITEM_BATTERY) == 3, "the Host picks them up");
	Check(clientScene->gameMap.FindInteractable(dropId) == nullptr, "and they leave the joined client's world");

	// --- A Chest ------------------------------------------------------------
	Check(serverScene->OpenChest(1, 0), "the server opens the Chest for Slot 1 (its Interact)");
	TickBoth(server, client, *clientScene, host, 3, seq);
	Check(clientScene->PlayerInSlot(1)->openChest == 0, "the joined client knows it has the Chest open");

	ask(Sim::ItemAction::ChestTake, Sim::ITEM_BANDAGE, 2);
	Check(serverJoiner->inventory.Count(Sim::ITEM_BANDAGE) == 2 && serverScene->ChestAt(0)->items.Count(Sim::ITEM_BANDAGE) == 1,
		"taking 2 bandages moves them on the server");
	Check(clientScene->PlayerInSlot(1)->inventory.Count(Sim::ITEM_BANDAGE) == 2 && clientScene->ChestAt(0)->items.Count(Sim::ITEM_BANDAGE) == 1,
		"and the joined client shows both sides moved");

	ask(Sim::ItemAction::ChestPut, Sim::ITEM_BATTERY, 4);
	Check(serverScene->ChestAt(0)->items.Count(Sim::ITEM_BATTERY) == 4 && clientScene->ChestAt(0)->items.Count(Sim::ITEM_BATTERY) == 4,
		"putting 4 batteries in shows in the Chest on both ends");

	ask(Sim::ItemAction::ChestClose);
	Check(serverJoiner->openChest == -1 && clientScene->PlayerInSlot(1)->openChest == -1, "closing it closes it on the server");
	ask(Sim::ItemAction::ChestTake, Sim::ITEM_BATTERY, 1);
	Check(serverJoiner->inventory.Count(Sim::ITEM_BATTERY) == 0, "and a closed Chest gives nothing");

	// --- A Trade with the Host ------------------------------------------------
	serverHost->inventory.Add(Sim::ITEM_COIN, 12);
	ask(Sim::ItemAction::TradeAsk, 0, 0, 0);
	Check(serverJoiner->trade.partner == 0 && !serverScene->TradeOpen(1), "Slot 1 asks the Host to trade");
	serverScene->AskTrade(0, 1);
	TickBoth(server, client, *clientScene, host, 3, seq);
	Check(serverScene->TradeOpen(1) && clientScene->TradeOpen(1), "the Host asks back: the Trade is open on both ends");

	ask(Sim::ItemAction::TradeOffer, Sim::ITEM_BANDAGE, 2);
	serverScene->SetTradeOffer(0, Sim::ITEM_COIN, 12);
	TickBoth(server, client, *clientScene, host, 3, seq);
	Check(clientScene->PlayerInSlot(0)->trade.Offered(Sim::ITEM_COIN) == 12, "the joined client sees the Host's offer");
	Check(clientScene->PlayerInSlot(1)->trade.Offered(Sim::ITEM_BANDAGE) == 2, "and its own");

	serverScene->AcceptTrade(0);
	TickBoth(server, client, *clientScene, host, 3, seq);
	Check(clientScene->PlayerInSlot(0)->trade.accepted, "it sees the Host accept");
	ask(Sim::ItemAction::TradeAccept);
	Check(serverJoiner->inventory.Count(Sim::ITEM_COIN) == 12 && serverHost->inventory.Count(Sim::ITEM_BANDAGE) == 2, "accepting swaps the offers on the server");
	Check(clientScene->PlayerInSlot(1)->inventory.Count(Sim::ITEM_COIN) == 12 && !clientScene->PlayerInSlot(1)->inventory.Has(Sim::ITEM_BANDAGE),
		"and the joined client's inventory shows the coins");
	Check(clientScene->PlayerInSlot(1)->trade.partner == -1, "and the Trade over");

	// --- The Artifact is an Item over the wire too ---------------------------
	serverScene->GiveArtifact(*serverJoiner, 2);
	TickBoth(server, client, *clientScene, host, 3, seq);
	Check(clientScene->PlayerInSlot(1)->ArtifactTier() == 2 && clientScene->PlayerInSlot(1)->artifact.has_value(), "the joined client holds Artifact III");
	ask(Sim::ItemAction::Drop, Sim::ITEM_ARTIFACT_2, 1);
	Check(!serverJoiner->artifact.has_value() && !clientScene->PlayerInSlot(1)->artifact.has_value(), "dropping it takes it out of its hands on both ends");
	int droppedArtifacts = 0;
	clientScene->gameMap.ForEachInteractable([&](const InteractableObject& o) { if (o.dropped && o.ItemId() == Sim::ITEM_ARTIFACT_2) { ++droppedArtifacts; } });
	Check(droppedArtifacts == 1, "and it lies in the joined client's world");

	// --- The Trade screen lists what can be offered --------------------------
	// Drawn for the joined client through a stand-in backend: before anyone is
	// asked, its carried items are there to pick from
	{
		struct NullBackend final : UI::Backend
		{
			int TextWidth(const std::string& text, int fontSize) const override { return static_cast<int>(text.size()) * fontSize / 2; }
			void Draw(const std::vector<UI::DrawCommand>&) override {}
		} backend;
		UI::UIEngine ui(backend);
		UI::Input input;
		input.screenSize = { 1920.0f, 1080.0f };

		clientScene->overlays.Open(Overlay::Inventory);
		clientScene->overlays.Open(Overlay::Trade);
		UI::beginFrame(ui, input);
		UI::drawOverlays(*clientScene);
		UI::endFrame();

		const auto shows = [&](const std::string& wanted) {
			for (const UI::WidgetEntry& entry : ui.LastFrame().widgets)
			{
				if (const auto* text = std::get_if<UI::Text>(&entry); text != nullptr && text->text == wanted) { return true; }
				if (const auto* button = std::get_if<UI::Button>(&entry); button != nullptr && button->text == wanted) { return true; }
			}
			return false;
		};
		Check(shows("Your items") && shows("Coin x12"), "the Trade screen lists the coins carried");
		Check(shows("+1") && shows("+All"), "with buttons to pick them into the offer");
		Check(shows("Ask Player 1"), "and a button to ask the Host");
		clientScene->overlays.CloseAll();
	}

	// --- A World save pickup, partly and then wholly taken --------------------
	// The Host has room for 2 of the 8 batteries: the joined client sees 6 left,
	// then none once the Host takes the rest
	serverHost->inventory.Clear();
	for (int i = 0; i < Sim::kInventorySlots - 1; ++i) { serverHost->inventory.Add(Sim::ITEM_KEY, 1); }
	serverHost->inventory.Add(Sim::ITEM_BATTERY, 8);
	InteractableObject* serverBatteries = serverScene->gameMap.FindInteractable(batteriesId);
	Check(serverBatteries != nullptr && serverScene->PickUpItem(*serverHost, *serverBatteries) == 2, "the Host takes 2 of the placed batteries");
	TickBoth(server, client, *clientScene, host, 3, seq);
	const InteractableObject* clientBatteries = clientScene->gameMap.FindInteractable(batteriesId);
	Check(clientBatteries != nullptr && clientBatteries->isEnabled && clientBatteries->ItemCount() == 6, "the joined client sees the 6 left");

	serverHost->inventory.Clear();
	if (serverBatteries != nullptr) { serverScene->PickUpItem(*serverHost, *serverBatteries); }
	TickBoth(server, client, *clientScene, host, 3, seq);
	Check(serverScene->gameMap.FindInteractable(batteriesId) == nullptr, "the Host takes the rest and they leave its world");
	clientBatteries = clientScene->gameMap.FindInteractable(batteriesId);
	Check(clientBatteries != nullptr && !clientBatteries->isEnabled && !clientBatteries->isInteractable, "and they are hidden on the joined client");

	// --- Leaving drops what was carried --------------------------------------
	serverJoiner->inventory.Add(Sim::ITEM_BATTERY, 5);
	TickBoth(server, client, *clientScene, host, 3, seq);
	const int droppedBefore = serverScene->DroppedItemCount();
	joinEnd.Disconnect(client.Connection());
	for (int i = 0; i < 3; ++i) { server.Tick(Sim::kTickDelta); host.Poll(nullptr); }
	Check(serverScene->PlayerInSlot(1) == nullptr, "the joined client leaves the Host's world");
	int leftCoins = 0, leftBatteries = 0;
	serverScene->gameMap.ForEachInteractable([&](const InteractableObject& o) {
		if (!o.dropped) { return; }
		if (o.ItemId() == Sim::ITEM_COIN) { leftCoins += o.ItemCount(); }
		if (o.ItemId() == Sim::ITEM_BATTERY) { leftBatteries += o.ItemCount(); }
	});
	Check(serverScene->DroppedItemCount() == droppedBefore + 2, "and drops its two stacks on the Host's floor");
	Check(leftCoins == 12 && leftBatteries == 5, "the 12 coins and 5 batteries it carried");

	Client::SetLocalSlot(0);
	SceneManagement::Scene_delete(clientScene);
	SceneManagement::Scene_delete(serverScene);
}

// Turns the joined client's view onto `target` the way a player does: from its
// own eye, with commands, so the server reaches the look through the client's
// deltas and nothing on the server is set by hand
static void AimFromTheClient(Sim::ServerWorld& server, Client::ClientWorld& client, SceneManagement::Scene& clientScene,
	Client::ClientWorld& host, Vector3 target, std::uint32_t& seq)
{
	constexpr float kTwoPi = 6.28318530718f;
	for (int pass = 0; pass < 3; ++pass)
	{
		client.ApplySnapshots(clientScene, 0.0);
		const Player* self = clientScene.PlayerInSlot(client.Slot());
		if (self == nullptr) { return; }
		const Vector3 d = Vector3Subtract(target, self->EyePosition());
		const float yaw = std::atan2(d.x, d.z);
		const float pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
		float yawDelta = std::fmod(yaw - client.PredictedYaw(), kTwoPi);
		if (yawDelta > kTwoPi / 2) { yawDelta -= kTwoPi; }
		if (yawDelta < -kTwoPi / 2) { yawDelta += kTwoPi; }

		Sim::PlayerCommand turn = {};
		turn.sequence = ++seq;
		turn.yawDelta = yawDelta;
		turn.pitchDelta = pitch - client.PredictedPitch();
		client.SendCommand(turn);
		for (int i = 0; i < 4; ++i)
		{
			if (i > 0) { Sim::PlayerCommand idle = {}; idle.sequence = ++seq; client.SendCommand(idle); }
			server.Tick(Sim::kTickDelta);
			host.Poll(nullptr);
			client.Poll(&clientScene);
		}
	}
	client.ApplySnapshots(clientScene, 0.0);
}

static void TestRemoteClientAimsAtATerminal()
{
	std::printf("A joined client holding the artifact activates a terminal it aims at from its own view\n");

	// The real models, so every station gets the collider the game fits to its model
	AssetManager::AssetManager::getInstance().loadFolder("models");

	SceneManagement::Scene* serverScene = ChunkScene();
	SceneManagement::Scene* clientScene = ChunkScene();
	Hub hub;
	Sim::ServerConfig config;
	config.maxPlayers = 2;
	Sim::ServerWorld server(hub.server, config);
	server.AttachScene(serverScene);
	server.ApplyWorldState();

	Hub::ClientEnd& hostEnd = hub.NewClient();
	Client::ClientWorld host(hostEnd, false);
	host.Connect("x", serverScene->contentHash, "Host", serverScene->stations.Count());
	for (int i = 0; i < 4; ++i) { server.Tick(Sim::kTickDelta); host.Poll(nullptr); }
	Hub::ClientEnd& joinEnd = hub.NewClient();
	Client::ClientWorld client(joinEnd, true);
	client.Connect("x", clientScene->contentHash, "Joiner", clientScene->stations.Count());
	for (int i = 0; i < 4; ++i) { server.Tick(Sim::kTickDelta); host.Poll(nullptr); client.Poll(clientScene); }
	Client::SetLocalSlot(client.Slot());

	std::uint32_t seq = 0;
	const auto press = [&]() {
		Sim::PlayerCommand c = {};
		c.sequence = ++seq;
		c.buttons = Sim::BUTTON_INTERACT;
		client.SendCommand(c);
		server.Tick(Sim::kTickDelta);
		host.Poll(nullptr);
		client.Poll(clientScene);
	};
	const auto standAt = [&](Vector3 at) {
		// Walking there, compressed: the server moves the body, the client sees it
		Player* p = serverScene->PlayerInSlot(client.Slot());
		p->rigidBody3D.Teleport(at);
		p->rigidBody3D.SetVelocity(Vector3Zero());
		TickBoth(server, client, *clientScene, host, 30, seq);
	};

	// The pickup, aimed at from the client's view
	InteractableObject* pickup = FindInteractableNamed(*clientScene, "Artifact", INTERACT_UNLOCK);
	standAt(Vector3(0, 2, -3));
	AimFromTheClient(server, client, *clientScene, host, pickup->getPosition(), seq);
	press();
	TickBoth(server, client, *clientScene, host, 30, seq);
	Check(serverScene->PlayerInSlot(1)->artifact.has_value(), "the client took the artifact, aiming from its own view");
	Check(clientScene->PlayerInSlot(1)->artifact.has_value(), "and holds it on its own screen");

	// Held for a while, walking about
	TickBoth(server, client, *clientScene, host, 240, seq);

	// The Guard Door Terminal, the one nearest the spawn. chunk_1 once authored it
	// completed (a play state saved into the level), which left it dead on load.
	InteractableObject* terminal = FindInteractableNamed(*clientScene, "Guard Door Terminal", INTERACT_MINIGAME);
	const int index = serverScene->stations.IndexOf(terminal->id);
	Check(index >= 0 && !serverScene->stations.At(index).Completed(), "chunk_1 authors the Guard Door Terminal open");
	const InteractableObject* serverTerminal = serverScene->gameMap.FindInteractable(terminal->id);
	Check(serverTerminal != nullptr && serverTerminal->isInteractable, "so it is interactable once the world loads");

	// Aimed at the middle of its body from three units back
	const BoundingBox box = terminal->rigidBody3D.broadPhaseBox;
	const Vector3 centre = Vector3Scale(Vector3Add(box.min, box.max), 0.5f);
	standAt(Vector3(centre.x, terminal->getPosition().y, box.min.z - 3.0f));
	AimFromTheClient(server, client, *clientScene, host, centre, seq);

	const Player* onServer = serverScene->PlayerInSlot(1);
	const Player* onClient = clientScene->PlayerInSlot(1);
	std::printf("  server eye (%.2f %.2f %.2f) look %.3f %.3f | client eye (%.2f %.2f %.2f) look %.3f %.3f\n",
		onServer->EyePosition().x, onServer->EyePosition().y, onServer->EyePosition().z, onServer->lookYaw, onServer->lookPitch,
		onClient->EyePosition().x, onClient->EyePosition().y, onClient->EyePosition().z, client.PredictedYaw(), client.PredictedPitch());

	press();
	TickBoth(server, client, *clientScene, host, 4, seq);
	Check(index >= 0 && serverScene->stations.At(index).holder == 1, "the server grants the terminal the client aimed at");
	Check(clientScene->miniGameSession.IsRunning(), "and its MiniGame opens on the client");

	Client::SetLocalSlot(0);
	SceneManagement::Scene_delete(clientScene);
	SceneManagement::Scene_delete(serverScene);
}

static void TestRemoteLookFollowsTheServer()
{
	std::printf("A joined client's look: turns the server never applied don't move its crosshair off the server's ray\n");

	SceneManagement::Scene* serverScene = StationScene();
	SceneManagement::Scene* clientScene = StationScene();
	Hub hub;
	Sim::ServerWorld server(hub.server);
	server.AttachScene(serverScene);
	Hub::ClientEnd& end = hub.NewClient();
	Client::ClientWorld client(end, true);
	client.Connect("x", clientScene->contentHash, "Turner", clientScene->stations.Count());
	for (int i = 0; i < 4; ++i) { server.Tick(Sim::kTickDelta); client.Poll(clientScene); }

	const auto serverYaw = [&]() { return serverScene->PlayerInSlot(client.Slot())->lookYaw; };
	const auto serverPitch = [&]() { return serverScene->PlayerInSlot(client.Slot())->lookPitch; };
	std::uint32_t seq = 0;
	const auto send = [&](float yaw, float pitch) {
		Sim::PlayerCommand turn = {};
		turn.sequence = ++seq;
		turn.yawDelta = yaw;
		turn.pitchDelta = pitch;
		client.SendCommand(turn);
	};
	const auto settle = [&]() {
		for (int i = 0; i < 6; ++i) { send(0.0f, 0.0f); server.Tick(Sim::kTickDelta); client.Poll(clientScene); }
	};

	// Turning with nothing lost: the two agree
	for (int i = 0; i < 20; ++i) { send(0.03f, 0.01f); server.Tick(Sim::kTickDelta); client.Poll(clientScene); }
	settle();
	Check(std::fabs(client.PredictedYaw() - serverYaw()) < 1e-4f && std::fabs(client.PredictedPitch() - serverPitch()) < 1e-4f,
		"with nothing lost, the client's look is the server's");

	// Five commands lost on the way: the next message only carries the last three
	end.open = false;
	for (int i = 0; i < 5; ++i) { send(0.1f, 0.0f); server.Tick(Sim::kTickDelta); }
	end.open = true;
	settle();
	Check(std::fabs(client.PredictedYaw() - serverYaw()) < 1e-4f,
		"after lost commands, the client's look is back on the server's (off by " + std::to_string(client.PredictedYaw() - serverYaw()) + ")");

	// Twelve commands in one server tick (the Host stalled): the queue keeps eight
	for (int i = 0; i < 12; ++i) { send(0.05f, -0.02f); }
	server.Tick(Sim::kTickDelta);
	client.Poll(clientScene);
	settle();
	settle();
	Check(std::fabs(client.PredictedYaw() - serverYaw()) < 1e-4f && std::fabs(client.PredictedPitch() - serverPitch()) < 1e-4f,
		"after the server's queue dropped commands, the client's look is back on the server's (off by "
		+ std::to_string(client.PredictedYaw() - serverYaw()) + ")");

	Client::SetLocalSlot(0);
	SceneManagement::Scene_delete(clientScene);
	SceneManagement::Scene_delete(serverScene);
}

int main()
{
	OpenTestWindow("veil-remote-client-tests", true, true);
	Client::InstallGamePresentation();

	std::printf("Remote client tests\n\n");

	TestRemoteClientArtifact();
	TestRemoteClientItems();
	TestRemoteLookFollowsTheServer();
	TestRemoteClientAimsAtATerminal();

	std::printf("\n%d checks, %d failures\n", g_checks, g_failures);

	CloseTestWindow();
	return g_failures == 0 ? 0 : 1;
}
