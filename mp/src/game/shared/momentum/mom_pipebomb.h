#pragma once

#include "mom_explosive.h"

#ifdef CLIENT_DLL
class CHudConcEntPanel;
#define CMomPipebombProjectile C_MomPipebombProjectile
#endif

#define PIPEBOMB_MAX_TIME 3.81f

class CMomPipebombProjectile : public CMomExplosive
{
  public:
    DECLARE_CLASS(CMomPipebombProjectile, CMomExplosive);
    DECLARE_NETWORKCLASS();

    ~CMomPipebombProjectile();

    void Spawn() override;
    void Precache() override;

    void BounceSound();

    bool IsArmed() const;

    //CNetworkVar(float, m_flDetonateTime);
    float m_flNextBounceSoundTime;

#ifdef GAME_DLL
    DECLARE_DATADESC();

    static CMomPipebombProjectile *Create(const Vector &position, const Vector &velocity, CBaseEntity *pOwner);

    void PlayFizzleSound() override;

    // Need *some* damage even though we don't actually do any, in order to distinguish
    // the difference between a "dud" conc and an active one. Stickybombs and rockets use the value of
    // "0" to be a dud, conc by default does 0 damage.
    float GetDamageAmount() override { return 1.0f; }

    void DrawRadius();
    void Explode();
    void AffectEntitiesInRadius();
    void TFCKnockbackFromDamage(const CTakeDamageInfo &info, float flBaseDamagefloat, float flRadius, trace_t *pTrace, bool bIsHHFrag);

    void Destroy() override;
    
    float GetGrenadeGravity() { return 1.0f; } //default MMod Value was 0.8, Corresponds to HL1's entity specific gravity: pGrenade->pev->gravity = 0.5; Conc is 0.81 
    float GetGrenadeFriction() { return 0.8f; } //default MMod Value was 0.3, Corresponds to HL1's final velocity multiplier CGrenade::BounceTouch: pev->velocity *= 0.8; //FF uses 0.7
    float GetGrenadeElasticity() { return 0.5f; } //default MMod Value was 0.6, Corresponds to HL1's entity specific friction: pGrenade->pev->friction = 0.6;
                                                  //Only used in backoff/overbounce calculation which is identical for HL1 and MMod, 
    float GetGrenadeRadius() { return 280.0f; }

    void WaterCheck();
    void GrenadeThink();

    //void SetDetonateTimerLength(float timer);
    bool IsInWorld() const;

    bool SetHandheld(bool state) { return m_bIsHandheld = state; }
    bool IsHandheld() const { return m_bIsHandheld; }

  private:
    void ResolveFlyCollisionCustom(trace_t &trace, Vector &vecVelocity) override;
    

    bool m_bIsHandheld;
    bool m_bHitwater;
    float m_flHitwaterTimer;
#else
    void CreateTrailParticles() override;
    void ClientThink() override;

    virtual ShadowType_t ShadowCastType() { return SHADOWS_NONE; }

  private:
    CHudConcEntPanel *m_pEntPanel;
#endif
  private:
#ifdef CLIENT_DLL
#else
    float m_flCreationTime;
#endif

    float m_flChargeTime;
};