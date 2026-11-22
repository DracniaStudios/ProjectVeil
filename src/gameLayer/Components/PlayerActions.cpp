#include <Player.h>

#include <Scene.h>

void Player::Interact(SceneManagement::Scene& scene)
{
	// Check buff for increased range
	int interactRange = defaultInteractRange;
	if (auto* rangeBuff = getBuff(BUFF_RANGE);
		rangeBuff && rangeBuff->remaining_time() > 0) {
		interactRange = extendedInteractRange;
	}

	// From the player's own eye along their own look, never the client's camera:
	// the server has no camera, and a joined player's camera is someone else's
	const auto cameraRay = Ray(EyePosition(), this->camera.forward);

	// Pick the CLOSEST candidate along the ray rather than the first one found.
	InteractableObject* closest = nullptr;
	float closestDistance = 0.0f;

	// The nearest thing the look crosses that couldn't be used, for the log: a
	// press that does nothing should say why
	const InteractableObject* passed = nullptr;
	float passedDistance = 0.0f;

	scene.gameMap.ForEachInteractable([&](InteractableObject& obj)
	{
		if (!obj.isEnabled) { return; }

		// The collider, not the box around it, so the crosshair has to actually be
		// on the object rather than merely within its bounds.
		float distance = 0.0f;
		Vector3 normal = {};

		if (!obj.rigidBody3D.Raycast(cameraRay, distance, normal)) { return; }
		if (!obj.isInteractable || distance > static_cast<float>(interactRange))
		{
			if (passed == nullptr || distance < passedDistance) { passed = &obj; passedDistance = distance; }
			return;
		}

		if (closest == nullptr || distance < closestDistance)
		{
			closest = &obj;
			closestDistance = distance;
		}
	});

	const Vector3 eye = EyePosition();
	std::cout << "[Interact] Slot " << Sim::SlotForPlayerId(id) << " at (" << eye.x << ", " << eye.y << ", " << eye.z << ")";
	if (closest != nullptr)
	{
		std::cout << " -> " << closest->name << " (" << closest->id << ") at " << closestDistance << "\n";
		closest->onInteract(scene, *this);
		return;
	}
	std::cout << ": nothing in reach (" << interactRange << ")";
	if (passed != nullptr)
	{
		std::cout << "; the look crosses " << passed->name << " (" << passed->id << ") at " << passedDistance
			<< (!passed->isInteractable ? (passed->isCompleted ? ", already completed" : ", not interactable") : ", too far");
	}
	std::cout << "\n";

	// Using the Artifact with nothing in reach is a Practice run
	//if (artifact && artifact->isEnabled) { scene.StartMiniGame(artifactMode); return; }
}