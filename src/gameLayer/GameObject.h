#pragma once
#ifndef GAMEOBJECT_H
#define GAMEOBJECT_H

#include <iostream>
#include <cstdint>
#include <string>
#include <helpers.h>
#include <Physics.h>
#include <Render/RenderTypes.h> // handles only: the simulation never includes Render.h
#include <sim/Items.h>

namespace FMOD { namespace Studio { class EventInstance; } }
namespace SceneManagement { struct Scene; }
struct GameMap;
struct Player;

enum ObjectType
{
	OBJECT_GENERIC,
	OBJECT_PLAYER,
	OBJECT_ENTITY,
	OBJECT_INTERACTABLE,
	OBJECT_ITEM,
	OBJECT_PROJECTILE,
	OBJECT_ENVIRONMENT,
	OBJECT_COUNT
};

/** Game Object Data **/
struct GameObject 
{
	GameObject();
	virtual ~GameObject() = default; // Entities and interactables are destroyed through base pointers

	/// Data
	std::string name = "GameObject";
	std::uint64_t id = 0;

	ObjectType type = OBJECT_GENERIC;

	/// Debug Display
	bool display3DModel = true;
	bool displayDirection = false;
	bool displayCollider = false;
	
	/// Flags
	bool isEnabled = true;
	bool isSelectable = true; // WorldEditor
	bool isDestructible = true;
	bool castsShadow = true;  // Shadow casting is per object, resolved in the shadow pass.

	/// Lifetime
	bool isAlive = true;
	bool pendingDestroy = false; // removal is deferred to the end of the frame

	/// Status
	float lifeSpan = 0;
	float deathSpan = 1;
	void Decay(float time = 1) { deathSpan = time; }

	float baseDamage = 1.0f;

	/// Physics
	Physics3D::RigidBody3D rigidBody3D = {};

	/// Renderer
	std::string modelName = "";   // empty = generated unit cube
	std::string textureName = ""; // empty = material default
	// Handles into the renderer, which owns what they name. None until loadVisuals()
	// binds them (and for good with no presentation installed, as in a headless run);
	// copying an object copies the handles, and nothing is released by destroying it.
	Render::ModelHandle model;
	Render::TextureHandle texture;
	bool usesUnitCube = false; // `model` is the renderer's shared unit cube, not a model asset
	Color defaultColor = WHITE;

	// What the renderer needs to draw this object. A shared unit cube shows the object's
	// texture; an asset model keeps its own materials.
	Render::ModelDraw MakeModelDraw() const
	{
		return { model, usesUnitCube ? texture : Render::TextureHandle{},
			rigidBody3D.translation, rigidBody3D.rotation, rigidBody3D.scale, defaultColor };
	}


	// Record the asset by name and rebind the runtime handle
	void setModel(const std::string& assetName);
	void setTexture(const std::string& assetName);
	// Rebind model + texture handles from modelName/textureName
	void loadVisuals();

	// Audio
	FMOD::Studio::EventInstance* soundInstance = nullptr;
	std::string defaultSound = "test_beep";
	std::string soundParameterName = "Parameter";
	int soundParameterValue = 0;
	bool isLooping = false; // Add File Save

	Vector3 getPosition() const { return rigidBody3D.translation; }
	Quaternion getRotation() const { return rigidBody3D.rotation; }
	Vector3 getVelocity() const { return rigidBody3D.GetVelocity(); }
	Vector3 getSize() const { return rigidBody3D.scale; }
	ObjectType getType() const { return type; }

	virtual void update(SceneManagement::Scene* scene, float deltaTime);
	virtual void onEnable();
	virtual void onDisable();

	// Update State
	virtual void Destroy();
	virtual void onDestroy(SceneManagement::Scene* scene);

	// Save Data
	virtual Json formatToJson();
	virtual bool loadFromJson(Json& j);
	void addCommonToJson(Json& j);
	bool loadCommonFromJson(Json& j);
};

/** Interfaces **/
enum InteractionType
{
	INTERACT_NONE = 0,
	INTERACT_MINIGAME,
	INTERACT_UNLOCK,
	// An Item lying in the world (CONTEXT.md): variation is its ItemId, activator
	// how many. Placed in the World Editor, or dropped by a player.
	INTERACT_ITEM,
	// The room's way out (MultiplayerSplitPlan.md C-3, Q61): a volume a player
	// escapes through once it is unlocked. targetId names its lock, a Target a
	// station opens; with none, it unlocks once every Task station is completed.
	INTERACT_EXIT,
	// A Chest (CONTEXT.md): holds stacks of Items in `items`. Interacting opens
	// it for that player; the server moves items in and out.
	INTERACT_CHEST
};

