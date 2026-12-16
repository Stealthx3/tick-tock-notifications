// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The water in a transfer's bead (TransferGlass.qml): the part of a disc
// below a wavy surface, in one color, both edges anti-aliased. The surface is
// the one of the motion study "A call and a download": a sine whose length is
// 0.45 radii per radian. Only `phase` moves, so a step of the wave costs one
// uniform and nothing is built again. Lengths are in radii from the middle.
#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float reach;     // the item's half side, in radii (a little over 1)
    float px;        // one device pixel, in radii
    float surface;   // the water's mean surface: 1 at the bottom, -1 at the top
    float amplitude; // the wave's height; 0 is flat
    float phase;     // radians
    vec4 color;      // premultiplied
};

void main()
{
    vec2 p = (qt_TexCoord0 * 2.0 - 1.0) * reach;
    float disc = clamp((1.0 - length(p)) / px + 0.5, 0.0, 1.0);
    float a = p.x / 0.45 + phase;
    // Straight down to the surface, made the distance to it by its slope.
    float slope = amplitude / 0.45 * cos(a);
    float under = (p.y - surface - amplitude * sin(a)) / sqrt(1.0 + slope * slope);
    fragColor = color * (disc * clamp(under / px + 0.5, 0.0, 1.0) * qt_Opacity);
}
