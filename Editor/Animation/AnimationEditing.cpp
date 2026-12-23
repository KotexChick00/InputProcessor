#include <Editor/Animation/AnimationEditing.hpp>
#include <Systems/Animation/StateMachine/Condition/AnimatorConditionFactory.hpp>
#include <algorithm>
#include <format>

namespace Editor
{
    using CoreEngine::AnimatorComponent;
    using CoreEngine::Node;

    Node* AnimationEditing::FindAnimatorNode(Node* node)
    {
        for (Node* current = node; current != nullptr; current = current->GetParent())
        {
            if (current->HasComponent<AnimatorComponent>())
            {
                return current;
            }
        }
        return nullptr;
    }

    std::string AnimationEditing::MakeTargetPath(const Node& animatorNode, const Node& target)
    {
        std::vector<const Node*> chain;
        for (const Node* current = &target; current != &animatorNode; current = current->GetParent())
        {
            if (current == nullptr)
            {
                return std::string();
            }
            chain.push_back(current);
        }

        std::string path;
        for (auto it = chain.rbegin(); it != chain.rend(); ++it)
        {
            if (!path.empty())
            {
                path += '/';
            }
            path += (*it)->GetName();
        }
        return path;
    }

    AnimatorComponent* AnimationEditing::AddDefaultAnimator(Node& node)
    {
        Shared<CoreEngine::AnimatorController> controller = std::make_shared<CoreEngine::AnimatorController>(node.GetName() + " Animator");
        controller->AddState("Idle", controller->CreateClip("Idle"));
        AnimatorComponent* animator = node.AddComponent<AnimatorComponent>(controller);
        animator->Stop();
        return animator;
    }

    AnimatorComponent* AnimationEditing::EnsureAnimator(Node& node)
    {
        AnimatorComponent* animator = node.GetComponent<AnimatorComponent>();
        if (animator == nullptr)
        {
            return AddDefaultAnimator(node);
        }
        if (animator->GetController() == nullptr)
        {
            // An animator made by code without a controller: give it the default one.
            Shared<CoreEngine::AnimatorController> controller = std::make_shared<CoreEngine::AnimatorController>(node.GetName() + " Animator");
            controller->AddState("Idle", controller->CreateClip("Idle"));
            animator->SetController(controller);
            animator->Stop();
        }
        return animator;
    }

    bool AnimationEditing::StopAnimators(Node& root)
    {
        bool stopped = false;
        root.Traverse([&stopped](Node& node) {
            AnimatorComponent* animator = node.GetComponent<AnimatorComponent>();
            if (animator != nullptr && (animator->IsPlaying() || animator->IsPosing()))
            {
                animator->Stop();
                stopped = true;
            }
        });
        return stopped;
    }

    std::string AnimationEditing::MakeUniqueName(const std::string& base, const std::vector<std::string>& names)
    {
        const auto isUsed = [&names](const std::string& name) { return std::find(names.begin(), names.end(), name) != names.end(); };
        if (!isUsed(base))
        {
            return base;
        }
        for (int suffix = 1;; ++suffix)
        {
            const std::string name = base + " " + std::to_string(suffix);
            if (!isUsed(name))
            {
                return name;
            }
        }
    }

    const std::vector<std::string>& AnimationEditing::GetInterpolationNames()
    {
        static const std::vector<std::string> sNames = {"Step", "Linear", "Ease In", "Ease Out", "Ease In Out"};
        return sNames;
    }

    const std::vector<std::string>& AnimationEditing::GetWrapModeNames()
    {
        static const std::vector<std::string> sNames = {"Once", "Loop", "Ping Pong"};
        return sNames;
    }

    const std::vector<std::string>& AnimationEditing::GetConditionSpecNames()
    {
        static const std::vector<std::string> sNames = {"Greater", "Less", "Equals", "Not Equal", "If", "If Not"};
        return sNames;
    }

    const std::vector<std::string>& AnimationEditing::GetParameterSpecNames()
    {
        static const std::vector<std::string> sNames = {"Float", "Int", "Bool", "Trigger"};
        return sNames;
    }

