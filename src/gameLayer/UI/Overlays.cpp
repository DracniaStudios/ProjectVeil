#include "Overlays.h"
#include <Platform.h>
#include <Render/Render.h>

#include <Scene.h>
#include <SceneManager.h>
#include <Client/LocalPlayer.h>
#include <Client/Session.h>
#include <Settings.h>
#include <UIEngine.h>
#include <gameMain.h>

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

namespace UI {

	// Closes the panel it sits on, landing on whatever overlay is beneath it
	static void returnButton(OverlayStack& overlays, Overlay overlay) {
		if (drawButton("Return")) { overlays.Close(overlay); }
	}

	static void drawTitle(SceneManagement::Scene& scene) {

		// Each row stacks under the last inside the panel, so a new button is one more call here.
		beginPanel("Title", Rectangle{}, Rectangle{ 0.4f, 0.3f, 0.2f, 0.4f });
		{
			drawText("Main Menu");

			if (drawButton("Play"))
			{
				std::cout << "Play Button Clicked\n";
				SceneManagement::SceneManager_push(&SceneManagement::SceneManager::getInstance(), SCENE_TUTORIAL);
			}
#if defined(VEIL_DEV_NET)
			// Development builds only: 1.0 is offline (Q5, Q12)
			if (drawButton("Multiplayer"))
			{
				std::cout << "Open Multiplayer Menu\n";
				scene.overlays.Open(Overlay::Multiplayer);
			}
#endif
			if (drawButton("Settings"))
			{
				std::cout << "Open Settings Menu\n";
				scene.overlays.Open(Overlay::Settings);
			}
			if (drawButton("Exit"))
			{
				std::cout << "Exit Button Clicked\n";
				request_exit();
			}
		}
		endPanel();
	}

	// The page of the Settings menu on show. Every setting at once overflows the panel.
	static size_t settingsSection = 0;

	static void drawSettings(OverlayStack& overlays) {

		Settings::Settings& settings = Settings::Settings::getInstance();

		// The pages, in the order their first setting is listed
		std::vector<std::string> sections;
		for (const Settings::Descriptor& descriptor : settings.Descriptors()) {
			if (std::find(sections.begin(), sections.end(), descriptor.section) == sections.end()) {
				sections.push_back(descriptor.section);
			}
		}
		if (sections.empty()) { return; }
		settingsSection %= sections.size();

		// The sum of (X + width), (Y + height) is the size of the panel.
		beginPanel("Settings", Rectangle{}, Rectangle{ 0.1f, 0.1f, 0.8f, 0.8f });

		drawText("Settings");

		returnButton(overlays, Overlay::Settings);

		if (drawButton("Section: " + sections[settingsSection])) {
			settingsSection = (settingsSection + 1) % sections.size();
		}

		// A press moves the setting on by one, as its kind says: flip, next option, or next step
		for (const Settings::Descriptor& descriptor : settings.Descriptors()) {
			if (descriptor.section != sections[settingsSection]) { continue; }

			const std::string row = descriptor.label + ": " + Settings::FormatValue(descriptor, settings.Get<double>(descriptor.key));
			if (drawButton(row)) {
				settings.Cycle(descriptor.key);
			}
		}

		endPanel();
	}

	static void drawMultiplayer(OverlayStack& overlays) {

		beginPanel("Multiplayer", Rectangle{}, Rectangle{ 0.1f, 0.1f, 0.8f, 0.8f });

		drawText("Multiplayer (development build)");

		returnButton(overlays, Overlay::Multiplayer);

		auto& session = Client::Session::getInstance();

		// In-process server on Net::kDefaultPort; this game joins it as Slot 0.
		// SpacetimeDB must be running on this PC (spacetime/start_spacetime.ps1).
		if (drawButton("Start Server")) { session.StartHost(); }

		// An ImGui window: the address (last used, default :7777) and Connect
		if (drawButton("Join Server")) { session.ShowJoinWindow(); }

		drawText(session.StatusLine());

		endPanel();
	}

