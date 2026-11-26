#pragma once

#include "weapon_base_gun.h"
#include "mom_rocket.h"

#ifdef CLIENT_DLL
#define CMomentumRocketLauncher C_MomentumRocketLauncher
#endif

class CMomentumRocketLauncher : public CWeaponBaseGun
{
  public:
    DECLARE_CLASS(CMomentumRocketLauncher, CWeaponBaseGun);
    DECLARE_NETWORKCLASS();
    DECLARE_PREDICTABLE();

    CMomentumRocketLauncher();

    void Precache() OVERRIDE;
    void PrimaryAttack() OVERRIDE;
    void SecondaryAttack() override;

    void FizzleFrags();

    void GetProjectileFireSetup(CMomentumPlayer *pPlayer, Vector vecOffset, Vector *vecSrc, QAngle *angForward);

    WeaponID_t GetWeaponID() const OVERRIDE { return WEAPON_ROCKETLAUNCHER; }

    float DeployTime() const OVERRIDE { return 0.5f; }

    //frag stuff
    void ItemPostFrame() override;
    void DrawRadius();
    void StartGrenadeThrow();
    void ThrowGrenade(float flTimer);

    float GetGrenadeTimer() { return m_flTimer; }

    //dunno about this stuff for frag
    bool Deploy() override; // not needed?
    bool Holster(CBaseCombatWeapon *pSwitchTo) override;
    //#ifdef GAME_DLL
//#ifdef GAME_DLL
//    bool AllowsAutoSwitchFrom() const override { return !m_bPrimed; }
//    int CapabilitiesGet() override { return bits_CAP_WEAPON_RANGE_ATTACK1; }
//#endif

  protected:
    CNetworkVar(bool, m_bPrimed); // Set to true when the pin has been pulled but the grenade hasn't been thrown yet.
    CNetworkVar(bool, m_bNeedsRepress); // Require a release and repress of +attack before a new grenade can be primed
    CNetworkVar(float, m_flThrowTime);  // The time at which the grenade will be thrown.  If this value is 0 then the
                                        // time hasn't been set yet.
    CNetworkVar(float, m_flTimer); // Once the grenade is cooked, this gets incremented until the grenade is meant to go off.
    CNetworkVar(bool, m_bFizzleRepress); //release and repress +attack3 to fizzle
  private:
    bool DualFire() OVERRIDE { return true; }
};