struct InteractableObject : public GameObject
{
public:
	InteractableObject() = default; // Default constructor
	InteractableObject(InteractionType type, int value);
	InteractableObject(InteractionType type, int value, int activator);

	InteractionType interactType = INTERACT_NONE; // The Type of Interaction
	int variation = 0; // The Variation of the interaction: the MiniGame a Task station starts
	int activator = 0; // The Value Returned on the interaction: an item pickup's value

	// A Task station's Target: the object its MiniGame enables or disables when
	// won. 0 means the station toggles itself. See CONTEXT.md.
	std::uint64_t targetId = 0;

	// A Chest's contents: authored in the World Editor and kept in the World
	// save, changed by players during the round, back as authored after a Full
	// wipe. Empty for anything that isn't a Chest.
	Sim::Inventory items;

	// An Item's ItemId and count (INTERACT_ITEM), with the count never below 1
	int ItemId() const { return variation; }
	int ItemCount() const { return activator > 0 ? activator : 1; }

	// Something a player picks up with Interact: an Item, or an Unlock that hands
	// out the Artifact
	bool IsPickup() const { return interactType == INTERACT_ITEM || interactType == INTERACT_UNLOCK; }

	// An Item a player laid in the world (Scene::DropItem), not one the World save
	// placed. Set only by MakeDroppedItem and never saved: a World save written
	// with one lying in it places it for good.
	bool dropped = false;

	// A dropped Item as it lies at `at`: its model, colour and DroppedItemScale.
	// The server lays it; a joined client restores it under the server's id.
	static InteractableObject MakeDroppedItem(int item, int count, Vector3 at);
	static float DroppedItemScale(int item);

	// The object this station's MiniGame toggles: its Target, or the station itself
	// when it has none. nullptr when the Target no longer exists.
	GameObject* FindMiniGameTarget(GameMap& gameMap);

	// An Exit's lock is open: its lock Target is gone or disabled, or, with no
	// lock named, every Task station in the map is completed. False for anything
	// that isn't an enabled Exit.
	bool IsExitUnlocked(const GameMap& gameMap) const;

	bool isInteractable = true;
	bool isRunningMiniGame = false;

	// Set once the station's minigame has been carried to its score goal. The
	// Director reads it to tell an outstanding objective from a finished one:
	// without it a completed station stays "outstanding" forever and keeps
	// drawing hints, and the slice has no way to say the tasks are done.
	//
	// Distinct from isRunningMiniGame, which is only "occupied right now".
	bool isCompleted = false;

	// The shortest a real win of this station's MiniGame can take, in seconds.
	// The server refuses a Complete that arrives sooner after its grant (rule
	// S-3). Static data: part of the World save and of its content hash.
	static constexpr float kDefaultMinimumSeconds = 3.0f;
	float minimumSeconds = kDefaultMinimumSeconds;

	virtual void update(SceneManagement::Scene* scene, float deltaTime) override
	{
		GameObject::update(scene, deltaTime);
	};
	virtual void onEnable() override {
		GameObject::onEnable();
	};
	virtual void onDisable() override {
		GameObject::onDisable();
	};
	// Plays the station's sound and does what its type says: starts its MiniGame,
	// or unlocks the next one
	// A player interacted with this (Player::Interact): `by` is who did
	virtual void onInteract(SceneManagement::Scene& scene, Player& by);

	// Save Data
	Json formatToJson() override;
	bool loadFromJson(Json& j) override;
};


/** Global Check Functions **/
inline ObjectType getType(void* object)
{
	auto check = static_cast<GameObject*>(object);
	return static_cast<ObjectType>(check->type);
}

inline const char* interactTypeToString(InteractionType type) {
	switch (type) {
		case INTERACT_MINIGAME: return "Mini Game";
		case INTERACT_UNLOCK: return "Unlock";
		case INTERACT_ITEM: return "Item";
		case INTERACT_EXIT: return "Exit";
		case INTERACT_CHEST: return "Chest";
		default: return "None";
	}
}

inline const char* objectTypeToString(int type)
{
	switch (type)
	{
	case OBJECT_PLAYER:      return "Player";
	case OBJECT_ENTITY:      return "Entity";
	case OBJECT_ITEM:        return "Item";
	case OBJECT_PROJECTILE:  return "Projectile";
	case OBJECT_ENVIRONMENT: return "Environment";
	default:                 return "Generic";
	}
}


#endif