    std::vector<CoreEngine::AnimatorConditionSpec> AnimationEditing::GetAllowedConditionSpecs(CoreEngine::AnimatorParameterSpec type)
    {
        using CoreEngine::AnimatorConditionSpec;
        using CoreEngine::AnimatorParameterSpec;
        switch (type)
        {
        case AnimatorParameterSpec::Float:
            return {AnimatorConditionSpec::Greater, AnimatorConditionSpec::Less};
        case AnimatorParameterSpec::Int:
            return {AnimatorConditionSpec::Greater, AnimatorConditionSpec::Less, AnimatorConditionSpec::Equals, AnimatorConditionSpec::NotEqual};
        case AnimatorParameterSpec::Bool:
            return {AnimatorConditionSpec::If, AnimatorConditionSpec::IfNot};
        case AnimatorParameterSpec::Trigger:
            return {AnimatorConditionSpec::If};
        }
        return {};
    }

    bool AnimationEditing::IsNumericParameter(CoreEngine::AnimatorParameterSpec type)
    {
        return type == CoreEngine::AnimatorParameterSpec::Float || type == CoreEngine::AnimatorParameterSpec::Int;
    }

    std::string AnimationEditing::DescribeCondition(const CoreEngine::IAnimatorCondition& condition)
    {
        using CoreEngine::AnimatorConditionSpec;
        const std::string& spec = GetConditionSpecNames()[static_cast<size_t>(condition.GetSpec())];
        const bool numeric = condition.GetSpec() != AnimatorConditionSpec::If && condition.GetSpec() != AnimatorConditionSpec::IfNot;
        return condition.GetParameter() + " " + spec + (numeric ? std::format(" {:g}", condition.GetThreshold()) : std::string());
    }

    CoreEngine::AnimatorTransition* AnimationEditing::FindTransition(
        CoreEngine::AnimatorController& controller, size_t fromState, size_t transition
    )
    {
        std::vector<CoreEngine::AnimatorTransition>* transitions = controller.GetTransitions(fromState);
        return transitions != nullptr && transition < transitions->size() ? &(*transitions)[transition] : nullptr;
    }

    size_t AnimationEditing::MoveKey(CoreEngine::IAnimationTrack& track, size_t key, float time)
    {
        time = std::max(time, 0.0f);
        const size_t existing = track.FindKey(time);
        return existing == CoreEngine::IAnimationTrack::NoKey || existing == key ? track.SetKeyTime(key, time) : key;
    }

    bool AnimationEditing::RenameState(
        CoreEngine::AnimatorController& controller, size_t state, const std::string& name
    )
    {
        const size_t existing = controller.FindState(name);
        CoreEngine::AnimatorState* renamed = controller.GetState(state);
        if (renamed == nullptr || name.empty() ||
            (existing != CoreEngine::AnimatorController::NoIndex && existing != state))
        {
            return false;
        }
        renamed->Name = name;
        return true;
    }

    void AnimationEditing::CreateStateClip(CoreEngine::AnimatorController& controller, size_t state)
    {
        CoreEngine::AnimatorState* player = controller.GetState(state);
        if (player == nullptr)
        {
            return;
        }
        std::vector<std::string> names;
        for (const Shared<CoreEngine::AnimationClip>& clip : controller.GetClips())
        {
            names.push_back(clip->GetName());
        }
        player->Clip = controller.CreateClip(MakeUniqueName(player->Name, names));
    }

    void AnimationEditing::SetConditionParameter(
        CoreEngine::AnimatorTransition& transition, size_t condition, const CoreEngine::AnimatorParameter& parameter
    )
    {
        if (condition >= transition.GetConditions().size())
        {
            return;
        }
        const CoreEngine::IAnimatorCondition& old = *transition.GetConditions()[condition];
        const std::vector<CoreEngine::AnimatorConditionSpec> allowed =
            GetAllowedConditionSpecs(parameter.DefaultValue.Type);
        const bool fits = std::ranges::find(allowed, old.GetSpec()) != allowed.end();
        transition.SetCondition(
            condition,
            CoreEngine::AnimatorConditionFactory::Create(
                fits ? old.GetSpec() : allowed.front(), parameter.Name, old.GetThreshold()
            )
        );
    }
}
