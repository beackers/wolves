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

The custom mob has runtime `Wild` and `Tame` states plus an owner player entity ID. Right-clicking a wild Mob 14 while holding cooked beef, porkchop, chicken, or fish tames it immediately; the raw versions take three right-click feeds. Rotten flesh has no effect. Each accepted feed consumes one item. Raw-meat progress, state, ownership, and stay state live only in the mod's wrapper and have not been tested for save/load or multiplayer persistence.

Pig wandering uses `PathfinderMob::updateAi`, which reads PathfinderMob-only state beginning at offset `0xbe0`; invoking it on a `CustomMob` would be unsafe. Instead, wild Mob 14s use `Mob::move` with direct steering rather than PathfinderMob goals. Nearby wild wolves within 16 blocks (up to 13) form a temporary group led by the lowest entity ID. The leader shares roam destinations with the pack and periodically starts a short faster run; the others move toward that destination, stay near the group center, and spread apart when crowded. Before moving, each wolf samples nearby headings against solid blocking tiles and steers toward the clearest route. **F5** spawns five test wolves to exercise this behavior. This is local obstacle avoidance, not full pathfinding: it can route around nearby walls and objects, but does not plan long routes or guarantee a path through complex terrain.

Wild wolves retaliate against the living entity that last hurt them, and nearby wild packmates (within 16 blocks, up to 13) join that fight. They pursue and apply damage every second until the target dies or disappears. Wild wolves keep away from players inside 8 blocks; a player holding recognized raw or cooked meat draws wolves from up to 12 blocks at a slow approach, stopping 3.5 blocks away without attacking. Rotten flesh is not bait. When tamed, a wolf looks toward its owner and moves after them only while they are moving away and are more than 2.5 blocks away; when the owner stops, the wolf settles into a sit pose. Press **F** near one of your tamed wolves to toggle an explicit stay/follow command. The Survival and Creative game-mode attack hooks remember the owner's latest living target; following wolves pursue it and apply damage every second until that target dies or the owner attacks a different entity. Staying wolves do not pursue owner targets. Taming is confirmed with a chat message and the game's generic `random.pop` sound. The new behavior still needs live-game testing; persistence and multiplayer behavior have not been established.

Meats are identified through the installed game's item registry description IDs (`beefRaw`, `porkchopRaw`, `chickenRaw`, `fishRaw`, and cooked counterparts), not assumed numeric IDs; `rottenFlesh` is explicitly excluded. Mob 14 has a custom low-poly model with a stepped muzzle and jaw, pointed ears, side-visible eyes, pale chest ruff and belly, darker paws, a contrasting tail tip, animated head/tail, and a diagonal trot. It uses two original 64x32 textures: wild gray and tamed gray with a red collar. The model, animations, and texture mapping have not yet been verified in-game.

### Sound and petting

The target binary and the installed override library have no wolf/dog bark, growl, whine, or heart/love particle names. Taming uses `random.pop` and petting uses `random.pop2`; both are generic UI-like cues, not wolf sounds. Do not substitute pig/cow sounds as if they were wolf audio. A custom wolf sound would require adding compatible audio assets and finding a supported sound-registration/loading path.

Press **P** while aiming at a tamed wolf within 4 blocks to start a short petting action. `Minecraft::hit_result.entity` supplies the aimed-at entity, and the player's right-arm pose is temporarily overlaid through the `PlayerRenderer`/`HumanoidModel::setupAnim` hooks; the normal animation resumes when petting ends. Three red pixel hearts float upward above the wolf for the same interval.

The SDK exposes `Level::addParticle` by string name, but it does not expose a particle constructor/engine insertion API, and the target has no heart particle type. Therefore, the prototype renders the floating hearts as small custom model-part sprites above the wolf rather than inserting native `Particle` objects into the particle engine. This gives the visual effect but is not a reusable world particle system. Petting state/animation remains client-side prototype behavior; test multiplayer before relying on it.

## Building and testing the behavior probe

The mod uses the SDK installed in `~/.minecraft-pi/sdk/lib/minecraft-pi-reborn/sdk`. With CMake, Ninja, and an ARM32 C++ toolchain installed:

```sh
mkdir -p build
cd build
cmake -GNinja ..
cmake --build .
```

Copy `build/libwolves.so` to the MCPI Reborn profile's `mods/` directory and copy both `assets/mob/wolf*.png` files to that profile's `data/images/mob/` directory. Launch the game and press **F5** to spawn a five-wolf test pack. Right-click a wild wolf while holding cooked meat to tame it immediately or raw meat three times; rotten flesh does nothing. When tamed, its red collar appears. Press **F** near an owned wolf to toggle stay/follow, or aim at a tamed wolf within 4 blocks and press **P** to pet it. Run `python3 scripts/generate_wolf_texture.py` to regenerate both original textures.

With the API server enabled, `python3 scripts/spawn_test_mob.py` connects to `127.0.0.1:4711`, reads the player's position and rotation, and spawns entity ID 14 two blocks ahead. Use `--host`, `--port`, or `--distance` to override its defaults. The API compatibility mode is global; the script temporarily disables ID translation for the spawn and re-enables it afterward.
