#pragma once

#include <symbols/Minecraft.h>

namespace wolves {

inline constexpr int renderer_id = 100;
inline constexpr char texture_path[] = "mob/wolf.png";

void register_renderer(Minecraft *minecraft);

}
