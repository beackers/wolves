#include <algorithm>
#include <cmath>
#include <cstdint>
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
#include <symbols/HitResult.h>
#include <symbols/HumanoidModel.h>
#include <symbols/Inventory.h>
#include <symbols/Item.h>
#include <symbols/ItemInstance.h>
#include <symbols/Level.h>
#include <symbols/Minecraft.h>
#include <symbols/Mob.h>
#include <symbols/MobFactory.h>
#include <symbols/Player.h>
#include <symbols/PlayerRenderer.h>
#include <symbols/SurvivalMode.h>

#include "wolf_model.h"

namespace {

constexpr int test_mob_entity_id = 14;
constexpr int test_pack_size = 5;
constexpr int max_pack_size = 13;
constexpr int raw_meat_bites_to_tame = 3;
constexpr float pack_radius = 16.0f;
constexpr float pack_speed = 0.075f;
constexpr float pack_run_speed = 0.15f;
constexpr float follow_speed = 0.12f;
constexpr float bait_speed = 0.035f;
constexpr float attack_reach = 1.6f;
constexpr int attack_interval_ticks = 20;
constexpr float obstacle_lookahead = 2.6f;
constexpr int follow_toggle_key = 0x46;
constexpr int pet_key = 0x50;
constexpr int petting_duration_ticks = 36;

enum class MobState {
    Wild,
    Tame,
};

std::unordered_map<int, int> owner_attack_targets;
int petting_animation_player_id = -1;
int petting_animation_ticks = 0;
HumanoidModel *active_petting_humanoid_model = nullptr;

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
    bool staying = false;
    bool sitting = false;
    int petting_player_entity_id = -1;
    int petting_ticks = 0;
    float roam_target_x = 0.0f;
    float roam_target_z = 0.0f;
    int roam_ticks = 0;
    int run_cooldown_ticks = 0;
    int pack_run_ticks = 0;
    uint32_t wander_random_state = 0;
    bool wander_initialized = false;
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

float clear_distance(Mob *mob, float dx, float dz) {
    constexpr float step = 0.35f;
    constexpr float half_width = 0.25f;
    const float side_x = -dz;
    const float side_z = dx;
    const int feet_y = static_cast<int>(std::floor(mob->y + 0.05f));
    constexpr float side_offsets[] = {-half_width, 0.0f, half_width};

    for (float distance = step; distance <= obstacle_lookahead; distance += step) {
        const float x = mob->x + dx * distance;
        const float z = mob->z + dz * distance;
        for (float side_offset : side_offsets) {
            const int block_x = static_cast<int>(std::floor(x + side_x * side_offset));
            const int block_z = static_cast<int>(std::floor(z + side_z * side_offset));
            if (mob->level->isSolidBlockingTile(block_x, feet_y, block_z) ||
                mob->level->isSolidBlockingTile(block_x, feet_y + 1, block_z)) {
                return std::max(0.0f, distance - step);
            }
        }
    }
    return obstacle_lookahead;
}

bool choose_clear_direction(Mob *mob, float desired_x, float desired_z, float *safe_x, float *safe_z) {
    const float desired_length = std::hypot(desired_x, desired_z);
    if (desired_length < 0.0001f) {
        return false;
    }
    desired_x /= desired_length;
    desired_z /= desired_length;

    constexpr float degrees_to_radians = 0.017453292519943295f;
    constexpr float angles[] = {0.0f, 30.0f, -30.0f, 60.0f, -60.0f, 90.0f, -90.0f, 135.0f, -135.0f, 180.0f};
    float best_score = -1.0f;
    float best_clear = 0.0f;
    float best_x = 0.0f;
    float best_z = 0.0f;
    for (float angle : angles) {
        const float radians = angle * degrees_to_radians;
        const float candidate_x = desired_x * std::cos(radians) - desired_z * std::sin(radians);
        const float candidate_z = desired_x * std::sin(radians) + desired_z * std::cos(radians);
        const float clear = clear_distance(mob, candidate_x, candidate_z);
        const float alignment = desired_x * candidate_x + desired_z * candidate_z;
        const float score = clear + alignment * obstacle_lookahead * 0.9f;
        if (score > best_score) {
            best_score = score;
            best_clear = clear;
            best_x = candidate_x;
            best_z = candidate_z;
        }
    }

    if (best_score < 0.0f || best_clear < 0.3f) {
        return false;
    }
    *safe_x = best_x;
    *safe_z = best_z;
    return true;
}

void move_in_direction(Mob *mob, float dx, float dz, float distance) {
    float safe_x = 0.0f;
    float safe_z = 0.0f;
    if (!choose_clear_direction(mob, dx, dz, &safe_x, &safe_z)) {
        stop_horizontal(mob);
        return;
    }
    mob->move(safe_x * distance, 0.0f, safe_z * distance);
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
    move_in_direction(mob, dx / distance, dz / distance, travel);
}

uint32_t next_wander_random(TestMob *wolf) {
    if (wolf->wander_random_state == 0) {
        wolf->wander_random_state = static_cast<uint32_t>(wolf->self->id + 1) * 747796405u + 2891336453u;
    }
    wolf->wander_random_state = wolf->wander_random_state * 1664525u + 1013904223u;
    return wolf->wander_random_state;
}

int random_between(TestMob *wolf, int minimum, int maximum) {
    return minimum + static_cast<int>(next_wander_random(wolf) % static_cast<uint32_t>(maximum - minimum + 1));
}

void set_roam_target(TestMob *leader, float min_distance, float max_distance, float max_turn_degrees) {
    constexpr float degrees_to_radians = 0.017453292519943295f;
    Mob *mob = leader->self;
    const float yaw = mob->yaw * degrees_to_radians;
    const float turn = static_cast<float>(random_between(leader,
        -static_cast<int>(max_turn_degrees), static_cast<int>(max_turn_degrees))) * degrees_to_radians;
    const float heading = yaw + turn;
    const float distance = static_cast<float>(random_between(leader,
        static_cast<int>(min_distance), static_cast<int>(max_distance)));
    leader->roam_target_x = mob->x - std::sin(heading) * distance;
    leader->roam_target_z = mob->z + std::cos(heading) * distance;
}

void update_pack_roam_target(TestMob *leader) {
    Mob *mob = leader->self;
    if (!leader->wander_initialized) {
        leader->wander_initialized = true;
        leader->run_cooldown_ticks = random_between(leader, 240, 420);
        set_roam_target(leader, 5.0f, 9.0f, 75.0f);
        leader->roam_ticks = random_between(leader, 90, 160);
        return;
    }

    if (leader->pack_run_ticks > 0) {
        --leader->pack_run_ticks;
        if (leader->pack_run_ticks == 0) {
            leader->run_cooldown_ticks = random_between(leader, 240, 420);
            set_roam_target(leader, 5.0f, 9.0f, 75.0f);
            leader->roam_ticks = random_between(leader, 90, 160);
        }
        return;
    }

    if (leader->run_cooldown_ticks > 0) {
        --leader->run_cooldown_ticks;
    }
    if (leader->roam_ticks > 0) {
        --leader->roam_ticks;
    }

    const float target_distance = std::hypot(leader->roam_target_x - mob->x, leader->roam_target_z - mob->z);
    if (leader->run_cooldown_ticks == 0) {
        set_roam_target(leader, 12.0f, 18.0f, 35.0f);
        leader->pack_run_ticks = random_between(leader, 70, 110);
    } else if (leader->roam_ticks == 0 || target_distance < 1.5f) {
        set_roam_target(leader, 5.0f, 9.0f, 75.0f);
        leader->roam_ticks = random_between(leader, 90, 160);
    }
}

enum class MeatKind {
    None,
    Raw,
    Cooked,
};

MeatKind get_selected_meat(Player *player, ItemInstance **selected_stack) {
    if (player->inventory == nullptr) {
        return MeatKind::None;
    }

    ItemInstance *stack = player->inventory->getSelected();
    if (stack == nullptr || stack->isNull() || stack->count <= 0 || stack->id < 0 || stack->id >= 512) {
        return MeatKind::None;
    }

    Item *item = Item::items[stack->id];
    if (item == nullptr) {
        return MeatKind::None;
    }

    const std::string &description = item->description_id;
    if (description.find("rottenFlesh") != std::string::npos) {
        return MeatKind::None;
    }

    static constexpr const char *raw_meats[] = {
        "beefRaw", "porkchopRaw", "chickenRaw", "fishRaw",
    };
    static constexpr const char *cooked_meats[] = {
        "beefCooked", "porkchopCooked", "chickenCooked", "fishCooked",
    };
    for (const char *name : raw_meats) {
        if (description.find(name) != std::string::npos) {
            *selected_stack = stack;
            return MeatKind::Raw;
        }
    }
    for (const char *name : cooked_meats) {
        if (description.find(name) != std::string::npos) {
            *selected_stack = stack;
            return MeatKind::Cooked;
        }
    }
    return MeatKind::None;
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

void set_pack_attack_target(TestMob *wolf, Entity *attacker) {
    if (attacker == nullptr || !attacker->isAlive()) {
        return;
    }

    for (TestMob *mate : find_pack(wolf)) {
        if (mate->wild_attacker_entity_id != attacker->id) {
            mate->attack_cooldown = 0;
        }
        mate->wild_attacker_entity_id = attacker->id;
        mate->attack_target_entity_id = attacker->id;
    }
}

Player *find_nearest_player(Mob *mob, float max_distance_squared, bool *is_holding_meat) {
    Player *nearest = nullptr;
    float nearest_distance_squared = max_distance_squared;
    for (Entity *entity : mob->level->entities) {
        if (entity == nullptr || !entity->isAlive() || !entity->isPlayer()) {
            continue;
        }

        const float distance_squared = horizontal_distance_squared(mob->x, mob->z, entity->x, entity->z);
        if (distance_squared >= nearest_distance_squared) {
            continue;
        }

        nearest = reinterpret_cast<Player *>(entity);
        nearest_distance_squared = distance_squared;
    }

    if (nearest != nullptr && is_holding_meat != nullptr) {
        ItemInstance *stack = nullptr;
        *is_holding_meat = get_selected_meat(nearest, &stack) != MeatKind::None;
    }
    return nearest;
}

bool update_wild_caution(TestMob *wolf) {
    Mob *mob = wolf->self;
    bool holding_meat = false;
    Player *player = find_nearest_player(mob, 12.0f * 12.0f, &holding_meat);
    if (player == nullptr) {
        return false;
    }

    wolf->looking_at_owner = false;
    if (holding_meat) {
        look_at(mob, player->x, player->z);
        move_toward(mob, player->x, player->z, 3.5f, bait_speed);
        return true;
    }

    const float distance_squared = horizontal_distance_squared(mob->x, mob->z, player->x, player->z);
    if (distance_squared > 8.0f * 8.0f) {
        return false;
    }

    const float dx = mob->x - player->x;
    const float dz = mob->z - player->z;
    const float distance = std::hypot(dx, dz);
    if (distance > 0.0001f) {
        look_in_direction(mob, dx / distance, dz / distance);
        const float travel = std::min(0.10f, std::max(0.0f, 8.0f - distance));
        move_in_direction(mob, dx / distance, dz / distance, travel);
    }
    return true;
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

    const std::vector<TestMob *> pack = find_pack(wolf);
    for (TestMob *mate : pack) {
        if (mate == wolf || mate->wild_attacker_entity_id < 0) {
            continue;
        }

        Entity *attacker = mob->level->getEntity(mate->wild_attacker_entity_id);
        if (attacker == nullptr || !attacker->isAlive()) {
            continue;
        }
        if (wolf->wild_attacker_entity_id != attacker->id) {
            wolf->attack_cooldown = 0;
        }
        wolf->wild_attacker_entity_id = attacker->id;
        wolf->attack_target_entity_id = attacker->id;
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

    wolf->attack_target_entity_id = -1;
    if (update_wild_caution(wolf)) {
        return;
    }

    TestMob *leader = *std::min_element(pack.begin(), pack.end(), [](TestMob *left, TestMob *right) {
        return left->self->id < right->self->id;
    });

    if (leader == wolf) {
        update_pack_roam_target(leader);
    }

    float center_x = 0.0f;
    float center_z = 0.0f;
    for (TestMob *member : pack) {
        center_x += member->self->x;
        center_z += member->self->z;
    }
    center_x /= static_cast<float>(pack.size());
    center_z /= static_cast<float>(pack.size());

    float steer_x = leader->roam_target_x - mob->x;
    float steer_z = leader->roam_target_z - mob->z;
    const float target_distance = std::hypot(steer_x, steer_z);
    if (target_distance > 0.0001f) {
        steer_x /= target_distance;
        steer_z /= target_distance;
    } else {
        steer_x = 0.0f;
        steer_z = 0.0f;
    }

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
        const float leader_target_dx = leader->roam_target_x - leader->self->x;
        const float leader_target_dz = leader->roam_target_z - leader->self->z;
        const float leader_target_length = std::hypot(leader_target_dx, leader_target_dz);
        if (leader_target_length < 0.0001f) {
            stop_horizontal(mob);
            return;
        }
        steer_x = leader_target_dx / leader_target_length;
        steer_z = leader_target_dz / leader_target_length;
    } else {
        steer_x /= steer_length;
        steer_z /= steer_length;
    }

    float safe_x = 0.0f;
    float safe_z = 0.0f;
    if (!choose_clear_direction(mob, steer_x, steer_z, &safe_x, &safe_z)) {
        stop_horizontal(mob);
        return;
    }
    look_in_direction(mob, safe_x, safe_z);
    const float speed = leader->pack_run_ticks > 0 ? pack_run_speed : pack_speed;
    mob->move(safe_x * speed, 0.0f, safe_z * speed);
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
    wolf->sitting = false;
    Entity *owner_entity = mob->level->getEntity(wolf->owner_player_entity_id);
    if (owner_entity == nullptr || !owner_entity->isAlive() || !owner_entity->isPlayer()) {
        stop_horizontal(mob);
        wolf->attack_target_entity_id = -1;
        return;
    }

    Player *owner = reinterpret_cast<Player *>(owner_entity);
    if (wolf->petting_ticks > 0) {
        Entity *petter = mob->level->getEntity(wolf->petting_player_entity_id);
        if (petter != nullptr && petter->isAlive() && petter->isPlayer()) {
            stop_horizontal(mob);
            wolf->sitting = true;
            wolf->looking_at_owner = true;
            look_at(mob, petter->x, petter->z);
            return;
        }
    }

    if (wolf->staying) {
        stop_horizontal(mob);
        wolf->sitting = true;
        look_at(mob, owner->x, owner->z);
        return;
    }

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
    const float owner_dx = owner->x - owner->old_x;
    const float owner_dz = owner->z - owner->old_z;
    const float movement_away = owner_dx * (owner->x - mob->x) + owner_dz * (owner->z - mob->z);
    const bool owner_moving_away = movement_away > 0.0025f;
    if (owner_moving_away && owner_distance_squared > 6.25f) {
        move_toward(mob, owner->x, owner->z, 2.5f, follow_speed);
    } else {
        stop_horizontal(mob);
        wolf->sitting = !owner_moving_away;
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
    if (petting_ticks > 0) {
        --petting_ticks;
        if (petting_ticks == 0) {
            petting_player_entity_id = -1;
        }
    }
    if (state == MobState::Wild) {
        update_wild(this);
    } else {
        update_tame(this);
    }
}

bool TestMob::hurt(Entity *attacker, int damage) {
    const bool hurt_succeeded = Mob_hurt->get(false)(self, attacker, damage);
    if (hurt_succeeded && state == MobState::Wild && attacker != nullptr &&
        attacker->id != self->id && attacker->isAlive()) {
        set_pack_attack_target(this, attacker);
    }
    return hurt_succeeded;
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
    const MeatKind meat = get_selected_meat(player, &stack);
    if (meat == MeatKind::None) {
        player->displayClientMessage("Hold raw or cooked meat to tame this wolf. Rotten flesh has no effect.");
        return true;
    }

    consume_one(stack);
    if (meat == MeatKind::Raw) {
        ++raw_taming_bites;
        if (raw_taming_bites < raw_meat_bites_to_tame) {
            player->displayClientMessage("The wolf accepted raw meat (" +
                std::to_string(raw_taming_bites) + "/3).");
            return true;
        }
    }

    state = MobState::Tame;
    owner_player_entity_id = player->id;
    staying = false;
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
    if (key == pet_key) {
        Entity *target = minecraft->hit_result.entity;
        TestMob *wolf = test_mob_from_entity(target);
        if (wolf != nullptr && target->isAlive() && wolf->state == MobState::Tame &&
            horizontal_distance_squared(player->x, player->z, target->x, target->z) <= 16.0f) {
            wolf->petting_player_entity_id = player->id;
            wolf->petting_ticks = petting_duration_ticks;
            petting_animation_player_id = player->id;
            petting_animation_ticks = petting_duration_ticks;
            minecraft->level->playSound(target, "random.pop2", 0.7f, 1.2f);
            player->displayClientMessage("You scratch the wolf behind the ears.");
            return true;
        }
    }
    if (key == follow_toggle_key) {
        TestMob *nearest = nullptr;
        float nearest_distance_squared = 8.0f * 8.0f;
        for (Entity *entity : minecraft->level->entities) {
            TestMob *wolf = test_mob_from_entity(entity);
            if (wolf == nullptr || !entity->isAlive() || wolf->state != MobState::Tame ||
                wolf->owner_player_entity_id != player->id) {
                continue;
            }

            const float distance_squared = horizontal_distance_squared(player->x, player->z, entity->x, entity->z);
            if (distance_squared < nearest_distance_squared) {
                nearest = wolf;
                nearest_distance_squared = distance_squared;
            }
        }
        if (nearest != nullptr) {
            nearest->staying = !nearest->staying;
            nearest->sitting = nearest->staying;
            player->displayClientMessage(nearest->staying
                ? "The wolf will stay here."
                : "The wolf will follow you.");
            return true;
        }
    }
    return false;
}

void tick_petting_animation(Minecraft *) {
    if (petting_animation_ticks > 0) {
        --petting_animation_ticks;
        if (petting_animation_ticks == 0) {
            petting_animation_player_id = -1;
        }
    }
}

void player_renderer_render_injection(PlayerRenderer *renderer, Entity *entity,
                                      float x, float y, float z, float rot, float partial_tick) {
    HumanoidModel *previous_model = active_petting_humanoid_model;
    if (renderer != nullptr && entity != nullptr && petting_animation_ticks > 0 &&
        entity->id == petting_animation_player_id) {
        active_petting_humanoid_model = renderer->humanoid_model;
    }

    PlayerRenderer_render->backup(renderer, entity, x, y, z, rot, partial_tick);
    active_petting_humanoid_model = previous_model;
}

void humanoid_model_setup_anim_injection(HumanoidModel *model, float time, float limb_swing,
                                         float limb_amount, float head_yaw, float head_pitch, float scale) {
    HumanoidModel_setupAnim->backup(model, time, limb_swing, limb_amount, head_yaw, head_pitch, scale);
    if (model == nullptr || model != active_petting_humanoid_model || petting_animation_ticks <= 0) {
        return;
    }

    const int elapsed = petting_duration_ticks - petting_animation_ticks;
    model->rightArm.xRot = -1.45f + std::sin(static_cast<float>(elapsed) * 1.1f) * 0.16f;
    model->rightArm.yRot = -0.15f;
    model->rightArm.zRot = -0.28f;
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

bool wolves::should_sit(Entity *entity) {
    TestMob *wolf = test_mob_from_entity(entity);
    return wolf != nullptr && wolf->state == MobState::Tame && wolf->sitting;
}

bool wolves::should_show_petting_hearts(Entity *entity) {
    TestMob *wolf = test_mob_from_entity(entity);
    return wolf != nullptr && wolf->state == MobState::Tame && wolf->petting_ticks > 0;
}

int wolves::petting_ticks_remaining(Entity *entity) {
    TestMob *wolf = test_mob_from_entity(entity);
    return wolf == nullptr ? 0 : wolf->petting_ticks;
}

__attribute__((constructor)) static void init_wolves_mod() {
    overwrite_calls(MobFactory_CreateMob, create_mob_injection);
    patch_vtable(GameMode_attack, game_mode_attack_injection);
    patch_vtable(SurvivalMode_attack, survival_mode_attack_injection);
    patch_vtable(CreativeMode_attack, creative_mode_attack_injection);
    patch_vtable(PlayerRenderer_render, player_renderer_render_injection);
    patch_vtable(HumanoidModel_setupAnim, humanoid_model_setup_anim_injection);
    misc_run_on_update(wolves::register_renderer);
    misc_run_on_tick(tick_petting_animation);
    misc_run_on_key_press(on_key_press);
    INFO("Loaded wolves mod");
}
