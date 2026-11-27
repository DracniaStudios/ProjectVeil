#pragma once
#ifndef INPUT_SYSTEM_H
#define INPUT_SYSTEM_H

#include <raylib.h> // not used here; tests and callers get raylib's KEY_* names through this header
#include <cstdint>
#include <vector>
#include <string>

namespace InputSystem {

	enum ActionType : uint8_t {
		NO_ACTION = 0,

		// Move Actions
		ACTION_MOVE_FORWARD,
		ACTION_MOVE_BACKWARD,
		ACTION_MOVE_RIGHT,
		ACTION_MOVE_LEFT,

		ACTION_MOVE_CROUCH,
		ACTION_MOVE_SPRINT,
		ACTION_MOVE_INTERACT,
		ACTION_MOVE_JUMP,

		// Artifact Actions
		ACTION_USE_ARTIFACT,
		ACTION_USE_ARTIFACT_RIGHT,
		ACTION_USE_ARTIFACT_LEFT,

		// Item Actions
		ACTION_USE_ITEM,
		ACTION_USE_ITEM2,
		ACTION_USE_FLASHLIGHT,

		// Editor Actions
		ACTION_EDITOR_UP,
		ACTION_EDITOR_DOWN,

		// Menu Actions
		ACTION_UI_BACK, // Backs out of the overlay on top
		ACTION_UI_PAUSE,
		ACTION_UI_INVENTORY, // Opens and closes the Inventory

		MAX_ACTION
	};

	struct InputAction {
		std::string name = "";
		bool isEnabled = true;
		int id = NO_ACTION;
		int key = 0; // Platform::Key value, 0 = none
		int button = -1; // -1 = no gamepad binding
	};

	class InputSystem
	{
	private:
		InputSystem();

		std::vector<int> pressedKeys; // Keys pressed this frame, in press order
		std::vector<int> heldKeys;    // Keys currently held down
	public:
		InputSystem(const InputSystem&) = delete;
		InputSystem& operator=(const InputSystem&) = delete;
		InputSystem(InputSystem&&) = delete;
		InputSystem& operator=(InputSystem&&) = delete;

		static InputSystem& getInstance() {
			static InputSystem instance;
			return instance;
		}
		std::vector<InputAction> inputActions; // Indexed by ActionType
		int gamepadIndex = 0;

		// Call once per frame, before the scene update
		void Update();

		// Action Functions
		bool IsActionDown(int action);
		bool IsActionPressed(int action);
		bool IsActionReleased(int action);

		InputAction* GetAction(int action);

		void SetDefaultActions(void);
		void SetAction(int action, int key, int button);
		void CreateAction(int action, const std::string& name, int key, int button);

		// Key Functions
		const std::vector<int>& GetPressedKeys() const { return pressedKeys; } // Keys pressed this frame
		const std::vector<int>& GetHeldKeys() const { return heldKeys; }       // Keys currently held down
		int GetLastPressedKey() const { return pressedKeys.empty() ? 0 : pressedKeys.back(); } // 0 (Key::Null) if none this frame
	};
}
#endif
