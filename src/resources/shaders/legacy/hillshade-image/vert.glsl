// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 The MMapper Authors

uniform mat4 uMVP;
uniform highp sampler2D uGroundTiles;

out vec2 vGround;

void main()
{
    vec2 corner = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vGround = corner * vec2(textureSize(uGroundTiles, 0) - ivec2(1));
    gl_Position = uMVP * vec4(vGround, 0.0, 1.0);
}
