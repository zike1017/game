#pragma once

#include "weapon_base_gun.h"
#include "mom_pipebomb.h"

#ifdef CLIENT_DLL
#define CMomentumPipebombLauncher C_MomentumPipebombLauncher
#endif

enum PipeDetonationStatus_t
{
    DET_STATUS_NONE = 0,            // You have 1+ out but they didn't detonate (are being removed most likely)
    DET_STATUS_FAIL = 1 << 0,       // There was at least one bomb that wasn't armed yet
    DET_STATUS_SUCCESS = 1 << 1     // There was at least one bomb that successfully detonated
};

class CMomentumPipebombLauncher : public CWeaponBaseGun
#ifdef GAME_DLL
, public IEntityListener
#endif
{
  public:
    DECLARE_CLASS(CMomentumPipebombLauncher, CWeaponBaseGun);
    DECLARE_NETWORKCLASS();
    DECLARE_PREDICTABLE();

    CMomentumPipebombLauncher();
    ~CMomentumPipebombLauncher();

    WeaponID_t GetWeaponID() const override { return WEAPON_PIPEBOMBLAUNCHER; }

    void Precache() override;

    void PrimaryAttack() override;
    void SecondaryAttack() override;

    void TertiaryAttack();

    bool Deploy() override;
    bool Holster(CBaseCombatWeapon *pSwitchingTo) override;
    void WeaponIdle() override;
    void ItemBusyFrame() override;
    void ItemPostFrame() override;

    void AddPipebomb(CMomPipebombProjectile *pBomb);
    int DetonateRemotePipebombs();
    void DeathNotice(CBaseEntity *pVictim);
    int GetPipebombCount() { return m_iPipebombCount.Get(); }
    float CalculateProjectileSpeed(float flProgress);

    bool IsChargeEnabled() { return m_bIsChargeEnabled.Get(); }
    bool SetChargeEnabled(bool state);
    CMomPipebombProjectile *GetPipeByCount(int count) { return m_iPipebombCount == m_Pipebombs.Size() ? m_Pipebombs[count] : nullptr; }
    void SetChargeBeginTime(float value) { m_flChargeBeginTime = value; }
    float GetChargeBeginTime() { return m_flChargeBeginTime; }
    float GetChargeMaxTime();

  private:
    void LaunchGrenade();
    bool DualFire() override { return true; }
    CMomPipebombProjectile *FirePipebomb(CMomentumPlayer *pPlayer);
    CMomPipebombProjectile *FireProjectile(CMomentumPlayer *pPlayer);

    CNetworkVar(int, m_iPipebombCount);
    CNetworkVar(float, m_flChargeBeginTime);
    float m_flLastDenySoundTime;

    // This var mainly serves to disable the charge animation, sound and turn the charge meter red if set to false
    // Networked so hud code can check the state
    CNetworkVar(bool, m_bIsChargeEnabled);

    // List of active pipebombs
    typedef CHandle<CMomPipebombProjectile> PipebombHandle;
    CUtlVector<PipebombHandle> m_Pipebombs;

    CMomentumPipebombLauncher(const CMomentumPipebombLauncher &) {}

    CNetworkVar(bool, m_bEarlyPrimaryFire);
};