#include <Player.h>

#include <Scene.h>

namespace {
	// What a look ray hits among the interactables: the nearest one it can use,
	// and the nearest one it crosses that it can't (out of reach or not
	// interactable), so a press that does nothing can say why
	struct InteractHits
	{
		InteractableObject* usable = nullptr;
		float usableDistance = 0.0f;
		const InteractableObject* missed = nullptr;
		float missedDistance = 0.0f;
	};

	InteractHits FindInteractHits(GameMap& map, Ray ray, float reach)
	{
		InteractHits hits;
		map.ForEachInteractable([&](InteractableObject& obj)
		{
			if (!obj.isEnabled) { return; }

			// The collider, not the box around it, so the crosshair has to actually be
			// on the object rather than merely within its bounds.
			float distance = 0.0f;
			Vector3 normal = {};
			if (!obj.rigidBody3D.Raycast(ray, distance, normal)) { return; }

			// The CLOSEST candidate along the ray rather than the first one found
			if (!obj.isInteractable || distance > reach)
			{
				if (hits.missed == nullptr || distance < hits.missedDistance) { hits.missed = &obj; hits.missedDistance = distance; }
			}
			else if (hits.usable == nullptr || distance < hits.usableDistance)
			{
				hits.usable = &obj;
				hits.usableDistance = distance;
			}
		});
		return hits;
	}

	// One line per press: what it used, or why it used nothing
	void LogInteract(int slot, Vector3 eye, const InteractHits& hits, int reach)
	{
		std::cout << "[Interact] Slot " << slot << " at (" << eye.x << ", " << eye.y << ", " << eye.z << ")";
		if (hits.usable != nullptr)
		{
			std::cout << " -> " << hits.usable->name << " (" << hits.usable->id << ") at " << hits.usableDistance << "\n";
			return;
		}
		std::cout << ": nothing in reach (" << reach << ")";
		if (const InteractableObject* missed = hits.missed)
		{
			std::cout << "; the look crosses " << missed->name << " (" << missed->id << ") at " << hits.missedDistance
				<< (!missed->isInteractable ? (missed->isCompleted ? ", already completed" : ", not interactable") : ", too far");
		}
		std::cout << "\n";
	}
}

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
	const InteractHits hits = FindInteractHits(scene.gameMap, Ray(EyePosition(), camera.forward), static_cast<float>(interactRange));
	LogInteract(Sim::SlotForPlayerId(id), EyePosition(), hits, interactRange);
	if (hits.usable != nullptr) { hits.usable->onInteract(scene, *this); }

	// Using the Artifact with nothing in reach is a Practice run
	//if (artifact && artifact->isEnabled) { scene.StartMiniGame(artifactMode); return; }
}
