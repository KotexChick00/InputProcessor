#pragma once
#include <pch.h>
#include <Scene/Node.hpp>
#include <Systems/Animation/AnimatorComponent.hpp>
#include <Systems/Animation/StateMachine/Condition/IAnimatorCondition.hpp>
#include <string>
#include <vector>

namespace Editor
{
    // Helpers shared by the Animator inspector and the Animation / Animator panels.
    class AnimationEditing
    {
    public:
        // The node itself or its nearest ancestor with an AnimatorComponent; null when none.
        static CoreEngine::Node* FindAnimatorNode(CoreEngine::Node* node);
        // Path of target under animatorNode as a track expects it (child names separated by '/', empty for
        // animatorNode itself); empty too when target isn't in its subtree.
        static std::string MakeTargetPath(const CoreEngine::Node& animatorNode, const CoreEngine::Node& target);
        // Adds an AnimatorComponent with a new controller: one state "Idle" playing an empty looping clip "Idle".
        // Stopped, so the edited scene doesn't start moving by itself.
        static CoreEngine::AnimatorComponent* AddDefaultAnimator(CoreEngine::Node& node);
        // The "Add Animator" button: AddDefaultAnimator, or a default controller for an animator without one.
        static CoreEngine::AnimatorComponent* EnsureAnimator(CoreEngine::Node& node);
        // A name not used by any of names: base, then "base 1", "base 2", ...
        static std::string MakeUniqueName(const std::string& base, const std::vector<std::string>& names);

        // Labels in the order of the enums.
        static const std::vector<std::string>& GetInterpolationNames();  // KeyInterpolationSpec
        static const std::vector<std::string>& GetWrapModeNames();       // AnimationWrapMode
        static const std::vector<std::string>& GetConditionSpecNames();  // AnimatorConditionSpec
        static const std::vector<std::string>& GetParameterSpecNames();  // AnimatorParameterSpec

        // The condition modes that make sense for a parameter type; the first one is the default for a new condition.
        static std::vector<CoreEngine::AnimatorConditionSpec> GetAllowedConditionSpecs(CoreEngine::AnimatorParameterSpec type);
        // Float and Int parameters are compared with a threshold; Bool and Trigger are not.
        static bool IsNumericParameter(CoreEngine::AnimatorParameterSpec type);
        // "Speed Greater 0.5" for a numeric condition, "Grounded If" for the others.
        static std::string DescribeCondition(const CoreEngine::IAnimatorCondition& condition);
    };
}
