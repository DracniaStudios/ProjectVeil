# Project Veil

A first-person horror game with an in-engine World Editor. This glossary gives each game concept one name, so code, docs and agents use the same word for it.

## Language

### Screen and input

**Overlay**:
A 2D layer drawn over the world that takes player input away from gameplay while it is open, such as a menu or a running MiniGame. Overlays stack: closing one returns to the one beneath it.
_Avoid_: 2D mode, 2D active, menu mode

**Main Menu**:
The scene the game starts in. It opens the Title overlay when it is built, and its world keeps running behind it.
_Avoid_: title, title screen

**Title**:
The Overlay holding Play, Multiplayer, Settings and Exit, opened by the Main Menu scene. It closes only when the scene changes.
_Avoid_: main menu (that is the scene)

**Pause**:
The Overlay that stops the game. In single-player it freezes the world; in multiplayer the shared world keeps running.
_Avoid_: menu

### MiniGames

**MiniGame**:
A short 2D game the player plays inside an Overlay. Each round ends Won or Lost; a Lost round restarts fresh, so only the player can walk away from one.
_Avoid_: mini game, minigame overlay

**Task station**:
An interactable in the world that starts a MiniGame. Winning there completes the station and toggles its Target.
_Avoid_: terminal, machine

**Target**:
The door or other object a Task station's MiniGame enables or disables when won. A station with no Target toggles itself.
_Avoid_: activator

**Practice run**:
A MiniGame started from the Artifact instead of a Task station. Winning grants the game's buff but completes nothing and toggles nothing.
_Avoid_: replay

### World

**Spawn**:
Adding a new object to the world, made from a prototype. It gets a new id and starts enabled, with full health; the prototype is left as it was.
_Avoid_: create, add, save (Save writes to disk)

**Restore**:
Putting an object back into the world exactly as it was saved, under its saved id. Nothing is reset: a door saved shut stays shut, and a hurt Stalker stays hurt.
_Avoid_: load (that is the whole save file), respawn

**Destroy**:
Taking an object out of the world. It leaves at the end of the frame, never partway through one.
_Avoid_: delete, erase, remove

**Clear**:
Emptying the whole world at once, before a new world is built or a save is loaded. Ids start over.
_Avoid_: reset, wipe

**World lighting**:
The lights, atmosphere, exposure and shadows a world is authored with, kept in its World save, so each scene is lit its own way. A Setting can change how it looks on screen, never what the world holds.
_Avoid_: lighting settings, graphics settings

### Items

**Item**:
A thing a player can carry, known only by its ItemId: two of the same id are the same thing, so they stack, up to the item's stack size. An Item lies in the world until a player picks it up with Interact, and goes back into the world when a player drops it.
_Avoid_: pickup (that is an Item or Unlock lying in the world), object

**Artifact**:
The Item that unlocks MiniGames, one ItemId per tier. A player holds the highest Artifact in their Inventory in front of them, and its tier gates the Task stations they can claim. An Unlock pickup hands it out, replacing a lower one; dropped or traded, it takes its tier with it.
_Avoid_: cube, Rubik's cube

**Inventory**:
The stacks of Items a player carries, at most twelve. The server's to change; a player only asks.
_Avoid_: bag, backpack

**Chest**:
A world object that holds stacks of Items. A player opens one with Interact and moves Items in and out while standing near it. What it holds at the start is authored in its World save; a Full wipe puts that back.
_Avoid_: container, box, storage

**Trade**:
Two players swapping Items. It opens once each has asked the other, from the Inventory's Trade button. Each side offers stacks; changing either offer takes both acceptances back, and the swap happens whole, or not at all, once both accept.
_Avoid_: exchange, give

### Saves

**Game save**:
A play session as it stood when the player left: the world, anything still in flight, and the player. Loading one Clears the world and Restores everything in it.
_Avoid_: save file, savegame

**World save**:
A level as authored in the World Editor: its objects and lighting, with no player and nothing in flight. Loading one replaces the world and leaves the player as they were.
_Avoid_: scene, map file, level file

**World state**:
Which Task stations in a world are completed. The Host keeps it between sessions. Each Target's state follows from it and is never stored.
_Avoid_: progress, world save (that is the authored level)

**World store**:
Where a world's state is kept: the World save files in single-player, a SpacetimeDB database for a Host. Only the server reads or writes it.
_Avoid_: database, backend, save system

### Settings

**Setting**:
One of the player's own choices about how the game plays, looks and sounds, shared by every scene and kept apart from any save. It adjusts how a world is shown or heard, never the world itself.
_Avoid_: option, preference, config

### Multiplayer

**Host**:
The game that runs the server in its own process and plays on it as Slot 0. Other players join it by address.
_Avoid_: server (the headless veil-server comes later), listen server, owner

**Slot**:
A player's place on the Host, numbered from 0 and given when they join. The simulation knows players only by Slot, never as "local".
_Avoid_: player id, player index

**Full wipe**:
Putting a round back to its start after a catch: every player to spawn, the World state and Director memory cleared, the stalker back to Patrol. Objects keep their ids, so it is not a Clear.
_Avoid_: reset, restart, respawn
