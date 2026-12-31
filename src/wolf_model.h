#pragma once

#include <symbols/Minecraft.h>

namespace wolves {

inline constexpr int renderer_id = 100;
inline constexpr char texture_path[] = "mob/wolf.png";
inline constexpr char tamed_texture_path[] = "mob/wolf_tamed.png";

void register_renderer(Minecraft *minecraft);
bool should_tilt_head(Entity *entity);
bool should_render_collar(Entity *entity);
bool should_sit(Entity *entity);
bool should_show_petting_hearts(Entity *entity);
int petting_ticks_remaining(Entity *entity);

}
