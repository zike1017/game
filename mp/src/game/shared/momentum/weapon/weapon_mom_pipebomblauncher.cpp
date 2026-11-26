#include "cbase.h"

#include "weapon_mom_pipebomblauncher.h"

#include "in_buttons.h"
#include "mom_player_shared.h"
#include "mom_system_gamemode.h"

#ifdef CLIENT_DLL
#include "prediction.h"
#else
#include "momentum/mom_triggers.h"
#include "momentum/ghost_client.h"
#endif

#include "tier0/memdbgon.h"

#define MOM_PIPEBOMB_MIN_CHARGE_VEL 600
#define MOM_PIPEBOMB_MAX_CHARGE_VEL 2400
#define MOM_PIPEBOMB_MAX_CHARGE_TIME 4.0f
#define MOM_PIPEBOMB_BUFFER_WINDOW 0.05f

#define MOM_PIPELAUNCHER_SOUND_SHOT "single_shot"
#define MOM_PIPELAUNCHER_SOUND_SHOT_CHARGED "charged_shot"
#define MOM_PIPELAUNCHER_SOUND_DET_FAIL "deny"
#define MOM_PIPELAUNCHER_SOUND_DET_SUCCESS "detonate"
#define MOM_PIPELAUNCHER_SOUND_CHARGE "charge"
#define MOM_PIPELAUNCHER_SOUND_CHARGE_STOP "chargestop"

MAKE_TOGGLE_CONVAR(mom_pipe_sound_detonate_fail_enable, "1", FCVAR_ARCHIVE | FCVAR_REPLICATED, "Toggle the pipe launcher detonate fail sound. 0 = OFF, 1 = ON\n");
MAKE_TOGGLE_CONVAR(mom_pipe_sound_detonate_success_enable, "1", FCVAR_ARCHIVE | FCVAR_REPLICATED, "Toggle the pipe launcher detonate success sound. 0 = OFF, 1 = ON\n");
MAKE_TOGGLE_CONVAR(mom_pipe_sound_charge_enable, "1", FCVAR_ARCHIVE | FCVAR_REPLICATED, "Toggle the pipe launcher charging sound. 0 = OFF, 1 = ON\n");
MAKE_TOGGLE_CONVAR(mom_pipe_sound_shot_enable, "1", FCVAR_ARCHIVE | FCVAR_REPLICATED, "Toggle the pipe launcher firing sound. 0 = OFF, 1 = ON\n");

MAKE_CONVAR(mom_pipe_sound_shot_charged_threshold, "2", FCVAR_ARCHIVE | FCVAR_REPLICATED,
           "Sets the amount of time a pipe needs to be charged before playing a more powerful version of the pipe shot.\n", 0.0f, MOM_PIPEBOMB_MAX_CHARGE_TIME + 1.0f);

IMPLEMENT_NETWORKCLASS_ALIASED(MomentumPipebombLauncher, DT_MomentumPipebombLauncher)

BEGIN_NETWORK_TABLE(CMomentumPipebombLauncher, DT_MomentumPipebombLauncher)
#ifdef CLIENT_DLL
    RecvPropInt(RECVINFO(m_iPipebombCount)),
    RecvPropFloat(RECVINFO(m_flChargeBeginTime)),
    RecvPropBool(RECVINFO(m_bIsChargeEnabled)),
    RecvPropBool(RECVINFO(m_bEarlyPrimaryFire)),
#else
    SendPropInt(SENDINFO(m_iPipebombCount), 5, SPROP_UNSIGNED),
    SendPropFloat(SENDINFO(m_flChargeBeginTime), 5, SPROP_NOSCALE | SPROP_CHANGES_OFTEN),
    SendPropBool(SENDINFO(m_bIsChargeEnabled)),
    SendPropBool(SENDINFO(m_bEarlyPrimaryFire)),
#endif
END_NETWORK_TABLE()

#ifdef CLIENT_DLL
BEGIN_PREDICTION_DATA(CMomentumPipebombLauncher) 
    DEFINE_PRED_FIELD(m_flChargeBeginTime, FIELD_FLOAT, FTYPEDESC_INSENDTABLE),
    DEFINE_PRED_FIELD(m_bEarlyPrimaryFire, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE)
END_PREDICTION_DATA()
#endif

LINK_ENTITY_TO_CLASS(weapon_momentum_pipebomblauncher, CMomentumPipebombLauncher);
PRECACHE_WEAPON_REGISTER(weapon_momentum_pipebomblauncher);

