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
        muzzle = make_part(self, 0, 16, 0.0f, 10.0f, -9.0f, -2.0f, -1.0f, -2.0f, 4, 3, 3);
        nose = make_part(self, 38, 16, 0.0f, 10.0f, -11.0f, -1.0f, -1.0f, -1.0f, 2, 2, 1);

        ears = ModelPart::allocate();
        ears->constructor(self, 30, 16);
        ears->addBox(-3.5f, -5.0f, -1.0f, 2, 3, 2);
        ears->addBox(1.5f, -5.0f, -1.0f, 2, 3, 2);
        ears->setPos(0.0f, 9.0f, -6.0f);
        self->cubes.push_back(ears);

        front_left_leg = make_part(self, 14, 16, -2.0f, 12.0f, -3.0f, -1.0f, 0.0f, -1.0f, 2, 5, 2);
        front_right_leg = make_part(self, 14, 16, 2.0f, 12.0f, -3.0f, -1.0f, 0.0f, -1.0f, 2, 5, 2);
        rear_left_leg = make_part(self, 14, 16, -2.0f, 12.0f, 3.0f, -1.0f, 0.0f, -1.0f, 2, 5, 2);
        rear_right_leg = make_part(self, 14, 16, 2.0f, 12.0f, 3.0f, -1.0f, 0.0f, -1.0f, 2, 5, 2);
        tail = make_part(self, 22, 16, 0.0f, 11.0f, 5.0f, -1.0f, 0.0f, 0.0f, 2, 5, 2);
    }

    void render(Entity *, float time, float limb_swing, float limb_amount,
                float head_yaw, float head_pitch, float scale) override {
        head->yRot = head_yaw * degrees_to_radians;
        head->xRot = head_pitch * degrees_to_radians;
        muzzle->yRot = head->yRot;
        muzzle->xRot = head->xRot;
        nose->yRot = head->yRot;
        nose->xRot = head->xRot;
        ears->yRot = head->yRot;
        ears->xRot = head->xRot;

        const float swing = std::sin(limb_swing * 0.6662f) * 1.2f * limb_amount;
        front_left_leg->xRot = swing;
        rear_right_leg->xRot = swing;
        front_right_leg->xRot = -swing;
        rear_left_leg->xRot = -swing;
        tail->xRot = 0.25f + std::sin(time * 0.1f) * 0.12f;

        body->render(scale);
        head->render(scale);
        muzzle->render(scale);
        nose->render(scale);
        ears->render(scale);
        front_left_leg->render(scale);
        front_right_leg->render(scale);
        rear_left_leg->render(scale);
        rear_right_leg->render(scale);
        tail->render(scale);
    }

    ModelPart *body;
    ModelPart *head;
    ModelPart *muzzle;
    ModelPart *nose;
    ModelPart *ears;
    ModelPart *front_left_leg;
    ModelPart *front_right_leg;
    ModelPart *rear_left_leg;
    ModelPart *rear_right_leg;
    ModelPart *tail;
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
