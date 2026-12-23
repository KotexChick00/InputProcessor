#pragma once
#include <pch.h>
#include <string>

namespace CoreEngine
{
    // Type of an animator parameter.
    enum class AnimatorParameterSpec
    {
        Float,
        Int,
        Bool,
        Trigger // A bool that is reset when a transition using it fires
    };

    // Value of an animator parameter; only the field of its Type is used (Bool for a Trigger).
    struct CORE_API AnimatorParameterValue
    {
        AnimatorParameterSpec Type = AnimatorParameterSpec::Float;
        float Float = 0.f;
        int Int = 0;
        bool Bool = false;

        bool operator==(const AnimatorParameterValue&) const = default;

        static AnimatorParameterValue MakeFloat(float value)
        {
            AnimatorParameterValue result;
            result.Type = AnimatorParameterSpec::Float;
            result.Float = value;
            return result;
        }
        static AnimatorParameterValue MakeInt(int value)
        {
            AnimatorParameterValue result;
            result.Type = AnimatorParameterSpec::Int;
            result.Int = value;
            return result;
        }
        static AnimatorParameterValue MakeBool(bool value)
        {
            AnimatorParameterValue result;
            result.Type = AnimatorParameterSpec::Bool;
            result.Bool = value;
            return result;
        }
        static AnimatorParameterValue MakeTrigger()
        {
            AnimatorParameterValue result;
            result.Type = AnimatorParameterSpec::Trigger;
            return result;
        }

        // The value as a number, for the comparisons: a Bool or Trigger is 0 or 1. A double holds every int and float
        // exactly (as a float, 16777217 would be 16777216).
        double AsNumber() const
        {
            switch (Type)
            {
            case AnimatorParameterSpec::Float:
                return Float;
            case AnimatorParameterSpec::Int:     return Int;
            case AnimatorParameterSpec::Bool:
            case AnimatorParameterSpec::Trigger: return Bool ? 1.0 : 0.0;
            }
            return 0.0;
        }
    };

    // A parameter declared in an AnimatorController: each AnimatorComponent holds its own value, starting at
    // DefaultValue. Scripts set them (AnimatorComponent::SetFloat, ...) and transition conditions read them.
    struct CORE_API AnimatorParameter
    {
        std::string Name;
        AnimatorParameterValue DefaultValue;

        bool operator==(const AnimatorParameter&) const = default;
    };
}
