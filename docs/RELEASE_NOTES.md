# December 2026

Release notes for Project Veil covering changes merged to `main` from November 1 to December 1, 2026.

## New Features

- **Vertical slice: the Stalker now ends your run on contact.** The Stalker no longer kills you just for getting close. It has to catch you while chasing, and when it does you get the jumpscare and go back to the start of the tutorial. (#124, ef6554a)

## Improvements

- **Pause and Jumpscare screens are named correctly.** These two overlays now show their real names in the editor and debug tools instead of "Unknown". (857fcdd)
- **Smoother play with less console spam.** The game no longer writes three debug lines for every footstep, so the console stays readable and there is less per-frame work. (#131)
- **Groundwork for multiplayer.** The engine now includes the networking and entity libraries that upcoming multiplayer features will be built on (GameNetworkingSockets, EnTT, Flecs and serialize), and Steam support is turned on. Nothing changes in gameplay yet. If you build from source offline, configure with `-DVEIL_BUILD_GNS=OFF`. (c4b001d)

## Bug Fixes

- **Gamepad: the artifact button no longer clashes with Back.** Using an artifact and going Back were mapped to the same controller button. Using an artifact is now on the left bumper (LB / L1). (#132)
- **The Stalker no longer freezes in scenes without a player.** In the World Editor or a menu backdrop, the Stalker now keeps reacting to sounds instead of standing still. If it was saved mid-chase, it switches to hunting instead of chasing nobody. (#132)
- **No more crash when drawing the Stalker's debug view with no scene loaded.** The debug view checks that a scene is loaded before drawing the Stalker's sound markers. (#124)
- **Editor object colours stay in range.** Typing a colour value below 0 or above 255 in the Object Browser used to give you a random colour. Values are now limited to 0–255. (#134)

## Internal Changes

- The test runner works again after the engine was reorganised into per-system folders, and the README now explains how to run tests and gives a build command that works. (#132)
- Compiler-warning cleanup (unused parameters, variables and fields) in editor inspectors, physics, the Stalker, GameObject and the emitter tests. (#126, #129)
- README updates: vendored library list (including the Steamworks SDK), removed broken links to missing docs, and an updated project context document. (#124, #130, #134, 4f41a59)
