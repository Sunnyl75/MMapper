// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 The MMapper Authors

uniform highp sampler2D uGroundTiles;
uniform highp sampler2D uHillshadeImage;
uniform vec4 uOptions; // opacity, black point, white point, background visible

in vec2 vGround;
out vec4 vFragmentColor;

void main()
{
    vec2 extent = vec2(textureSize(uGroundTiles, 0) - ivec2(1));
    if (any(lessThan(vGround, vec2(0.0))) || any(greaterThanEqual(vGround, extent))) {
        discard;
    }
    vec2 imageUV = vGround / extent;

    ivec2 cell = ivec2(floor(vGround));
    vec4 sw = texelFetch(uGroundTiles, cell, 0);
    if (max(sw.z, sw.w * uOptions.w) <= 0.0) {
        discard;
    }

    // Interpolate the current room's exclusion mask on the same diagonal
    // as the terrain triangles. The image itself is filtered independently.
    vec2 f = fract(vGround);
    float se = texelFetch(uGroundTiles, cell + ivec2(1, 0), 0).g;
    float nw = texelFetch(uGroundTiles, cell + ivec2(0, 1), 0).g;
    float ne = texelFetch(uGroundTiles, cell + ivec2(1, 1), 0).g;
    float mask = f.x + f.y <= 1.0 ? sw.g + (se - sw.g)*f.x + (nw - sw.g)*f.y
                                   : ne + (nw - ne)*(1.0 - f.x) + (se - ne)*(1.0 - f.y);
    if (mask <= 0.0) {
        discard;
    }

    const float neutral = 128.0 / 255.0;
    float shade = texture(uHillshadeImage, vec2(imageUV.x, 1.0 - imageUV.y)).r - neutral;
    // Tune each side of the signed alpha independently. Neutral stays clear.
    float shadowGain = neutral / (neutral - uOptions.y);
    float highlightGain = (1.0 - neutral) / (uOptions.z - neutral);
    float alpha = min(abs(shade) * (shade < 0.0 ? shadowGain : highlightGain), 1.0);
    vFragmentColor = vec4(vec3(step(0.0, shade)), alpha * mask * uOptions.x);
}