CMomentumPipebombLauncher::CMomentumPipebombLauncher()
{
    m_flTimeToIdleAfterFire = 0.6f;
    m_flLastDenySoundTime = 0.0f;
    m_flChargeBeginTime = 0.0f;
    m_bIsChargeEnabled.Set(true);
    m_iPipebombCount.Set(0);
    m_bEarlyPrimaryFire.Set(false);
}

CMomentumPipebombLauncher::~CMomentumPipebombLauncher()
{
#ifdef GAME_DLL
    if (m_iPipebombCount)
    {
        FOR_EACH_VEC(m_Pipebombs, i)
        {
            const auto pPipebomb = m_Pipebombs[i];
            if (pPipebomb)
            {
                pPipebomb->Fizzle();
            }
        }
    }
#endif
}

void CMomentumPipebombLauncher::Precache()
{
    BaseClass::Precache();

#ifndef CLIENT_DLL
    UTIL_PrecacheOther("momentum_pipebomb");
#endif
}

//-----------------------------------------------------------------------------
// Purpose: Reset the charge when we holster
//-----------------------------------------------------------------------------
bool CMomentumPipebombLauncher::Holster(CBaseCombatWeapon *pSwitchingTo)
{
    m_flChargeBeginTime = 0;
    StopWeaponSound(GetWeaponSound(MOM_PIPELAUNCHER_SOUND_CHARGE));

    return BaseClass::Holster(pSwitchingTo);
}

//-----------------------------------------------------------------------------
// Purpose: Reset the charge when we deploy
//-----------------------------------------------------------------------------
bool CMomentumPipebombLauncher::Deploy()
{
    m_flChargeBeginTime = 0;

    return BaseClass::Deploy();
}

void CMomentumPipebombLauncher::WeaponIdle()
{
    if (m_flChargeBeginTime > 0 && m_flChargeBeginTime <= gpGlobals->curtime)
    {
        LaunchGrenade();
    }
    else
    {
        BaseClass::WeaponIdle();
    }
}

void CMomentumPipebombLauncher::LaunchGrenade()
{
    CMomentumPlayer *pPlayer = GetPlayerOwner();

    if (!pPlayer)
        return;

    SendWeaponAnim(ACT_VM_PRIMARYATTACK);

    pPlayer->SetAnimation(PLAYER_ATTACK1);

    const auto pProjectile = FireProjectile(pPlayer);
    if (pProjectile)
    {
        // Save the charge time to scale the detonation timer.
        //pProjectile->SetChargeTime(gpGlobals->curtime - m_flChargeBeginTime);
    }

    // Set next attack times.
    m_flNextPrimaryAttack = gpGlobals->curtime + 0.6f;
    m_flLastDenySoundTime = gpGlobals->curtime;

    SetWeaponIdleTime(gpGlobals->curtime + m_flTimeToIdleAfterFire);
    pPlayer->m_iShotsFired++;

    m_bEarlyPrimaryFire = false;

    DoFireEffects();

    StopWeaponSound(GetWeaponSound(MOM_PIPELAUNCHER_SOUND_CHARGE));

    if (mom_pipe_sound_shot_enable.GetBool())
    {
        const auto bNormalSound = gpGlobals->curtime - m_flChargeBeginTime < mom_pipe_sound_shot_charged_threshold.GetFloat() || !m_bIsChargeEnabled.Get();
        WeaponSound(GetWeaponSound(bNormalSound ? MOM_PIPELAUNCHER_SOUND_SHOT : MOM_PIPELAUNCHER_SOUND_SHOT_CHARGED));
    }

    m_flChargeBeginTime = 0;
}

void CMomentumPipebombLauncher::ItemBusyFrame()
{
#ifdef GAME_DLL
    CMomentumPlayer *pOwner = GetPlayerOwner();
    if (pOwner && pOwner->m_nButtons & (IN_ATTACK2))
    {
        SecondaryAttack();
    }
#endif

    BaseClass::ItemBusyFrame();
}