	static void drawPause(OverlayStack& overlays) {
		auto manager = &SceneManagement::SceneManager::getInstance();
		beginPanel("Pause Menu", Rectangle{}, Rectangle{ 0.0f, 0.0f, 1.0f, 1.0f });

		drawText("[Paused]");

		returnButton(overlays, Overlay::Pause);

		if (drawButton("Settings")) { manager->currentScene->overlays.Open(Overlay::Settings); }
		if (drawButton("Exit To Main Menu")) { SceneManagement::SceneManager_push(manager, 0); }

		endPanel();
	}

	static void drawJumpScare(OverlayStack&) {
		beginPanel("JumpScare Menu", Rectangle{}, Rectangle{ 0.0f, 0.0f, 1.0f, 1.0f });

		drawText("[Jumpscare]");
		endPanel();
	}

	// The round is won (Q61): any player escaped through the unlocked exit
	static void drawEndCard(OverlayStack&) {
		auto manager = &SceneManagement::SceneManager::getInstance();
		beginPanel("End Card", Rectangle{}, Rectangle{ 0.0f, 0.0f, 1.0f, 1.0f });

		drawText("[Escaped]");
		drawText("You got out.");

		if (drawButton("Main Menu")) { SceneManagement::SceneManager_push(manager, SCENE_MAIN_MENU); }

		endPanel();
	}

	/** Items: the Inventory, Trade and Chest screens (CONTEXT.md) **/
	// They only ask: every change is the server's, and shows up here once the
	// scene holds it (single-player and the Host at once, a joined client a
	// round trip later).

	namespace {
		void askItems(SceneManagement::Scene& scene, Sim::ItemAction action, int item = 0, int count = 0, int target = 0) {
			scene.itemRequests.push_back({ action, item, count, target });
		}

		std::string stackLabel(int item, int count) {
			return std::string(Sim::ItemName(item)) + " x" + std::to_string(count);
		}

		// Each item once, with every one of it the stacks hold, in the order the
		// items first appear
		std::vector<Sim::ItemStack> totals(const std::vector<Sim::ItemStack>& stacks) {
			std::vector<Sim::ItemStack> out;
			for (const Sim::ItemStack& stack : stacks) {
				auto it = std::find_if(out.begin(), out.end(), [&](const Sim::ItemStack& s) { return s.item == stack.item; });
				if (it != out.end()) { it->count += stack.count; }
				else { out.push_back(stack); }
			}
			return out;
		}

		// One item's row in a column of a panel: its label, then two buttons.
		// Returns 1 or 2 for the button pressed, 0 for none.
		constexpr float kRowHeight = 0.052f;
		constexpr float kRowStep = 0.058f; // twelve rows end above the bottom buttons
		constexpr float kListTop = 0.16f;

		int itemRow(float x, float width, int row, const std::string& label, const std::string& first, const std::string& second, float top = kListTop) {
			const float y = top + kRowStep * static_cast<float>(row);
			drawText(label, Rectangle{}, Rectangle{ x, y, width * 0.5f, kRowHeight });
			int pressed = 0;
			if (!first.empty() && drawButton(first, Rectangle{}, Rectangle{ x + width * 0.52f, y, width * 0.23f, kRowHeight })) { pressed = 1; }
			if (!second.empty() && drawButton(second, Rectangle{}, Rectangle{ x + width * 0.77f, y, width * 0.23f, kRowHeight })) { pressed = 2; }
			return pressed;
		}

		void columnTitle(float x, float width, const std::string& text, float top = kListTop) {
			drawText(text, Rectangle{}, Rectangle{ x, top - kRowStep, width, kRowHeight });
		}

		std::string playerName(int slot) { return "Player " + std::to_string(slot + 1); }
	}

