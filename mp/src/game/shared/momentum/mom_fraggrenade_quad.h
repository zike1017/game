#pragma once

#include "mom_explosive.h"

#ifdef CLIENT_DLL
class CHudConcEntPanel;
#define CMomFragQProjectile C_MomFragQProjectile
#endif

#define FRAGQ_MAX_TIME 3.81f

class CMomFragQProjectile : public CMomExplosive
{
  public:
    DECLARE_CLASS(CMomFragQProjectile, CMomExplosive);
    DECLARE_NETWORKCLASS();

    ~CMomFragQProjectile();

    void Spawn() override;
    void Precache() override;

    void BounceSound();

    CNetworkVar(float, m_flDetonateTime);
    float m_flNextBounceSoundTime;

#ifdef GAME_DLL
    DECLARE_DATADESC();

    static CMomFragQProjectile *Create(float fTimer, const Vector &position, const Vector &velocity, CBaseEntity *pOwner);

    void PlayFizzleSound() override;

    // Need *some* damage even though we don't actually do any, in order to distinguish
    // the difference between a "dud" conc and an active one. Stickybombs and rockets use the value of
    // "0" to be a dud, conc by default does 0 damage.
    float GetDamageAmount() override { return 180.0f; } //Frag knockback calculations are done separately and want to avoid all other knockback/damage code

    void DrawRadius();
    void Explode();
    void TFCKnockbackFromDamage(const CTakeDamageInfo &info, float flBaseDamagefloat, float flRadius, trace_t *pTrace, bool bIsHHFrag);

    void Destroy() override;
    
    float GetVerticalSpeedThreshold() { return 6.48f; } //pmove->velocity[2] < pmove->movevars->gravity * pmove->frametime which is 800 * 0.01 * Conc's Gravity Multiplier

    float GetGrenadeGravity() { return 0.81f; } //default MMod Value was 0.8, Corresponds to HL1's entity specific gravity: pGrenade->pev->gravity = 0.5; Conc is 0.81 
    float GetGrenadeFriction() { return 0.6f; } //default MMod Value was 0.3, Corresponds to HL1's final velocity multiplier CGrenade::BounceTouch: pev->velocity *= 0.8;
    float GetGrenadeElasticity() { return 0.6f; } //default MMod Value was 0.6, Corresponds to HL1's entity specific friction: pGrenade->pev->friction = 0.6;
                                                  //Only used in backoff/overbounce calculation which is identical for HL1 and MMod, 
    float GetGrenadeRadius() { return 370.0f; } //450+ feels way too big, in practice looks more like 368-384, FF reference 352 (you get 384 with the +32 offset)
                                                //TFC will hit you from 375 units away while standing straight above, 370.0f reproduces that behavior 
    void WaterCheck();
    void GrenadeThink();

    void SetDetonateTimerLength(float timer);
    bool IsInWorld() const;

    bool SetHandheld(bool state) { return m_bIsHandheld = state; }
    bool IsHandheld() const { return m_bIsHandheld; }

  private:
    void ResolveFlyCollisionCustom(trace_t &trace, Vector &vecVelocity) override;
    
    Vector m_vecLastOrigin = vec3_origin; //TFC gets the origin on the frame it calls the explosion, then on the next frame position has changed but still uses last frame's origin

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
};