void CMomentumPipebombLauncher::ItemPostFrame()
{
    BaseClass::ItemPostFrame();

    // Allow player to fire and detonate at the same time.
    CMomentumPlayer *pOwner = GetPlayerOwner();
    if (!pOwner)
        return;

    const float flTimeToNextAttack = m_flNextPrimaryAttack - gpGlobals->curtime;
    const bool bIsInBufferWindow = flTimeToNextAttack > 0.0f && flTimeToNextAttack <= MOM_PIPEBOMB_BUFFER_WINDOW;
    const bool bPressingM1 = pOwner->m_nButtons & IN_ATTACK;

    if (bIsInBufferWindow)
    {
        if (bPressingM1)
        {
            if (!m_bEarlyPrimaryFire)
                m_bEarlyPrimaryFire.Set(true);
        }
        else if (m_bEarlyPrimaryFire)
        {
            m_flChargeBeginTime = m_flNextPrimaryAttack;
        }
    }
    else if (m_bEarlyPrimaryFire)
    {
        // rare case:
        // was just clicked inside buffer but charge begin time was not updated
        m_bEarlyPrimaryFire.Set(false);
        m_flChargeBeginTime = m_flNextPrimaryAttack;
    }

    if (!bPressingM1 && m_flChargeBeginTime > 0.0f && m_flChargeBeginTime <= gpGlobals->curtime)
    {
        LaunchGrenade();
    }
}

void CMomentumPipebombLauncher::PrimaryAttack()
{
    const auto pPlayer = GetPlayerOwner();
    if (!pPlayer)
        return;

    // Are we capable of firing again?
    if (m_flNextPrimaryAttack > gpGlobals->curtime)
        return;

    LaunchGrenade();


    //CHarging logic we don't want
    //if (m_flChargeBeginTime <= 0)
    //{
    //    // save that we had the attack button down
    //    m_flChargeBeginTime = gpGlobals->curtime;

    //    if (m_bIsChargeEnabled.Get())
    //    {
    //        SendWeaponAnim(ACT_VM_PULLBACK);

    //        if (mom_pipe_sound_charge_enable.GetBool())
    //        {
    //            WeaponSound(GetWeaponSound(MOM_PIPELAUNCHER_SOUND_CHARGE));
    //        }
    //    }
    //}
    //else
    //{
    //    float flTotalChargeTime = gpGlobals->curtime - m_flChargeBeginTime;
    //    if (flTotalChargeTime >= MOM_PIPEBOMB_MAX_CHARGE_TIME)
    //    {
    //        if (m_bIsChargeEnabled)
    //        {
    //            LaunchGrenade();
    //        }
    //        else
    //        {
    //            // stop this from getting too large
    //            m_flChargeBeginTime = 0.0f;
    //        }
    //    }
    //}
}

void CMomentumPipebombLauncher::SecondaryAttack()
{
    if (m_iPipebombCount == 0)
        return;

    const auto pPlayer = GetPlayerOwner();

    if (!pPlayer)
        return;

    const auto detStatus = DetonateRemotePipebombs();

    bool bPlayedFail = false;
    if (detStatus & DET_STATUS_FAIL)
    {
        if (m_flLastDenySoundTime <= gpGlobals->curtime)
        {
            m_flLastDenySoundTime = gpGlobals->curtime + 1.0f;

            if (mom_pipe_sound_detonate_fail_enable.GetBool())
            {
                WeaponSound(GetWeaponSound(MOM_PIPELAUNCHER_SOUND_DET_FAIL));
                bPlayedFail = true;
            }
        }
    }

    if (!bPlayedFail && (detStatus & DET_STATUS_SUCCESS))
    {
        if (mom_pipe_sound_detonate_success_enable.GetBool())
        {
            WeaponSound(GetWeaponSound(MOM_PIPELAUNCHER_SOUND_DET_SUCCESS));
        }
    }
}

float CMomentumPipebombLauncher::CalculateProjectileSpeed(float flProgress)
{
    return RemapValClamped(flProgress, 0.0f, MOM_PIPEBOMB_MAX_CHARGE_TIME, MOM_PIPEBOMB_MIN_CHARGE_VEL, MOM_PIPEBOMB_MAX_CHARGE_VEL);
}

bool CMomentumPipebombLauncher::SetChargeEnabled(bool state)
{
    if (!state)
    {
        StopWeaponSound(GetWeaponSound(MOM_PIPELAUNCHER_SOUND_CHARGE));
        if (m_flChargeBeginTime > 0) // was charging when disabled
        {
            SendWeaponAnim(ACT_VM_PULLBACK_SPECIAL);
            if (mom_pipe_sound_charge_enable.GetBool())
            {
                WeaponSound(GetWeaponSound(MOM_PIPELAUNCHER_SOUND_CHARGE_STOP));
            }
        }
    }
    return m_bIsChargeEnabled.Set(state); 
}