	static void drawInventory(SceneManagement::Scene& scene) {
		Player* local = Client::LocalPlayer(scene);
		if (local == nullptr) { scene.overlays.Close(Overlay::Inventory); return; }
		const int slot = Client::LocalSlot();

		beginPanel("Inventory", Rectangle{}, Rectangle{ 0.1f, 0.08f, 0.8f, 0.84f });

		const Sim::Inventory& inventory = local->inventory;
		drawText("Inventory (" + std::to_string(inventory.StackCount()) + "/" + std::to_string(inventory.Capacity()) + ")",
			Rectangle{}, Rectangle{ 0.0f, 0.0f, 0.45f, 0.07f });

		// Trading is the Inventory's own button
		std::string trade = "Trade";
		if (scene.TradeOpen(slot)) { trade = "Trade (open)"; }
		else {
			scene.ForEachPlayer([&](int other, Player& player) {
				if (other != slot && player.trade.partner == slot) { trade = "Trade (asked)"; }
			});
		}
		if (drawButton(trade, Rectangle{}, Rectangle{ 0.5f, 0.0f, 0.24f, 0.07f })) { scene.overlays.Open(Overlay::Trade); }
		if (drawButton("Close", Rectangle{}, Rectangle{ 0.76f, 0.0f, 0.24f, 0.07f })) { scene.overlays.Close(Overlay::Inventory); }

		const std::string holding = local->artifact ? std::string("Holding: ") + Sim::ItemName(Sim::ArtifactItemForTier(local->artifactUnlocked)) : "Holding: nothing";
		drawText(holding, Rectangle{}, Rectangle{ 0.0f, 0.075f, 1.0f, 0.05f });

		if (inventory.Empty()) { drawText("Nothing carried. Pick Items up with Interact.", Rectangle{}, Rectangle{ 0.0f, kListTop, 1.0f, kRowHeight }); }

		// Two columns of stacks; each can be dropped one at a time or whole
		const std::vector<Sim::ItemStack>& stacks = inventory.Stacks();
		const int perColumn = (inventory.Capacity() + 1) / 2;
		for (int i = 0; i < static_cast<int>(stacks.size()); ++i) {
			const Sim::ItemStack stack = stacks[static_cast<std::size_t>(i)];
			const float x = i < perColumn ? 0.0f : 0.52f;
			const int pressed = itemRow(x, 0.48f, i % perColumn, stackLabel(stack.item, stack.count), "Drop 1", stack.count > 1 ? "Drop all" : "");
			if (pressed == 1) { askItems(scene, Sim::ItemAction::Drop, stack.item, 1); }
			if (pressed == 2) { askItems(scene, Sim::ItemAction::Drop, stack.item, stack.count); }
		}

		endPanel();
	}

