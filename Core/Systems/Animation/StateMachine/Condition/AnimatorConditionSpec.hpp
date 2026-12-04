#pragma once
#include <pch.h>

namespace CoreEngine
{
    // Test of an IAnimatorCondition on its parameter. Each spec is a strategy created by AnimatorConditionFactory.
    enum class AnimatorConditionSpec
    {
        Greater,  // Float/Int > Threshold
        Less,     // Float/Int < Threshold
        Equals,   // Float/Int == Threshold
        NotEqual, // Float/Int != Threshold
        If,       // Bool/Trigger is true
        IfNot     // Bool/Trigger is false
    };
}