//-----------------------------------------------------------------------------
// Purpose: Add pipebombs to our list as they're fired
//-----------------------------------------------------------------------------
CMomPipebombProjectile *CMomentumPipebombLauncher::FireProjectile(CMomentumPlayer *pPlayer)
{
    const auto pProjectile = FirePipebomb(pPlayer);
#ifdef GAME_DLL
    if (pProjectile)
    {
        // If we've gone over the max pipebomb count, fizzle the oldest
        if (m_Pipebombs.Count() >= MOM_WEAPON_PIPEBOMB_COUNT)
        {
            CMomPipebombProjectile *pTemp = m_Pipebombs[0];
            if (pTemp)
            {
                pTemp->Fizzle();
            }

            m_Pipebombs.Remove(0);
        }

        AddPipebomb(pProjectile);
    }
#endif
    return pProjectile;
}

CMomPipebombProjectile *CMomentumPipebombLauncher::FirePipebomb(CMomentumPlayer *pPlayer)
{
#ifdef GAME_DLL
    static ConVarRef cl_righthand("cl_righthand");

    //float vel = CalculateProjectileSpeed(gpGlobals->curtime - m_flChargeBeginTime);
    //CTriggerZone *pZone = pPlayer->GetCurrentZoneTrigger();

    //if (pZone && pZone->GetZoneType() == ZONE_TYPE_START)
    //{
    //    if (pZone->IsTouching(pPlayer))
    //    {
    //        vel = 600.0f;
    //    }
    //}

    float vel = 600.0f;
    float yOffset = 8.0f;

    if (!cl_righthand.GetBool())
    {
        yOffset *= -1.0f;
    }

    const QAngle angPlayer = pPlayer->EyeAngles();

    Vector vecForward, vecRight, vecUp;
    AngleVectors(angPlayer, &vecForward, &vecRight, &vecUp);

    Vector vecSrc = pPlayer->Weapon_ShootPosition();
    //FIX FIRE ANGLE PROPERLY
    vecSrc += vecForward * 0.0f + vecRight * yOffset + vecUp * -11.0f; //Looks like these are your firing offsets? Azul says 0, 8, -16; -11 works with default fire angle FIXMEFIXME
    const Vector vecVelocity = (vecForward * vel) + (vecUp * 200.0f); //X = 0 and Y = 8 for firing offsets tested and is correct

    DecalPacket pipebombShoot = DecalPacket::StickyShoot(vecSrc, angPlayer, vecVelocity);
    g_pMomentumGhostClient->SendDecalPacket(&pipebombShoot);

    return CMomPipebombProjectile::Create(vecSrc, vecVelocity, pPlayer);
#endif
    return nullptr;
}

void CMomentumPipebombLauncher::AddPipebomb(CMomPipebombProjectile *pBomb)
{
    pBomb->SetLauncher(this);
    PipebombHandle hHandle = pBomb;
    m_Pipebombs.AddToTail(hHandle);

    m_iPipebombCount = m_Pipebombs.Count();
}

//-----------------------------------------------------------------------------
// Purpose: If a Pipebomb has been removed, remove it from our list
//-----------------------------------------------------------------------------
void CMomentumPipebombLauncher::DeathNotice(CBaseEntity *pVictim)
{
    const auto pPipe = dynamic_cast<CMomPipebombProjectile *>(pVictim);
    Assert(pPipe);

    PipebombHandle hHandle = pPipe;
    m_Pipebombs.FindAndRemove(hHandle);

    m_iPipebombCount = m_Pipebombs.Count();
}

//-----------------------------------------------------------------------------
// Purpose: Remove *with* explosions
//-----------------------------------------------------------------------------
int CMomentumPipebombLauncher::DetonateRemotePipebombs()
{
#ifdef CLIENT_DLL
    return DET_STATUS_NONE;
#else
    int detStatus = DET_STATUS_NONE;
    FOR_EACH_VEC_BACK(m_Pipebombs, i)
    {
        CMomPipebombProjectile *pTemp = m_Pipebombs[i];
        if (pTemp)
        {
            // This guy will die soon enough.
            if (pTemp->IsEffectActive(EF_NODRAW) || pTemp->GetFlags() & FL_DISSOLVING)
                continue;

            //if (!pTemp->IsArmed())
            //{
            //    detStatus |= DET_STATUS_FAIL;
            //    continue;
            //}
            if (pTemp->IsArmed())
            {  
                pTemp->Explode(); //======================================================================================================
                detStatus |= DET_STATUS_SUCCESS;
            }
        }
    }

    if (detStatus & DET_STATUS_SUCCESS)
    {
        DecalPacket pipebombDet = DecalPacket::StickyDet();
        g_pMomentumGhostClient->SendDecalPacket(&pipebombDet);
    }

    return detStatus;
#endif
}

float CMomentumPipebombLauncher::GetChargeMaxTime()
{
    return MOM_PIPEBOMB_MAX_CHARGE_TIME;
}