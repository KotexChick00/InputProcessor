#pragma once

namespace Editor
{
    // An edit that can be taken back and made again. It is made for an edit that is already done, and is called in turns:
    // Undo, Redo, Undo... The world is then as the edit left it (Undo) or as it was before (Redo). It keeps no node
    // pointer and no EntityID: a deleted node comes back as another one.
    class IHistoryStep
    {
    public:
        virtual ~IHistoryStep() = default;
        virtual void Undo() = 0;
        virtual void Redo() = 0;
    };
}