	// The Trade screen. Who to trade with sits in a row at the top; under it,
	// always, the items carried (pick them into the offer), the offer, and the
	// partner's offer. An offer can be made before anyone is asked.
	static void drawTrade(SceneManagement::Scene& scene) {
		Player* local = Client::LocalPlayer(scene);
		if (local == nullptr) { scene.overlays.Close(Overlay::Trade); return; }
		const int slot = Client::LocalSlot();
		Player* partner = scene.PlayerInSlot(local->trade.partner);
		const bool open = scene.TradeOpen(slot);

		beginPanel("Trade", Rectangle{}, Rectangle{ 0.06f, 0.06f, 0.88f, 0.88f });
		drawText("Trade", Rectangle{}, Rectangle{ 0.0f, 0.0f, 0.3f, 0.06f });
		if (drawButton("Back", Rectangle{}, Rectangle{ 0.8f, 0.0f, 0.2f, 0.06f })) { scene.overlays.Close(Overlay::Trade); }

		// --- Who with ---------------------------------------------------------
		constexpr float kWhoY = 0.08f;
		constexpr float kWhoH = 0.06f;
		if (open) {
			drawText("Trading with " + playerName(local->trade.partner), Rectangle{}, Rectangle{ 0.0f, kWhoY, 0.5f, kWhoH });
			// Any change to either offer takes both acceptances back (Scene::SetTradeOffer)
			if (!local->trade.accepted) {
				if (drawButton("Accept", Rectangle{}, Rectangle{ 0.52f, kWhoY, 0.23f, kWhoH })) { askItems(scene, Sim::ItemAction::TradeAccept); }
			}
			else {
				drawText("Accepted, waiting...", Rectangle{}, Rectangle{ 0.52f, kWhoY, 0.23f, kWhoH });
			}
			if (drawButton("Cancel Trade", Rectangle{}, Rectangle{ 0.77f, kWhoY, 0.23f, kWhoH })) { askItems(scene, Sim::ItemAction::TradeCancel); }
		}
		else if (partner != nullptr) {
			drawText("Asked " + playerName(local->trade.partner) + ", waiting for an answer...", Rectangle{}, Rectangle{ 0.0f, kWhoY, 0.75f, kWhoH });
			if (drawButton("Cancel", Rectangle{}, Rectangle{ 0.77f, kWhoY, 0.23f, kWhoH })) { askItems(scene, Sim::ItemAction::TradeCancel); }
		}
		else {
			// One button per other player, side by side: answer their ask, or ask them
			int shown = 0;
			scene.ForEachPlayer([&](int other, Player& player) {
				if (other == slot || shown >= 4) { return; }
				const bool askedUs = player.trade.partner == slot;
				const bool busy = scene.TradeOpen(other);
				const std::string label = busy ? playerName(other) + " is trading" : askedUs ? "Accept " + playerName(other) : "Ask " + playerName(other);
				const Rectangle at = { 0.25f * static_cast<float>(shown++), kWhoY, 0.24f, kWhoH };
				if (busy) { drawText(label, Rectangle{}, at); }
				else if (drawButton(label, Rectangle{}, at)) { askItems(scene, Sim::ItemAction::TradeAsk, 0, 0, other); }
			});
			if (shown == 0) { drawText("No other player here to trade with yet", Rectangle{}, Rectangle{ 0.0f, kWhoY, 1.0f, kWhoH }); }
		}

		// --- Items: carried, offered, theirs ---------------------------------
		constexpr float kTop = 0.24f;
		constexpr float kColumn = 0.32f;
		constexpr float kMine = 0.0f, kOurs = 0.34f, kTheirs = 0.68f;

		columnTitle(kMine, kColumn, "Your items", kTop);
		int row = 0;
		for (const Sim::ItemStack& held : totals(local->inventory.Stacks())) {
			const int offered = local->trade.Offered(held.item);
			const int left = held.count - offered;
			if (left <= 0) { continue; }
			const int pressed = itemRow(kMine, kColumn, row++, stackLabel(held.item, left), "+1", left > 1 ? "+All" : "", kTop);
			if (pressed == 1) { askItems(scene, Sim::ItemAction::TradeOffer, held.item, offered + 1); }
			if (pressed == 2) { askItems(scene, Sim::ItemAction::TradeOffer, held.item, held.count); }
		}
		if (row == 0) {
			drawText(local->inventory.Empty() ? "Nothing carried" : "All of it offered", Rectangle{}, Rectangle{ kMine, kTop, kColumn, kRowHeight });
		}

		columnTitle(kOurs, kColumn, std::string("Your offer") + (local->trade.accepted ? " (accepted)" : ""), kTop);
		row = 0;
		for (const Sim::ItemStack& stack : local->trade.offer) {
			const int pressed = itemRow(kOurs, kColumn, row++, stackLabel(stack.item, stack.count), "-1", "Remove", kTop);
			if (pressed == 1) { askItems(scene, Sim::ItemAction::TradeOffer, stack.item, stack.count - 1); }
			if (pressed == 2) { askItems(scene, Sim::ItemAction::TradeOffer, stack.item, 0); }
		}
		if (row == 0) { drawText("Nothing yet: pick from your items", Rectangle{}, Rectangle{ kOurs, kTop, kColumn, kRowHeight }); }

		if (partner != nullptr) {
			columnTitle(kTheirs, kColumn, playerName(local->trade.partner) + (open && partner->trade.accepted ? " (accepted)" : " offers"), kTop);
			row = 0;
			for (const Sim::ItemStack& stack : partner->trade.offer) {
				drawText(stackLabel(stack.item, stack.count), Rectangle{}, Rectangle{ kTheirs, kTop + kRowStep * static_cast<float>(row++), kColumn, kRowHeight });
			}
			if (row == 0) { drawText("Nothing offered", Rectangle{}, Rectangle{ kTheirs, kTop, kColumn, kRowHeight }); }
		}
		else {
			columnTitle(kTheirs, kColumn, "Their offer", kTop);
			drawText("Ask a player first", Rectangle{}, Rectangle{ kTheirs, kTop, kColumn, kRowHeight });
		}

		endPanel();
	}

