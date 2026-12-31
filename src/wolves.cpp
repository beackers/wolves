#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

#include <libreborn/log.h>
#include <libreborn/patch.h>

#include <mods/input/input.h>
#include <mods/misc/misc.h>

#include <symbols/CreativeMode.h>
#include <symbols/Entity.h>
#include <symbols/EntityRenderDispatcher.h>
#include <symbols/GameMode.h>
#include <symbols/Inventory.h>
#include <symbols/Item.h>
#include <symbols/ItemInstance.h>
#include <symbols/Level.h>
#include <symbols/Minecraft.h>
#include <symbols/Mob.h>
#include <symbols/MobFactory.h>
#include <symbols/Player.h>
#include <symbols/SurvivalMode.h>

#include "wolf_model.h"

namespace {

constexpr int test_mob_entity_id = 14;
constexpr int test_pack_size = 5;
constexpr int max_pack_size = 13;
constexpr int raw_beef_bites_to_tame = 3;
constexpr float pack_radius = 16.0f;
constexpr float pack_speed = 0.075f;
constexpr float follow_speed = 0.12f;
constexpr float attack_reach = 1.6f;
constexpr int attack_interval_ticks = 20;

enum class MobState {
    Wild,
    Tame,
};

std::unordered_map<int, int> owner_attack_targets;

struct TestMob;

void update_wild(TestMob *wolf);
void update_tame(TestMob *wolf);

struct TestMob final : CustomMob {
    explicit TestMob(Level *level): CustomMob(level) {
        self->renderer_id = wolves::renderer_id;
        self->texture = wolves::texture_path;
    }

    int getEntityTypeId() const override {
        return test_mob_entity_id;
    }

    int getMaxHealth() override {
        return 10;
    }

    void updateAi() override;
    bool hurt(Entity *attacker, int damage) override;
    bool interact(Player *player) override;

