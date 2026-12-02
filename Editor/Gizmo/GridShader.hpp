#pragma once

namespace Editor
{
    // GLSL (OpenGL 3.3, like the editor's viewport) of the ground grid drawn by GridGizmo on a quad of the y = 0
    // plane. uModel / uView / uProjection / uViewPosition are set by the RendererSystem (ShaderUniforms.hpp).
    //
    // Every line is found per pixel from the world position: the distance to the nearest line, divided by fwidth
    // (how much the coordinate changes over one pixel), is a distance in pixels, so the lines stay about the same
    // width on screen and are anti-aliased at their edges. A level of lines (every 1, 10 or 100 units) fades out
    // once its cells get smaller than a few pixels, which also removes the moire towards the horizon; the whole
    // grid fades with the distance to the camera (farther when the camera is high). Output: blended RGBA.
    inline constexpr const char* GRID_VERTEX_SHADER = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
uniform mat4 uModel = mat4(1.0);
uniform mat4 uView = mat4(1.0);
uniform mat4 uProjection = mat4(1.0);
out vec3 vWorldPosition;
void main()
{
    vec4 worldPosition = uModel * vec4(aPosition, 1.0);
    vWorldPosition = worldPosition.xyz;
    gl_Position = uProjection * uView * worldPosition;
}
)";

    inline constexpr const char* GRID_FRAGMENT_SHADER = R"(#version 330 core
in vec3 vWorldPosition;
out vec4 FragColor;

uniform vec3 uViewPosition = vec3(0.0, 1.0, 0.0);

const vec4 MinorColor = vec4(0.55, 0.57, 0.60, 0.30);
const vec4 MajorColor = vec4(0.62, 0.64, 0.68, 0.60);
const vec4 AxisXColor = vec4(0.90, 0.28, 0.28, 0.90);
const vec4 AxisZColor = vec4(0.28, 0.48, 0.95, 0.90);
const float FadeDistance = 60.0;  // Minimum distance where the grid is gone
const float FadeHeightFactor = 12.0; // A high camera sees farther: fade distance = height * this

// Coverage (0..1) of a line `width` pixels wide at distanceInPixels from its center.
float Coverage(float distanceInPixels, float width)
{
    return clamp(0.5 * width + 0.5 - distanceInPixels, 0.0, 1.0);
}

// Coverage of the lines every `spacing` units, faded out when a cell is smaller than about 4 to 12 pixels.
float GridLevel(vec2 position, float spacing, float width)
{
    vec2 coordinate = position / spacing;
    vec2 perPixel = fwidth(coordinate);
    vec2 distanceInPixels = abs(fract(coordinate - 0.5) - 0.5) / perPixel;
    float line = Coverage(min(distanceInPixels.x, distanceInPixels.y), width);
    return line * (1.0 - smoothstep(0.08, 0.25, max(perPixel.x, perPixel.y)));
}

// Coverage of the axis line where `value` (a world coordinate) is 0.
float AxisLine(float value, float width)
{
    return Coverage(abs(value) / fwidth(value), width);
}

void main()
{
    vec2 position = vWorldPosition.xz;

    vec4 color = vec4(MinorColor.rgb, MinorColor.a * GridLevel(position, 1.0, 1.0));
    float majorAlpha = MajorColor.a * max(GridLevel(position, 10.0, 1.5), GridLevel(position, 100.0, 1.5));
    if (majorAlpha > color.a)
    {
        color = vec4(MajorColor.rgb, majorAlpha);
    }

    // Lines along X (z = 0): the X axis; along Z (x = 0): the Z axis.
    float axisX = AxisLine(position.y, 2.0);
    float axisZ = AxisLine(position.x, 2.0);
    color = vec4(mix(color.rgb, AxisXColor.rgb, axisX), max(color.a, AxisXColor.a * axisX));
    color = vec4(mix(color.rgb, AxisZColor.rgb, axisZ), max(color.a, AxisZColor.a * axisZ));

    float fadeEnd = max(FadeDistance, abs(uViewPosition.y) * FadeHeightFactor);
    float distanceToCamera = length(position - uViewPosition.xz);
    color.a *= 1.0 - smoothstep(fadeEnd * 0.3, fadeEnd, distanceToCamera);
    if (color.a < 0.003)
    {
        discard;
    }
    FragColor = color;
}
)";
}
