#include <cmath>

#include <libreborn/log.h>

#include <symbols/EntityRenderDispatcher.h>
#include <symbols/Model.h>
#include <symbols/ModelPart.h>
#include <symbols/MobRenderer.h>

#include "wolf_model.h"

namespace {

constexpr float degrees_to_radians = 0.017453292519943295f;

ModelPart *make_part(Model *model, int texture_x, int texture_y,
                     float x, float y, float z,
                     float box_x, float box_y, float box_z,
                     int width, int height, int depth) {
    ModelPart *part = ModelPart::allocate();
    part->constructor(model, texture_x, texture_y);
    part->addBox(box_x, box_y, box_z, width, height, depth);
    part->setPos(x, y, z);
    model->cubes.push_back(part);
    return part;
}

struct WolfModel final : CustomModel {
    WolfModel(): CustomModel() {
        self->textureWidth = 64;
        self->textureHeight = 32;

        body = make_part(self, 0, 0, 0.0f, 11.0f, 0.0f, -3.0f, -2.0f, -5.0f, 6, 5, 10);
        head = make_part(self, 32, 0, 0.0f, 9.0f, -6.0f, -3.0f, -3.0f, -3.0f, 6, 6, 6);
        muzzle = make_part(self, 0, 16, 0.0f, 9.0f, -6.0f, -2.0f, 0.0f, -4.0f, 4, 3, 2);
        muzzle_tip = make_part(self, 0, 22, 0.0f, 9.0f, -6.0f, -1.5f, 0.5f, -6.0f, 3, 2, 2);
        jaw = make_part(self, 12, 22, 0.0f, 9.0f, -6.0f, -1.5f, 2.0f, -5.0f, 3, 1, 2);
        nose = make_part(self, 12, 16, 0.0f, 9.0f, -6.0f, -1.0f, 0.5f, -7.0f, 2, 2, 1);

        ears = ModelPart::allocate();
        ears->constructor(self, 34, 16);
        ears->addBox(-3.5f, -5.0f, -1.0f, 2, 3, 2);
        ears->addBox(1.5f, -5.0f, -1.0f, 2, 3, 2);
        ears->addBox(-3.0f, -7.0f, -0.5f, 1, 2, 1);
        ears->addBox(2.0f, -7.0f, -0.5f, 1, 2, 1);
        ears->setPos(0.0f, 9.0f, -6.0f);
        self->cubes.push_back(ears);

        front_left_leg = make_part(self, 18, 16, -2.0f, 12.0f, -3.0f, -1.0f, 0.0f, -1.0f, 2, 5, 2);
        front_right_leg = make_part(self, 18, 16, 2.0f, 12.0f, -3.0f, -1.0f, 0.0f, -1.0f, 2, 5, 2);
        rear_left_leg = make_part(self, 18, 16, -2.0f, 12.0f, 3.0f, -1.0f, 0.0f, -1.0f, 2, 5, 2);
        rear_right_leg = make_part(self, 18, 16, 2.0f, 12.0f, 3.0f, -1.0f, 0.0f, -1.0f, 2, 5, 2);
        tail = make_part(self, 26, 16, 0.0f, 11.0f, 5.0f, -1.0f, 0.0f, 0.0f, 2, 5, 2);

        ruff = ModelPart::allocate();
        ruff->constructor(self, 42, 16);
        ruff->addBox(-3.0f, 0.0f, -5.3f, 6, 2, 2);
        ruff->addBox(-2.0f, 2.0f, -5.2f, 4, 2, 2);
        ruff->addBox(-1.0f, 4.0f, -5.0f, 2, 1, 1);
        ruff->setPos(0.0f, 11.0f, 0.0f);
        self->cubes.push_back(ruff);

        collar_horizontal = ModelPart::allocate();
        collar_horizontal->constructor(self, 44, 22);
        collar_horizontal->addBox(-3.0f, -2.3f, -2.5f, 6, 1, 1);
        collar_horizontal->addBox(-3.0f, 2.2f, -2.5f, 6, 1, 1);
        collar_horizontal->setPos(0.0f, 11.0f, 0.0f);
        self->cubes.push_back(collar_horizontal);

        collar_sides = ModelPart::allocate();
        collar_sides->constructor(self, 58, 22);
        collar_sides->addBox(-3.2f, -1.2f, -2.5f, 1, 3, 1);
        collar_sides->addBox(2.2f, -1.2f, -2.5f, 1, 3, 1);
        collar_sides->setPos(0.0f, 11.0f, 0.0f);
        self->cubes.push_back(collar_sides);

        for (ModelPart *&heart : hearts) {
            heart = ModelPart::allocate();
            heart->constructor(self, 48, 26);
            heart->addBox(-1.0f, 0.0f, 0.0f, 2, 2, 1);
            heart->addBox(1.0f, 0.0f, 0.0f, 2, 2, 1);
            heart->addBox(-1.0f, 2.0f, 0.0f, 4, 1, 1);
            heart->addBox(0.0f, 3.0f, 0.0f, 2, 1, 1);
            self->cubes.push_back(heart);
        }
    }