    MobState state = MobState::Wild;
    int owner_player_entity_id = -1;
    int attack_target_entity_id = -1;
    int attack_cooldown = 0;
    int wild_attacker_entity_id = -1;
    int raw_taming_bites = 0;
    bool looking_at_owner = false;
};

float horizontal_distance_squared(float first_x, float first_z, float second_x, float second_z) {
    const float dx = first_x - second_x;
    const float dz = first_z - second_z;
    return dx * dx + dz * dz;
}

void look_at(Mob *mob, float x, float z) {
    const float dx = x - mob->x;
    const float dz = z - mob->z;
    if (dx * dx + dz * dz < 0.0001f) {
        return;
    }

    constexpr float radians_to_degrees = 57.29577951308232f;
    mob->setRot(std::atan2(-dx, dz) * radians_to_degrees, mob->pitch);
}

void look_in_direction(Mob *mob, float dx, float dz) {
    if (dx * dx + dz * dz < 0.0001f) {
        return;
    }

    constexpr float radians_to_degrees = 57.29577951308232f;
    mob->setRot(std::atan2(-dx, dz) * radians_to_degrees, mob->pitch);
}

void stop_horizontal(Mob *mob) {
    mob->velocity_x = 0.0f;
    mob->velocity_z = 0.0f;
}

void move_toward(Mob *mob, float x, float z, float stop_distance, float speed) {
    const float dx = x - mob->x;
    const float dz = z - mob->z;
    const float distance = std::hypot(dx, dz);
    if (distance <= stop_distance || distance < 0.0001f) {
        stop_horizontal(mob);
        return;
    }

    const float travel = std::min(speed, distance - stop_distance);
    mob->move(dx / distance * travel, 0.0f, dz / distance * travel);
}

enum class BeefKind {
    None,
    Raw,
    Cooked,
};

BeefKind get_selected_beef(Player *player, ItemInstance **selected_stack) {
    if (player->inventory == nullptr) {
        return BeefKind::None;
    }

    ItemInstance *stack = player->inventory->getSelected();
    if (stack == nullptr || stack->isNull() || stack->count <= 0 || stack->id < 0 || stack->id >= 512) {
        return BeefKind::None;
    }

    Item *item = Item::items[stack->id];
    if (item == nullptr) {
        return BeefKind::None;
    }

    *selected_stack = stack;
    if (item->description_id.find("beefCooked") != std::string::npos) {
        return BeefKind::Cooked;
    }
    if (item->description_id.find("beefRaw") != std::string::npos) {
        return BeefKind::Raw;
    }
    return BeefKind::None;
}

void consume_one(ItemInstance *stack) {
    --stack->count;
    if (stack->count <= 0) {
        stack->setNull();
    }
}

TestMob *test_mob_from_entity(Entity *entity) {
    if (entity == nullptr || entity->getEntityTypeId() != test_mob_entity_id) {
        return nullptr;
    }

    CustomMob *wrapper = custom_get<CustomMob>(reinterpret_cast<Mob *>(entity));
    return wrapper == nullptr ? nullptr : static_cast<TestMob *>(wrapper);
}

std::vector<TestMob *> find_pack(TestMob *wolf) {
    std::vector<std::pair<float, TestMob *>> nearby;
    Mob *mob = wolf->self;
    nearby.emplace_back(0.0f, wolf);

    for (Entity *entity : mob->level->entities) {
        if (entity == nullptr || entity == reinterpret_cast<Entity *>(mob)) {
            continue;
        }

        TestMob *candidate = test_mob_from_entity(entity);
        if (candidate == nullptr || candidate->state != MobState::Wild || !entity->isAlive()) {
            continue;
        }

        const float distance_squared = horizontal_distance_squared(mob->x, mob->z, entity->x, entity->z);
        if (distance_squared <= pack_radius * pack_radius) {
            nearby.emplace_back(distance_squared, candidate);
        }
    }

    std::sort(nearby.begin(), nearby.end(), [](const auto &left, const auto &right) {
        if (left.first != right.first) {
            return left.first < right.first;
        }
        return left.second->self->id < right.second->self->id;
    });
    if (nearby.size() > max_pack_size) {
        nearby.resize(max_pack_size);
    }

    std::vector<TestMob *> pack;
    pack.reserve(nearby.size());
    for (const auto &entry : nearby) {
        pack.push_back(entry.second);
    }
    return pack;
}

void update_wild(TestMob *wolf) {
    Mob *mob = wolf->self;
    if (wolf->wild_attacker_entity_id >= 0) {
        Entity *attacker = mob->level->getEntity(wolf->wild_attacker_entity_id);
        if (attacker == nullptr || !attacker->isAlive() || attacker->id == mob->id) {
            wolf->wild_attacker_entity_id = -1;
            wolf->attack_target_entity_id = -1;
        } else {
            if (wolf->attack_target_entity_id != attacker->id) {
                wolf->attack_target_entity_id = attacker->id;
                wolf->attack_cooldown = 0;
            }

            look_at(mob, attacker->x, attacker->z);
            const float distance_squared = horizontal_distance_squared(mob->x, mob->z, attacker->x, attacker->z);
            if (distance_squared > attack_reach * attack_reach) {
                move_toward(mob, attacker->x, attacker->z, attack_reach, follow_speed);
            } else if (wolf->attack_cooldown == 0) {
                attacker->hurt(reinterpret_cast<Entity *>(mob), 2);
                wolf->attack_cooldown = attack_interval_ticks;
            }
            return;
        }
    }

    wolf->attack_target_entity_id = -1;
    const std::vector<TestMob *> pack = find_pack(wolf);
    TestMob *leader = *std::min_element(pack.begin(), pack.end(), [](TestMob *left, TestMob *right) {
        return left->self->id < right->self->id;
    });

    if (leader == wolf) {
        Mob_updateAi->get(false)(mob);
    }

    float center_x = 0.0f;
    float center_z = 0.0f;
    for (TestMob *member : pack) {
        center_x += member->self->x;
        center_z += member->self->z;
    }
    center_x /= static_cast<float>(pack.size());
    center_z /= static_cast<float>(pack.size());

    constexpr float degrees_to_radians = 0.017453292519943295f;
    const float leader_yaw = leader->self->yaw * degrees_to_radians;
    float steer_x = -std::sin(leader_yaw);
    float steer_z = std::cos(leader_yaw);

    const float center_dx = center_x - mob->x;
    const float center_dz = center_z - mob->z;
    const float center_distance = std::hypot(center_dx, center_dz);
    if (leader != wolf && center_distance > 2.0f) {
        const float cohesion = std::min(0.9f, (center_distance - 2.0f) * 0.15f);
        steer_x += center_dx / center_distance * cohesion;
        steer_z += center_dz / center_distance * cohesion;
    }

    for (TestMob *member : pack) {
        if (member == wolf) {
            continue;
        }

        const float dx = mob->x - member->self->x;
        const float dz = mob->z - member->self->z;
        const float distance = std::hypot(dx, dz);
        if (distance > 0.0001f && distance < 1.8f) {
            const float separation = (1.8f - distance) / 1.8f * 0.8f;
            steer_x += dx / distance * separation;
            steer_z += dz / distance * separation;
        }
    }

    const float steer_length = std::hypot(steer_x, steer_z);
    if (steer_length < 0.0001f) {
        steer_x = -std::sin(leader_yaw);
        steer_z = std::cos(leader_yaw);
    } else {
        steer_x /= steer_length;
        steer_z /= steer_length;
    }

    if (leader != wolf) {
        look_in_direction(mob, steer_x, steer_z);
    }
    mob->move(steer_x * pack_speed, 0.0f, steer_z * pack_speed);
}

Entity *get_owner_attack_target(TestMob *wolf, Player *owner) {
    const auto target_entry = owner_attack_targets.find(owner->id);
    if (target_entry == owner_attack_targets.end()) {
        return nullptr;
    }

    Mob *mob = wolf->self;
    Entity *target = mob->level->getEntity(target_entry->second);
    if (target == nullptr || !target->isAlive()) {
        owner_attack_targets.erase(target_entry);
        return nullptr;
    }
    if (target->id == mob->id || target->id == owner->id) {
        return nullptr;
    }
    return target;
}

void update_tame(TestMob *wolf) {
    Mob *mob = wolf->self;
    wolf->looking_at_owner = false;
    Entity *owner_entity = mob->level->getEntity(wolf->owner_player_entity_id);
    if (owner_entity == nullptr || !owner_entity->isAlive() || !owner_entity->isPlayer()) {
        stop_horizontal(mob);
        wolf->attack_target_entity_id = -1;
        return;
    }

    Player *owner = reinterpret_cast<Player *>(owner_entity);
    Entity *target = get_owner_attack_target(wolf, owner);
    if (target != nullptr) {
        if (wolf->attack_target_entity_id != target->id) {
            wolf->attack_target_entity_id = target->id;
            wolf->attack_cooldown = 0;
        }

        look_at(mob, target->x, target->z);
        const float distance_squared = horizontal_distance_squared(mob->x, mob->z, target->x, target->z);
        if (distance_squared > attack_reach * attack_reach) {
            move_toward(mob, target->x, target->z, attack_reach, follow_speed);
        } else if (wolf->attack_cooldown == 0) {
            target->hurt(reinterpret_cast<Entity *>(mob), 2);
            wolf->attack_cooldown = attack_interval_ticks;
        }
        return;
    }

    wolf->attack_target_entity_id = -1;
    look_at(mob, owner->x, owner->z);
    wolf->looking_at_owner = true;
    const float owner_distance_squared = horizontal_distance_squared(mob->x, mob->z, owner->x, owner->z);
    if (owner_distance_squared > 100.0f) {
        move_toward(mob, owner->x, owner->z, 10.0f, follow_speed);
    } else {
        stop_horizontal(mob);
    }
}

void TestMob::updateAi() {
    Mob *mob = self;
    if (mob == nullptr || !mob->isAlive()) {
        if (mob != nullptr) {
            stop_horizontal(mob);
        }
        return;
    }

    if (attack_cooldown > 0) {
        --attack_cooldown;
    }
    if (state == MobState::Wild) {
        update_wild(this);
    } else {
        update_tame(this);
    }
}

bool TestMob::hurt(Entity *attacker, int damage) {
    if (state == MobState::Wild && attacker != nullptr && attacker->id != self->id && attacker->isAlive()) {
        if (wild_attacker_entity_id != attacker->id) {
            attack_cooldown = 0;
        }
        wild_attacker_entity_id = attacker->id;
        attack_target_entity_id = attacker->id;
    }

    return Mob_hurt->get(false)(self, attacker, damage);
}

bool TestMob::interact(Player *player) {
    if (player == nullptr) {
        return false;
    }
    if (state == MobState::Tame) {
        player->displayClientMessage(owner_player_entity_id == player->id
            ? "This wolf is already yours."
            : "This wolf already has an owner.");
        return true;
    }

    ItemInstance *stack = nullptr;
    const BeefKind beef = get_selected_beef(player, &stack);
    if (beef == BeefKind::None) {
        player->displayClientMessage("Hold raw beef or steak to tame this wolf.");
        return true;
    }

    consume_one(stack);
    if (beef == BeefKind::Raw) {
        ++raw_taming_bites;
        if (raw_taming_bites < raw_beef_bites_to_tame) {
            player->displayClientMessage("The wolf accepted raw beef (" +
                std::to_string(raw_taming_bites) + "/3).");
            return true;
        }
    }

    state = MobState::Tame;
    owner_player_entity_id = player->id;
    self->texture = wolves::tamed_texture_path;
    raw_taming_bites = 0;
    wild_attacker_entity_id = -1;
    attack_target_entity_id = -1;
    attack_cooldown = 0;
    Mob *mob = self;
    mob->level->playSound(reinterpret_cast<Entity *>(mob), "random.pop", 1.0f, 1.0f);
    player->displayClientMessage("The wolf is tamed and will follow you.");
    return true;
}

Mob *create_mob_injection(MobFactory_CreateMob_t original, int id, Level *level) {
    if (id != test_mob_entity_id) {
        return original(id, level);
    }

    Mob *mob = (new TestMob(level))->self;
    mob->health = mob->getMaxHealth();
    return mob;
}

void spawn_test_pack(Minecraft *minecraft, Player *player) {
    constexpr float radians_per_degree = 0.017453292519943295f;
    constexpr float spacing = 1.3f;
    const float yaw = player->yaw * radians_per_degree;
    const float forward_x = -std::sin(yaw);
    const float forward_z = std::cos(yaw);
    const float side_x = std::cos(yaw);
    const float side_z = std::sin(yaw);
    int spawned_count = 0;

    for (int index = 0; index < test_pack_size; ++index) {
        Mob *mob = MobFactory::CreateMob(test_mob_entity_id, minecraft->level);
        if (mob == nullptr) {
            ERR("MobFactory failed to create a test wolf");
            continue;
        }

        const float side_offset = (static_cast<float>(index) - (test_pack_size - 1) / 2.0f) * spacing;
        mob->moveTo(
            player->x + forward_x * 2.5f + side_x * side_offset,
            player->y,
            player->z + forward_z * 2.5f + side_z * side_offset,
            player->yaw,
            0.0f
        );
        if (!minecraft->level->addEntity(reinterpret_cast<Entity *>(mob))) {
            ERR("Level failed to add a test wolf to the pack");
            continue;
        }
        ++spawned_count;
    }

    player->displayClientMessage("Spawned a test pack of " + std::to_string(spawned_count) + " wolves.");
    INFO("Spawned test wolf pack");
}

void remember_player_attack(Player *player, Entity *target) {
    if (player == nullptr) {
        return;
    }
    if (target == nullptr || !target->isAlive()) {
        owner_attack_targets.erase(player->id);
        return;
    }
    owner_attack_targets[player->id] = target->id;
}

void game_mode_attack_injection(GameMode *mode, Player *player, Entity *target) {
    remember_player_attack(player, target);
    GameMode_attack->backup(mode, player, target);
}

void survival_mode_attack_injection(SurvivalMode *mode, Player *player, Entity *target) {
    remember_player_attack(player, target);
    SurvivalMode_attack->backup(mode, player, target);
}

void creative_mode_attack_injection(CreativeMode *mode, Player *player, Entity *target) {
    remember_player_attack(player, target);
    CreativeMode_attack->backup(mode, player, target);
}

bool on_key_press(Minecraft *minecraft, int key) {
    if (minecraft == nullptr || minecraft->level == nullptr || minecraft->player == nullptr) {
        return false;
    }

    Player *player = (Player *) minecraft->player;
    if (key == MC_KEY_F5) {
        spawn_test_pack(minecraft, player);
        return true;
    }
    return false;
}

} // namespace

bool wolves::should_tilt_head(Entity *entity) {
    TestMob *wolf = test_mob_from_entity(entity);
    return wolf != nullptr && wolf->looking_at_owner;
}

bool wolves::should_render_collar(Entity *entity) {
    TestMob *wolf = test_mob_from_entity(entity);
    return wolf != nullptr && wolf->state == MobState::Tame;
}

__attribute__((constructor)) static void init_wolves_mod() {
    overwrite_calls(MobFactory_CreateMob, create_mob_injection);
    patch_vtable(GameMode_attack, game_mode_attack_injection);
    patch_vtable(SurvivalMode_attack, survival_mode_attack_injection);
    patch_vtable(CreativeMode_attack, creative_mode_attack_injection);
    misc_run_on_update(wolves::register_renderer);
    misc_run_on_key_press(on_key_press);
    INFO("Loaded wolves mod");
}
