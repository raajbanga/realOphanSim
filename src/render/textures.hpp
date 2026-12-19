#pragma once
// GPU upload of precomputed textures.
#include <vector>

#include "gfx/vk_context.hpp"
#include "render/procedural.hpp"

namespace ophan {

// Uploads RGBA float data as an RGBA16F sampled texture with a full mip chain, left in
// SHADER_READ_ONLY_OPTIMAL. rgba has n*n*4 floats.
gfx::Image uploadTextureRgba16f(gfx::VkContext& ctx, int n, const std::vector<float>& rgba);

}  // namespace ophan
