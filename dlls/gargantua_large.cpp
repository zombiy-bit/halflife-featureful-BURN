// monster_gargantua_large
// Gargantua Large variant:
//   * left-hand flame:  +20 degrees yaw
//   * right-hand flame: -20 degrees yaw
//   * enlarged movement hull (96 x 96 x 96 units)
//   * disables ACT_RANGE_ATTACK1 / TASK_RANGE_ATTACK1 (model sequence 9)
//   * ignores Baby Gargantua kick event 7
//   * keeps its current enemy while that target remains valid
//
// This file depends on the existing gargantua.h declaration and on the
// FlameYawOffset() hook already added to CGargantua in gargantua.cpp.

#include "gargantua.h"

namespace
{
    // BABYGARG_AE_KICK is private to gargantua.cpp; its event number is 7.
    constexpr int GARGANTUA_LARGE_EVENT_KICK = 7;
}

class CGargantuaLarge : public CGargantua
{
public:
    const char* DefaultDisplayName() override
    {
        return "Gargantua Large";
    }

    // Enlarge the actual movement/solid hull.
    // CGargantua::Spawn() calls SetMySize(), which uses these virtual values.
    Vector DefaultMinHullSize() override
    {
        return Vector(-90.0f, -110.0f, 0.0f);
    }

    Vector DefaultMaxHullSize() override
    {
        return Vector(90.0f, 110.0f, 370.0f);
    }

    // Do not advertise or select the monster's Range Attack 1.
    // In the stock Gargantua schedule this is TASK_RANGE_ATTACK1, which
    // selects ACT_RANGE_ATTACK1 (the unwanted sequence 9 in this model).
    bool CheckRangeAttack1(float, float) override
    {
        return false;
    }

    // Extra guard: if a schedule or script still tries to start the range
    // attack task, complete that task without playing its attack animation.
    void StartTask(Task_t* pTask) override
    {
        if (pTask && pTask->iTask == TASK_RANGE_ATTACK1)
        {
            CGargantua::SetActivity(ACT_IDLE);
            TaskComplete();
            return;
        }

        CGargantua::StartTask(pTask);
    }

    // Final guard: never allow ACT_RANGE_ATTACK1 to select its model sequence.
    // Redirect it to idle, so sequence 9 is not started even if another code
    // path requests this activity directly.
    void SetActivity(Activity NewActivity) override
    {
        if (NewActivity == ACT_RANGE_ATTACK1)
        {
            CGargantua::SetActivity(ACT_IDLE);
            return;
        }

        CGargantua::SetActivity(NewActivity);
    }

    // Keep the current target while it is alive, hostile and has not been
    // declared lost. This prevents target switching merely because another
    // visible opponent becomes slightly closer.
    CBaseEntity* BestVisibleEnemy() override
    {
        CBaseEntity* pCurrentEnemy = m_hEnemy;

        if (pCurrentEnemy &&
            pCurrentEnemy->IsFullyAlive() &&
            !FBitSet(pCurrentEnemy->pev->flags, FL_NOTARGET) &&
            IRelationship(pCurrentEnemy) >= R_DL &&
            !HasConditions(bits_COND_ENEMY_DEAD | bits_COND_ENEMY_LOST))
        {
            return pCurrentEnemy;
        }

        return CBaseMonster::BestVisibleEnemy();
    }

    // Suppress the Baby Gargantua kick event. Preserve all other events,
    // including footsteps, breathing and the stomp event itself.
    void HandleAnimEvent(MonsterEvent_t* pEvent) override
    {
        if (!pEvent)
            return;

        if (pEvent->event == GARGANTUA_LARGE_EVENT_KICK)
            return;

        CGargantua::HandleAnimEvent(pEvent);
    }

protected:
    float FlameYawOffset(int flameIndex) const override
    {
        // Flame attachment 1 (index 0) = left hand.
        // Flame attachment 2 (index 1) = right hand.
        return (flameIndex == 0) ? 20.0f : -20.0f;
    }
};

LINK_ENTITY_TO_CLASS(monster_gargantua_large, CGargantuaLarge)
