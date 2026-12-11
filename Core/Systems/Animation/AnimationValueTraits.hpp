#pragma once
#include <pch.h>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace CoreEngine
{
    // How an animated value of type T is mixed: Lerp(a, b, t) goes from a (t = 0) to b (t = 1).
    // AnimationTrack<T> uses it between two keyframes (with t eased by the IKeyInterpolation strategy) and to
    // blend two clips during a crossfade. The primary template is left without Lerp: a property of an
    // unsupported type fails to compile where it is used. To animate a new type, add a specialization here.
    template <typename T>
    struct AnimationValueTraits
    {
        CORE_STATIC_ASSERT(sizeof(T) == 0, "This type can't be animated: add an AnimationValueTraits<T> specialization");
    };

    template <>
    struct AnimationValueTraits<float>
    {
        static float Lerp(float a, float b, float t) { return a + (b - a) * t; }
    };

    template <>
    struct AnimationValueTraits<glm::vec2>
    {
        static glm::vec2 Lerp(const glm::vec2& a, const glm::vec2& b, float t) { return glm::mix(a, b, t); }
    };

    template <>
    struct AnimationValueTraits<glm::vec3>
    {
        static glm::vec3 Lerp(const glm::vec3& a, const glm::vec3& b, float t) { return glm::mix(a, b, t); }
    };

    template <>
    struct AnimationValueTraits<glm::vec4>
    {
        static glm::vec4 Lerp(const glm::vec4& a, const glm::vec4& b, float t) { return glm::mix(a, b, t); }
    };

    // ColorRGBA has no operators: channel by channel.
    template <>
    struct AnimationValueTraits<ColorRGBA>
    {
        static ColorRGBA Lerp(const ColorRGBA& a, const ColorRGBA& b, float t)
        {
            return ColorRGBA(a.Red + (b.Red - a.Red) * t, a.Green + (b.Green - a.Green) * t, a.Blue + (b.Blue - a.Blue) * t, a.Alpha + (b.Alpha - a.Alpha) * t);
        }
    };

    // A component-wise lerp wouldn't stay a unit quaternion (the object would shrink or skew mid-way): slerp turns
    // at constant speed along the shortest arc.
    template <>
    struct AnimationValueTraits<glm::quat>
    {
        static glm::quat Lerp(const glm::quat& a, const glm::quat& b, float t) { return glm::slerp(a, b, t); }
    };

    // No value in between: keeps a until t reaches 1, so every interpolation acts as Step.
    template <>
    struct AnimationValueTraits<bool>
    {
        static bool Lerp(bool a, bool b, float t) { return t >= 1.f ? b : a; }
    };
}