	static void drawChest(SceneManagement::Scene& scene) {
		Player* local = Client::LocalPlayer(scene);
		const InteractableObject* chest = local != nullptr ? scene.ChestAt(local->openChest) : nullptr;
		if (chest == nullptr) { scene.overlays.Close(Overlay::Chest); return; }

		beginPanel("Chest", Rectangle{}, Rectangle{ 0.08f, 0.08f, 0.84f, 0.84f });
		drawText(chest->name, Rectangle{}, Rectangle{ 0.0f, 0.0f, 0.5f, 0.07f });
		if (drawButton("Close", Rectangle{}, Rectangle{ 0.78f, 0.0f, 0.22f, 0.07f })) {
			askItems(scene, Sim::ItemAction::ChestClose);
			scene.overlays.Close(Overlay::Chest);
		}

		// The Chest's stacks on the left, ours on the right, each moved one or all at a time
		columnTitle(0.0f, 0.48f, "In the chest (" + std::to_string(chest->items.StackCount()) + "/" + std::to_string(chest->items.Capacity()) + ")");
		int row = 0;
		for (const Sim::ItemStack& stack : totals(chest->items.Stacks())) {
			const int pressed = itemRow(0.0f, 0.48f, row++, stackLabel(stack.item, stack.count), "Take 1", stack.count > 1 ? "Take all" : "");
			if (pressed == 1) { askItems(scene, Sim::ItemAction::ChestTake, stack.item, 1); }
			if (pressed == 2) { askItems(scene, Sim::ItemAction::ChestTake, stack.item, stack.count); }
		}
		if (row == 0) { drawText("Empty", Rectangle{}, Rectangle{ 0.0f, kListTop, 0.48f, kRowHeight }); }

		columnTitle(0.52f, 0.48f, "Carried (" + std::to_string(local->inventory.StackCount()) + "/" + std::to_string(local->inventory.Capacity()) + ")");
		row = 0;
		for (const Sim::ItemStack& stack : totals(local->inventory.Stacks())) {
			const int pressed = itemRow(0.52f, 0.48f, row++, stackLabel(stack.item, stack.count), "Put 1", stack.count > 1 ? "Put all" : "");
			if (pressed == 1) { askItems(scene, Sim::ItemAction::ChestPut, stack.item, 1); }
			if (pressed == 2) { askItems(scene, Sim::ItemAction::ChestPut, stack.item, stack.count); }
		}
		if (row == 0) { drawText("Nothing carried", Rectangle{}, Rectangle{ 0.52f, kListTop, 0.48f, kRowHeight }); }

		endPanel();
	}

	void drawTradeNotice(SceneManagement::Scene& scene) {
		const Player* local = Client::LocalPlayer(scene);
		if (local == nullptr || !scene.overlays.GameplayHasInput()) { return; }
		const int slot = Client::LocalSlot();

		std::string notice;
		if (scene.TradeOpen(slot)) { notice = "Trading with " + playerName(local->trade.partner) + ": press I, then Trade"; }
		else {
			scene.ForEachPlayer([&](int other, Player& player) {
				if (other != slot && player.trade.partner == slot && notice.empty()) { notice = playerName(other) + " wants to trade: press I, then Trade"; }
			});
		}
		if (!notice.empty()) { drawText(notice, Rectangle{}, Rectangle{ 0.25f, 0.04f, 0.5f, 0.05f }); }
	}

	void drawOverlays(SceneManagement::Scene& scene) {

		OverlayStack& overlays = scene.overlays;

		/// Background
		if (overlays.DimsWorld()) {
			Render::Rect({ 0.0f, 0.0f, static_cast<float>(Platform::ScreenWidth()), static_cast<float>(Platform::ScreenHeight()) }, Color{ 20, 20, 20, 200 });
		}

		const std::optional<Overlay> top = overlays.Top();
		if (!top) { return; }

		switch (*top)
		{
		case Overlay::Title:       drawTitle(scene); break;
		case Overlay::Settings:    drawSettings(overlays); break;
		case Overlay::Multiplayer: drawMultiplayer(overlays); break;
		case Overlay::Pause: drawPause(overlays); break;
		case Overlay::MiniGame:    scene.miniGameSession.Draw(); break;
		case Overlay::Jumpscare:    drawJumpScare(overlays); break;
		case Overlay::EndCard:      drawEndCard(overlays); break;
		case Overlay::Inventory:    drawInventory(scene); break;
		case Overlay::Trade:        drawTrade(scene); break;
		case Overlay::Chest:        drawChest(scene); break;
		}
	}
}
