#pragma once
#ifndef ITEM_TEST_SCENES_H
#define ITEM_TEST_SCENES_H

// The room the Item suites play in (InventoryTests, RemoteClientTests): built
// the same way every time, so a Host and a joined client hash it the same.

#include <raylib.h>

#include <Scene.h>
#include <sim/Items.h>

// Nothing but one Chest, holding `count` of `item`, four units in front of the
// spawn point. Its players float where they stand (no gravity, no floor).
inline SceneManagement::Scene* ChestRoom(int item, int count)
{
	SceneManagement::Scene* scene = SceneManagement::Scene_new();
	scene->SetSpawnPoint(Vector3(0, 1, 0));

	InteractableObject chest(INTERACT_CHEST, 0, 0);
	chest.name = "Chest";
	chest.items.Add(item, count);
	chest.rigidBody3D.Teleport(Vector3(0, 1, 4));
	chest.rigidBody3D.isStatic = true;
	scene->gameMap.SpawnInteractable(chest);

	scene->OnWorldLoaded();
	scene->ForEachPlayer([](int, Player& p) { p.rigidBody3D.SetGravity(0, 0, 0); p.rigidBody3D.SyncBroadPhaseBox(); });
	return scene;
}

#endif
