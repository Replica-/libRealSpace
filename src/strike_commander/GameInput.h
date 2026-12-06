#pragma once
#include "../engine/InputActionSystem.h"

namespace gamemenu {
// Input actions the game's core does not know. They can be bound in the CONTROLS page of the ESC
// Input actions the game's core does not does not know. They can be bound in the CONTROLS page of the ESC
// menu and are stored with the other bindings.
const InputAction ACTION_THROTTLE_AXIS = CreateAction(InputAction::CUSTOM_ACTION_START, 1); // joystick throttle lever
const InputAction ACTION_RUDDER_AXIS = CreateAction(InputAction::CUSTOM_ACTION_START, 2);   // rudder pedals / twist
const InputAction ACTION_OPEN_MENU = CreateAction(InputAction::CUSTOM_ACTION_START, 3);    // a joystick button for ESC

// Where the CONTROLS page writes the player's bindings, and the defaults written by the engine at every start.
const char *const USER_BINDINGS_FILE = "./assets/bindings.cfg";
const char *const DEFAULT_BINDINGS_FILE = "default_bindings.cfg";

}  // namespace gamemenu
