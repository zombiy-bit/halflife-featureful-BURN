// env_model_shadow.cpp
#include "extdll.h"
#include "util.h"
#include "cbase.h"

class CEnvModelShadow : public CBaseAnimating
{
public:
    CEnvModelShadow() : m_iSDHLTLightmapId(0) {}

    void Spawn() override;
    void Precache() override;
    void KeyValue(KeyValueData* pkvd) override;

private:
    int m_iSDHLTLightmapId;
};

LINK_ENTITY_TO_CLASS(env_model_shadow, CEnvModelShadow);

void CEnvModelShadow::Precache()
{
    if (!FStringNull(pev->model))
        PRECACHE_MODEL(STRING(pev->model));
}

void CEnvModelShadow::KeyValue(KeyValueData* pkvd)
{
    if (FStrEq(pkvd->szKeyName, "sdhlt_mdl_lightmap"))
    {
        m_iSDHLTLightmapId = atoi(pkvd->szValue);
        if (m_iSDHLTLightmapId < 1 || m_iSDHLTLightmapId > 65535)
            m_iSDHLTLightmapId = 0;
        pkvd->fHandled = TRUE;
        ALERT(at_console, "SDHLT lightmaps: env_model_shadow parsed lightmap id %d\\n",
            m_iSDHLTLightmapId);
        return;
    }

    if (FStrEq(pkvd->szKeyName, "model"))
    {
        pev->model = ALLOC_STRING(pkvd->szValue);
        pkvd->fHandled = TRUE;
        return;
    }

    if (FStrEq(pkvd->szKeyName, "body"))
    {
        pev->body = atoi(pkvd->szValue);
        pkvd->fHandled = TRUE;
        return;
    }

    if (FStrEq(pkvd->szKeyName, "skin"))
    {
        pev->skin = atoi(pkvd->szValue);
        pkvd->fHandled = TRUE;
        return;
    }

    if (FStrEq(pkvd->szKeyName, "sequence"))
    {
        pev->sequence = atoi(pkvd->szValue);
        pkvd->fHandled = TRUE;
        return;
    }

    CBaseAnimating::KeyValue(pkvd);
}

void CEnvModelShadow::Spawn()
{
    int preservedLightmapTag = pev->iuser1;
    if (m_iSDHLTLightmapId > 0)
        preservedLightmapTag = (int)(0x53440000u | (unsigned int)m_iSDHLTLightmapId);

    if (FStringNull(pev->model))
    {
        ALERT(at_console, "env_model_shadow: missing model\n");
        UTIL_Remove(this);
        return;
    }

    Precache();

    SET_MODEL(ENT(pev), STRING(pev->model));

    // Preserve the compiler-generated value across model setup even when
    // KeyValue ran before the C++ entity instance was created.
    if (((unsigned int)preservedLightmapTag & 0xFFFF0000u) == 0x53440000u)
        pev->iuser1 = preservedLightmapTag;
    ALERT(at_console, "SDHLT lightmaps: env_model_shadow spawned '%s', key id %d, iuser1 0x%08x\\n",
        STRING(pev->model), m_iSDHLTLightmapId, (unsigned int)pev->iuser1);

    pev->movetype = MOVETYPE_NONE;
    pev->solid = SOLID_NOT;      // чтобы не мешал геймплею
    pev->takedamage = DAMAGE_NO;
    pev->effects &= ~EF_NODRAW;
    pev->rendermode = kRenderNormal;
    pev->renderamt = 255.0f;

    if (pev->scale <= 0.0f)
        pev->scale = 1.0f;

    // Даёт движку bbox модели, если понадобится для отладки/триггеров.
    SetObjectCollisionBox();

    ResetSequenceInfo();
}