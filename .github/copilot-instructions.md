# Repository Context

This repository currently contains only `README.md`. The project goal is to add wolves to Minecraft Pi - Reborn.

The reference upstream is [MCPI-Revival/minecraft-pi-reborn](https://github.com/MCPI-Revival/minecraft-pi-reborn). It is a modding project around the original game, not a complete source release of the game's implementation: much of the game code remains in its binary. The upstream `symbols/` tree describes reverse-engineered class layouts, virtual methods, and function addresses; it does not provide the method bodies.

This repository has no source tree, package manifest, local build configuration, test suite, or lint configuration yet. The upstream SDK's documented mod workflow uses CMake/Ninja and an ARM32 C++ toolchain, then builds a shared mod library with `cmake -GNinja ..` and `cmake --build .`. Follow the upstream [modding guide](https://github.com/MCPI-Revival/minecraft-pi-reborn/tree/master/docs/modding) and verify the installed SDK version before relying on its ABI details. There is no local single-test or lint command until this project adds those tools.

# Project Goal

Implement wolves as entities that meet these acceptance criteria from `README.md`:

- Wolves spawn and look like wolves.
- Behavior is predictable.
- Wolves are interactable.

The roadmap is to understand the original game's entity behavior, determine where an entity fits alongside existing entities, and establish a basic entity implementation (currently slime as the candidate) before implementing wolves.

# MCPI Reborn Entity Map

Use the upstream symbols and mods as the starting point for entity work:

- The mapped inheritance structure includes `Entity -> Mob -> PathfinderMob`, with animals under `AgableMob -> Animal` and hostiles under `Monster`; existing mapped examples include Pig, Cow, Chicken, Sheep, Zombie, Creeper, Skeleton, and Spider.
- `MobFactory::CreateMob(id, level)` creates mobs; `EntityFactory::CreateEntity(id, level)` handles non-mob entities. `Level::addEntity(entity)` adds an instance to the world. The upstream `mods/src/misc/api.cpp` function `misc_make_entity_from_id` demonstrates this flow.
- Rendering is associated with entity IDs through `EntityRenderDispatcher::assign(id, renderer)`. Mob renderers build on `EntityRenderer`/`MobRenderer` and use model classes.
- Upstream entity IDs are listed in `mods/include/mods/misc/misc.h` (`EntityType`); consult that mapping rather than assuming IDs from another Minecraft edition.
- The upstream modding guide warns that game classes cannot simply be extended like ordinary C++ classes; its wrapper support and object-construction rules matter. Check generated `Custom*` wrappers and the target SDK before choosing an inheritance strategy. Also investigate save/load and multiplayer synchronization: symbol declarations alone do not explain those behaviors.

# Working in This Repository

- Treat the README roadmap and success criteria as the primary project requirements until source code or additional documentation is present.
- Preserve the intended target of Minecraft Pi - Reborn rather than generalizing to unrelated Minecraft editions or forks.
- Reverse-engineer behavior from the matching game binary when the upstream metadata does not reveal an implementation; do not treat symbol declarations as complete source.
- When implementation work begins, establish and document this mod's build and test workflow using the installed MCPI Reborn SDK and its matching ABI.