    void render(Entity *entity, float time, float limb_swing, float limb_amount,
                float head_yaw, float head_pitch, float scale) override {
        head->yRot = head_yaw * degrees_to_radians + std::sin(time * 0.04f) * 0.025f;
        head->xRot = head_pitch * degrees_to_radians +
            std::sin(limb_swing * 0.6662f) * 0.04f * limb_amount;
        head->zRot = wolves::should_tilt_head(entity) ? 0.14f : 0.0f;
        muzzle->yRot = head->yRot;
        muzzle->xRot = head->xRot;
        muzzle->zRot = head->zRot;
        muzzle_tip->yRot = head->yRot;
        muzzle_tip->xRot = head->xRot;
        muzzle_tip->zRot = head->zRot;
        jaw->yRot = head->yRot;
        jaw->xRot = head->xRot;
        jaw->zRot = head->zRot;
        nose->yRot = head->yRot;
        nose->xRot = head->xRot;
        nose->zRot = head->zRot;
        ears->yRot = head->yRot;
        ears->xRot = head->xRot;
        ears->zRot = head->zRot;

        const float swing = std::sin(limb_swing * 0.6662f) * 1.1f * limb_amount;
        const bool sitting = wolves::should_sit(entity);
        front_left_leg->xRot = sitting ? -0.12f : swing;
        rear_right_leg->xRot = sitting ? -1.05f : swing;
        front_right_leg->xRot = sitting ? -0.12f : -swing;
        rear_left_leg->xRot = sitting ? -1.05f : -swing;
        tail->xRot = sitting ? 0.75f : 0.25f + std::sin(time * 0.16f) * 0.3f;
        tail->yRot = std::sin(time * 0.09f) * 0.08f;

        body->render(scale);
        head->render(scale);
        muzzle->render(scale);
        muzzle_tip->render(scale);
        jaw->render(scale);
        nose->render(scale);
        ears->render(scale);
        front_left_leg->render(scale);
        front_right_leg->render(scale);
        rear_left_leg->render(scale);
        rear_right_leg->render(scale);
        tail->render(scale);
        ruff->render(scale);
        if (wolves::should_render_collar(entity)) {
            collar_horizontal->render(scale);
            collar_sides->render(scale);
        }
        const int heart_ticks = wolves::petting_ticks_remaining(entity);
        if (wolves::should_show_petting_hearts(entity)) {
            const float rise = 1.0f - static_cast<float>(heart_ticks) / 36.0f;
            const float bob = std::sin(time * 0.22f) * 0.4f;
            for (size_t index = 0; index < 3; ++index) {
                const float side = (static_cast<float>(index) - 1.0f) * 3.0f;
                hearts[index]->setPos(side, 1.0f - rise * 3.0f + bob, -8.0f);
                hearts[index]->yRot = std::sin(time * 0.12f + static_cast<float>(index)) * 0.15f;
                hearts[index]->render(scale);
            }
        }
    }

    ModelPart *body;
    ModelPart *head;
    ModelPart *muzzle;
    ModelPart *muzzle_tip;
    ModelPart *jaw;
    ModelPart *nose;
    ModelPart *ears;
    ModelPart *front_left_leg;
    ModelPart *front_right_leg;
    ModelPart *rear_left_leg;
    ModelPart *rear_right_leg;
    ModelPart *tail;
    ModelPart *ruff;
    ModelPart *collar_horizontal;
    ModelPart *collar_sides;
    ModelPart *hearts[3];
};

}

void wolves::register_renderer(Minecraft *) {
    EntityRenderDispatcher *dispatcher = EntityRenderDispatcher::getInstance();
    if (dispatcher == nullptr) {
        return;
    }

    static WolfModel *model = new WolfModel();
    static CustomMobRenderer *renderer = new CustomMobRenderer(model->self, 0.35f);
    static EntityRenderDispatcher *registered_dispatcher = nullptr;
    if (registered_dispatcher == dispatcher) {
        return;
    }

    MobRenderer *renderer_self = renderer->self;
    dispatcher->assign(static_cast<uchar>(wolves::renderer_id),
                       reinterpret_cast<EntityRenderer *>(renderer_self));
    registered_dispatcher = dispatcher;
    INFO("Registered the Mob 14 wolf renderer");
}
