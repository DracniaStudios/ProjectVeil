#include "WorldEditor.h"
#include <imgui.h>

namespace Editor {

void WorldEditor::ShowPlayerData(Player* player)
{

	/// Begin Player Window
	ImGui::Begin("Player Data");

	std::string dataString = "Player";
	dataString += " Data";
	ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.0f, 1.0f), "%s", dataString.c_str());
	ImGui::Text("Name: %s", player->name.c_str());
	ImGui::Text("ID: %d", static_cast<int>(player->id));
	ImGui::Spacing();


	/// Show Rigidbody Data. Inside a MiniGame the player is that game's cursor,
	/// shown in the Mini Game Data window instead.
	{
		ImGui::Checkbox("RigidBody is Enabled: ", &player->rigidBody3D.isEnabled);
		ImGui::Text("Player Forward: (%.2f, %.2f, %.2f)", player->rigidBody3D.forward.x, player->rigidBody3D.forward.y, player->rigidBody3D.forward.z);

		//ImGui::Text("Player Position 3D: (%.2f, %.2f, %.2f)", player->rigidBody3D.translation.x, player->rigidBody3D.translation.y, player->rigidBody3D.translation.z);
		Vector3 stagePosition = player->rigidBody3D.getPosition();
		if (ImGui::InputFloat3("Player Position 3D", &stagePosition.x)) {
			player->rigidBody3D.Teleport(stagePosition);
		}

		Vector3 stageSpawnPosition = player->getSpawnPoint();
		if (ImGui::InputFloat3("Player Spawn Position", &stageSpawnPosition.x)) {
			player->setSpawnPoint(stageSpawnPosition);
		}


		//ImGui::Text("Player Velocity 3D: (%.2f, %.2f, %.2f)", player->rigidBody3D.GetVelocity().x, player->rigidBody3D.GetVelocity().y, player->rigidBody3D.GetVelocity().z);
		Vector3 stageVelocity = player->rigidBody3D.GetVelocity();
		if (ImGui::InputFloat3("Player Vecocity 3D", &stageVelocity.x)) {
			player->rigidBody3D.velocity = stageVelocity;
		}

		ImGui::Text("Player Scale 3D: (%.2f, %.2f, %.2f)", player->rigidBody3D.scale.x, player->rigidBody3D.scale.y, player->rigidBody3D.scale.z);

		if (ImGui::Button("Player To Camera")) {
			player->rigidBody3D.Teleport(SceneManagement::SceneManager::getInstance().camera3D.position);
		}

	}
	ImGui::Spacing();

	ImGui::TextColored(ImVec4(0.0f, 1.0f, 1.0f, 1.0f), "Status");
	ImGui::Checkbox("Is Alive", &player->isAlive);
	ImGui::Text("Life Span: %f", player->lifeSpan);
	ImGui::Text("Life End: %f", player->deathSpan);
	ImGui::InputInt("Artifact Mode: %d", &player->artifactMode);
	ImGui::InputInt("Artifact Unlocked: %d", &player->artifactUnlocked);
	ImGui::Spacing();

	/// The inventory, and a way to fill it for testing Trades and Chests
	ImGui::TextColored(ImVec4(0.0f, 1.0f, 1.0f, 1.0f), "Inventory (%d/%d)", player->inventory.StackCount(), player->inventory.Capacity());
	for (const Sim::ItemStack& stack : player->inventory.Stacks()) { ImGui::BulletText("%s x%d", Sim::ItemName(stack.item), stack.count); }
	if (player->trade.partner >= 0) { ImGui::Text("Trade with Slot %d%s", player->trade.partner, player->trade.accepted ? " (accepted)" : ""); }
	if (player->openChest >= 0) { ImGui::Text("Chest %d open", player->openChest); }
	{
		static int giveItem = Sim::ITEM_BATTERY;
		static int giveCount = 1;
		if (ImGui::BeginCombo("Give Item", Sim::ItemName(giveItem))) {
			for (int item = 0; item < Sim::ITEM_COUNT; ++item) {
				if (ImGui::Selectable(Sim::ItemName(item), item == giveItem)) { giveItem = item; }
			}
			ImGui::EndCombo();
		}
		ImGui::InputInt("Give Count", &giveCount);
		giveCount = giveCount < 1 ? 1 : giveCount;
		// The server's player in single-player and on the Host; a joined client's
		// copy is overwritten by the next item state
		if (ImGui::Button("Give")) {
			player->inventory.Add(giveItem, giveCount);
			player->SyncArtifactFromInventory();
		}
		ImGui::SameLine();
		if (ImGui::Button("Empty Inventory")) {
			player->inventory.Clear();
			player->SyncArtifactFromInventory();
		}
	}
	ImGui::Spacing();

	/// Show Player Directional Data and Flags
	ImGui::TextColored(ImVec4(0.0f, 1.0f, 1.0f, 1.0f), "Flags");
	ImGui::Checkbox("isEnabled", &player->rigidBody3D.isEnabled);
	ImGui::Checkbox("isStatic", &player->rigidBody3D.isStatic);
	ImGui::Checkbox("isVisible", &player->display3DModel);
	ImGui::Checkbox("Show Collider", &player->displayCollider);
	ImGui::Checkbox("Up Touch", &player->rigidBody3D.upTouch);
	ImGui::Checkbox("Down Touch", &player->rigidBody3D.downTouch);
	ImGui::Checkbox("Left Touch", &player->rigidBody3D.leftTouch);
	ImGui::Checkbox("Right Touch", &player->rigidBody3D.rightTouch);
	ImGui::Checkbox("Front Touch", &player->rigidBody3D.frontTouch);
	ImGui::Checkbox("Back Touch", &player->rigidBody3D.backTouch);
	ImGui::Spacing();

	ImGui::TextColored(ImVec4(0.0f, 1.0f, 1.0f, 1.0f), "Status");
	ImGui::Text("Max Health: (%.2f)", player->maxHealth);
	ImGui::Text("Max Stamina: (%.2f)", player->maxStamina);
	ImGui::Text("Base Speed: (%.2f)", player->baseSpeed);
	ImGui::Text("Current Speed: (%.2f)", player->currentSpeed);
	ImGui::Spacing();

	ImGui::TextColored(ImVec4(0.0f, 1.0f, 1.0f, 1.0f), "Combat");
	ImGui::Checkbox("Is Firing: ", &player->isFiring);
	ImGui::Checkbox("Force Firing: ", &player->forceFire);
	ImGui::Spacing();

	ImGui::Separator();

	ImGui::TextColored(ImVec4(0.0f, 1.0f, 1.0f, 1.0f), "Change Data");
	if (ImGui::Button("Hurt Player")) { player->health -= 1; }
	if (ImGui::Button("Drain Stamina")) { player->stamina -= 1; }
	ImGui::InputFloat("Player Health: ", &player->health, 1, 1);
	ImGui::InputFloat("Player Stamina: ", &player->stamina, 1, 1);

	ImGui::End();

}
}
