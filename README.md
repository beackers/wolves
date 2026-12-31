# wolves

Project aim: add wolves to Minecraft Pi - Reborn.

Project roadmap:
* Determine how entities work in the original game
* Plot how a new entitiy would fit in alongside old ones
* Prove a minimal custom mob can pass through the factory and be spawned/interacted with
* Create a basic entity (current candidate: slime) and work out bugs
* Once wild/tame behavior is established, wild wolves should roam in packs of 5-13, staying relatively close and moving in the same direction
* WOLVES :D

SUCCESS IF:
* wolves spawn and look like wolves
* predictable behavior
* interactable

## Entity investigation

MCPI Reborn's upstream repository is a modding SDK around the original game, not a complete source release. The `symbols/` definitions map class layouts and virtual methods, while much of the implementation remains in the game binary.

Findings verified against the locally installed MCPI Reborn 0.1.1 alpha ARM32 game binary and SDK v3.0.4:

* The mob hierarchy includes `Entity -> Mob -> PathfinderMob`, with animals under `AgableMob -> Animal`.
* The SDK provides a `CustomMob` wrapper for implementing a custom `Mob`, but not wrappers for `PathfinderMob` or `Animal`. A `CustomMob` therefore needs its own movement and behavior.
* `MobFactory::CreateMob` creates the built-in mobs for entity IDs 10–13 and 32–36. ID 14 currently returns no mob and is the test mod's candidate ID.
* Entity IDs and renderer slots are different. The Pig has entity ID 12 and renderer slot 8. Mob 14 uses custom renderer slot 100.
* The factory initializes a mob's health from `getMaxHealth()`. A custom factory result must do the same.
* Saving/loading and multiplayer behavior for a custom mob have not been established.

## Mob 14 movement and behavior probe

The custom mob has runtime `Wild` and `Tame` states plus an owner player entity ID. Right-clicking a wild Mob 14 while holding one steak tames it; raw beef takes three right-click feeds. Each feed consumes one item. Raw-beef progress, state, and ownership live only in the mod's wrapper and have not been tested for save/load or multiplayer persistence.

Pig wandering uses `PathfinderMob::updateAi`, which reads PathfinderMob-only state beginning at offset `0xbe0`; invoking it on a `CustomMob` would be unsafe. Instead, wild Mob 14s use `Mob::move` for collision-aware direct steering. Nearby wild wolves within 16 blocks (up to 13) form a temporary group: the lowest entity ID chooses the heading with the game's generic `Mob::updateAi`, while the others align to it, move toward the group's center, and spread apart when crowded. **F5** spawns five test wolves to exercise this behavior. This is flocking-style steering, not full pathfinding, so it does not plan routes around obstacles.

Wild wolves retaliate against the living entity that last hurt them, pursuing it and applying damage every second until it dies or disappears. When tamed, a wolf looks toward its owner and moves to within 10 blocks if the owner gets farther away; it gently tilts its head while looking at the owner. The Survival and Creative game-mode attack hooks remember the owner's latest living target; the wolf pursues it and applies damage every second until that target dies or the owner attacks a different entity. Taming is confirmed with a chat message and the game's `random.pop` sound. These behaviors still need live-game testing; persistence and multiplayer behavior have not been established.

Beef is identified through the installed game's item registry description IDs (`beefRaw` and `beefCooked`), not assumed numeric IDs. Mob 14 has a custom low-poly model with a stepped muzzle and jaw, pointed ears, side-visible eyes, pale chest ruff and belly, darker paws, a contrasting tail tip, animated head/tail, and a diagonal trot. It uses two original 64x32 textures: wild gray and tamed gray with a red collar. Taming still uses chat and the generic `random.pop` sound, not a wolf-specific effect. The model, animations, and texture mapping have not yet been verified in-game.

## Building and testing the behavior probe

The mod uses the SDK installed in `~/.minecraft-pi/sdk/lib/minecraft-pi-reborn/sdk`. With CMake, Ninja, and an ARM32 C++ toolchain installed:

```sh
mkdir -p build
cd build
cmake -GNinja ..
cmake --build .
```

Copy `build/libwolves.so` to the MCPI Reborn profile's `mods/` directory and copy both `assets/mob/wolf*.png` files to that profile's `data/images/mob/` directory. Launch the game and press **F5** to spawn a five-wolf test pack. Right-click a wild wolf while holding steak or raw beef to tame it; the wolf tells you how many raw-beef feeds it has accepted. When tamed, its red collar appears and it tells you that it will follow you. Run `python3 scripts/generate_wolf_texture.py` to regenerate both original textures.

With the API server enabled, `python3 scripts/spawn_test_mob.py` connects to `127.0.0.1:4711`, reads the player's position and rotation, and spawns entity ID 14 two blocks ahead. Use `--host`, `--port`, or `--distance` to override its defaults. The API compatibility mode is global; the script temporarily disables ID translation for the spawn and re-enables it afterward.
