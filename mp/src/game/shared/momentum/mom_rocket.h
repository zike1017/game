#pragma once

#include "mom_explosive.h"

#ifdef CLIENT_DLL
#define CMomRocket C_MomRocket
#endif

class CMomRocket : public CMomExplosive
{
  public:
    DECLARE_CLASS(CMomRocket, CMomExplosive);
    DECLARE_NETWORKCLASS();

    void Spawn() override;

#ifdef CLIENT_DLL
    float GetDrawDelayTime() override;
    void CreateTrailParticles() override;

#else
    float GetDamageAmount() override;
    float GetTFCRocketRadius() { return 102.0f; }
    void Destroy() override;
    void PlayFizzleSound() override;

    void RocketTouch(CBaseEntity *pOther);
    void Explode(trace_t *pTrace, CBaseEntity *pOther);
    void TFCKnockbackFromDamage(const CTakeDamageInfo &info, float flBaseDamagefloat, float flRadius, trace_t *pTrace, bool bIsHHFrag);

    static CMomRocket *EmitRocket(const Vector &vecOrigin, const QAngle &vecAngles, CBaseEntity *pOwner);

  private:
    void SpawnRocketSurprise();
    void StopTrailSound();
#endif
};