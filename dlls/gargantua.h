#ifndef GARGANTUA_H
#define GARGANTUA_H

// This is the shared declaration of CGargantua for additional Gargantua
// variants. Keep this class declaration token-identical to the declaration
// in gargantua.cpp. C++ permits the same class definition in multiple
// translation units when the definitions are identical.

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "nodes.h"
#include "monsters.h"
#include "schedule.h"
#include "customentity.h"
#include "effects.h"
#include "soundent.h"
#include "decals.h"
#include "explode.h"
#include "func_break.h"
#include "scripted.h"
#include "followingmonster.h"
#include "gamerules.h"
#include "game.h"
#include "fx_flags.h"
#include "locus.h"
#include "common_soundscripts.h"
#include "visuals_utils.h"

struct StompParams;

class CGargantua : public CFollowingMonster
{
public:
    void Spawn() override;
    void Precache() override;
    void UpdateOnRemove() override;
    void SetYawSpeed() override;
    int DefaultClassify() override;
    const char* DefaultGibModel() override { return "models/metalplategibs.mdl"; }
    const char* DefaultDisplayName() override { return "Gargantua"; }
    DamageInfo DefaultTransformDamageInfo(entvars_t *pevInflictor, entvars_t *pevAttacker, const DamageInfo& inputDamageInfo) override;
    DamageInfo DefaultHandleTraceAttack(entvars_t *pevInflictor, entvars_t *pevAttacker, const DamageInfo &inputDamageInfo, Vector vecDir, TraceResult *ptr) override;
    void HandleAnimEvent( MonsterEvent_t *pEvent ) override;
    bool FVisible(CBaseEntity *pEntity, CBaseEntity** ppSightBlocker = nullptr) override;
    bool FCanCheckAttacks() override;
    bool CheckMeleeAttack1( float flDot, float flDist ) override;        // Swipe
    bool CheckMeleeAttack2( float flDot, float flDist ) override;        // Flames
    bool CheckRangeAttack1( float flDot, float flDist ) override;        // Stomp attack
    bool WantsToGetCloseToEnemy() override {
        return true;
    }
    void SetObjectCollisionBox() override
    {
        SetMyObjectCollisionBox(Vector( -80, -80, 0 ), Vector( 80, 80, 214 ));
    }
    Schedule_t *GetSchedule() override;
    Schedule_t *GetScheduleOfType( int Type ) override;
    void StartTask( Task_t *pTask ) override;
    void RunTask( Task_t *pTask ) override;

    void PlayUseSentence() override;
    void PlayUnUseSentence() override;

    void PrescheduleThink() override;

    PainSoundRule DefaultPainSoundRule() override;
    void PainSound() override;
    KilledResult Killed( entvars_t *pevInflictor, entvars_t *pevAttacker, int iGib ) override;
    void OnDying(bool gibbed) override;
    void DeathEffect();
    void EyeOff();
    void EyeOn( int level );
    void EyeUpdate();
    void StompAttack();
    void FlameCreate();
    void FlameUpdate();
    void FlameControls( float angleX, float angleY );
    void FlameDestroy();
    inline bool FlameIsOn() { return m_pFlame[0] != NULL; }

    void FlameDamage( Vector vecStart, Vector vecEnd, entvars_t *pevInflictor, entvars_t *pevAttacker, const DamageInfo& damageInfo, int iClassIgnore );
    int Save( CSave &save ) override;
    int Restore( CRestore &restore ) override;
    static TYPEDESCRIPTION m_SaveData[];

    CUSTOM_SCHEDULES

    int DefaultSizeForGrapple() override { return GRAPPLE_LARGE; }
    Vector DefaultMinHullSize() override {
        return Vector( -32.0f, -32.0f, 0.0f );
    }
    Vector DefaultMaxHullSize() override {
        return Vector( 32.0f, 32.0f, 64.0f );
    }

    int m_GargGibModel;
protected:
    virtual float DefaultHealth();
    virtual float FireAttackDamage();
    virtual float StompAttackDamage();
    virtual const char* DefaultModel();
    virtual void FootEffect();
    virtual void MakeStomp(const StompParams& stompParams);
    virtual void StompEffect();
    virtual float FlameLength();
    virtual float FlameYawOffset(int flameIndex) const { return 0.0f; }
    virtual const Visual* GetWideFlameVisual();
    virtual const Visual* GetNarrowFlameVisual();
    virtual void BreatheSound();
    virtual void AttackSound();
    virtual float FlameTimeDivider();
    virtual Vector StompAttackStartVec();
    static constexpr const char* attackHitSoundScript = "Garg.AttackHit";
    static constexpr const char* attackMissSoundScript = "Garg.AttackMiss";
    static const NamedSoundScript flameOnSoundScript;
    static const NamedSoundScript flameRunSoundScript;
    static const NamedSoundScript flameOffSoundScript;
    static const NamedSoundScript footSoundScript;
    static const NamedSoundScript idleSoundScript;
    static const NamedSoundScript alertSoundScript;
    static const NamedSoundScript painSoundScript;
    static const NamedSoundScript attackSoundScript;
    static const NamedSoundScript stompSoundScript;
    static const NamedSoundScript breathSoundScript;
    static const char *pRicSounds[];

    static const NamedVisual eyeVisual;
    static const NamedVisual flameVisual;
    static const NamedVisual bigFlameVisual;
    static const NamedVisual smallFlameVisual;
    static const NamedVisual flameLightVisual;
    virtual const char* AttackHitSound() {
        return attackHitSoundScript;
    }
    virtual const char* AttackMissSound() {
        return attackMissSoundScript;
    }
    virtual void FlameOnSound() {
        EmitSoundScript(flameOnSoundScript);
    }
    virtual void FlameRunSound() {
        EmitSoundScript(flameRunSoundScript);
    }
    virtual void FlameOffSound() {
        EmitSoundScript(flameOffSoundScript);
    }

    CSprite        *m_pEyeGlow;        // Glow around the eyes
    CBeam        *m_pFlame[4];        // Flame beams
    int        m_eyeBrightness;    // Brightness target
    float        m_seeTime;        // Time to attack (when I see the enemy, I set this)
    float        m_flameTime;        // Time of next flame attack
    float        m_streakTime;        // streak timer (don't send too many)
    float        m_flameX;        // Flame thrower aim
    float        m_flameY;
    float m_stompTime;
    float m_breatheTime;

    const Visual* m_eyeVisual; // this is accessed quite often so cache it
    const Visual* m_flameVisual; // this is accessed quite often so cache it

    bool m_checkStompAttackOnly;
};

#endif // GARGANTUA_H
