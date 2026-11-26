#include "cbase.h"

#include "weapon_mom_rocketlauncher.h"
#include "mom_player_shared.h"
#include "in_buttons.h"

#include "mom_system_gamemode.h"
#include "momentum/mom_fraggrenade_quad.h"


#ifdef GAME_DLL
#include "momentum/ghost_client.h"
#include "momentum/mom_timer.h"
#endif

#include "tier0/memdbgon.h"

// Minimum time the grenade needs to be cooked for before it can be thrown
#define FRAGQ_THROW_DELAY 0.7f

#define FRAGQ_SOUND_TIMER "FragTimer" //FragTimer, FragBounce, FragExplode all fetch the corresponding conc sound

IMPLEMENT_NETWORKCLASS_ALIASED(MomentumRocketLauncher, DT_MomentumRocketLauncher);

BEGIN_NETWORK_TABLE(CMomentumRocketLauncher, DT_MomentumRocketLauncher)
END_NETWORK_TABLE();

BEGIN_PREDICTION_DATA(CMomentumRocketLauncher)
END_PREDICTION_DATA();

LINK_ENTITY_TO_CLASS(weapon_momentum_rocketlauncher, CMomentumRocketLauncher);
PRECACHE_WEAPON_REGISTER(weapon_momentum_rocketlauncher);

MAKE_TOGGLE_CONVAR(mom_rj_sound_shoot_enable, "1", FCVAR_ARCHIVE | FCVAR_REPLICATED, "Toggles the rocket shooting sound on or off. 0 = OFF, 1 = ON\n");

#ifdef GAME_DLL
static MAKE_TOGGLE_CONVAR_CV(mom_rj_center_fire, "1", FCVAR_ARCHIVE, "If enabled, all rockets will be fired from the center of the screen. 0 = OFF, 1 = ON\n", nullptr,
    [](IConVar *pVar, const char *pNewVal)
    {
        if (g_pMomentumTimer->IsRunning())
        {
            Warning("Cannot change rocket firing mode while in a run! Stop your timer to be able to change it.\n");
            return false;
        }

        return true;
    }
);
#endif

CMomentumRocketLauncher::CMomentumRocketLauncher()
{
    m_flTimeToIdleAfterFire = 0.8f;
    m_flIdleInterval = 20.0f;

    //frag stuff
    m_bPrimed = false;
    m_flThrowTime = 0.0f;
    m_flTimer = 0.0f;
    m_iSecondaryAmmoType = AMMO_TYPE_GRENADE;
    m_bNeedsRepress = false;

}

void CMomentumRocketLauncher::Precache()
{
    BaseClass::Precache();

#ifndef CLIENT_DLL
    UTIL_PrecacheOther("momentum_rocket");
#endif
}

//-----------------------------------------------------------------------------
// Purpose: Return the origin & angles for a projectile fired from the player's gun
//-----------------------------------------------------------------------------
void CMomentumRocketLauncher::GetProjectileFireSetup(CMomentumPlayer *pPlayer, Vector vecOffset, Vector *vecSrc, QAngle *angForward)
{
#ifdef GAME_DLL
    static ConVarRef cl_righthand("cl_righthand");
#else
    extern ConVar_Validated cl_righthand;
    static ConVarRef mom_rj_center_fire("mom_rj_center_fire");
#endif

    if (mom_rj_center_fire.GetBool())
    {
        vecOffset.y = 0.0f;
    }
    else if (!cl_righthand.GetBool())
    {
        vecOffset.y *= -1.0f;
    }

    Vector vecForward, vecRight, vecUp;
    AngleVectors(pPlayer->EyeAngles(), &vecForward, &vecRight, &vecUp);

    Vector vecShootPos = pPlayer->Weapon_ShootPosition();

    // Estimate end point
    Vector endPos = vecShootPos + vecForward * 2000.0f;

    // Trace forward and find what's in front of us, and aim at that
    trace_t tr;

    CTraceFilterSimple filter(pPlayer, COLLISION_GROUP_NONE);
    UTIL_TraceLine(vecShootPos, endPos, MASK_SOLID_BRUSHONLY, &filter, &tr);

    // Offset actual start point
    *vecSrc = vecShootPos + (vecForward * vecOffset.x) + (vecRight * vecOffset.y) + (vecUp * vecOffset.z);

    // Find angles that will get us to our desired end point
    // Only use the trace end if it wasn't too close, which results
    // in visually bizarre forward angles
    if (tr.fraction > 0.1f)
    {
        VectorAngles(tr.endpos - *vecSrc, *angForward);
    }
    else
    {
        VectorAngles(endPos - *vecSrc, *angForward);
    }
}

void CMomentumRocketLauncher::PrimaryAttack()
{
    CMomentumPlayer *pPlayer = GetPlayerOwner();

    if (!pPlayer)
        return;

    //m_flNextPrimaryAttack = m_flNextSecondaryAttack = gpGlobals->curtime + 0.8f;
    m_flNextPrimaryAttack = gpGlobals->curtime + 0.8f; //Don't let firing rockets interrupt throwing concs!

    SetWeaponIdleTime(gpGlobals->curtime + m_flTimeToIdleAfterFire);
    pPlayer->m_iShotsFired++;

    DoFireEffects();

    if (mom_rj_sound_shoot_enable.GetBool())
    {
        WeaponSound(GetWeaponSound("single_shot"));
    }

    SendWeaponAnim(ACT_VM_PRIMARYATTACK);

    pPlayer->SetAnimation(PLAYER_ATTACK1);

#ifdef GAME_DLL
    Vector vForward, vRight, vUp;

    pPlayer->EyeVectors(&vForward, &vRight, &vUp);

    // Offset values from
    // https://github.com/NicknineTheEagle/TF2-Base/blob/master/src/game/shared/tf/tf_weaponbase_gun.cpp#L334
    Vector vecOffset(23.5f, 12.0f, -3.0f);

    if (g_pGameModeSystem->GameModeIs(GAMEMODE_QUAD))
    {
        vecOffset = Vector(16.0f, 8.0f, -8.0f);//Correct TFC values, does not apply to Frag Grenade 
    }

    if ((pPlayer->GetFlags() & FL_DUCKING) && !(g_pGameModeSystem->GameModeIs(GAMEMODE_QUAD)))
    {
        vecOffset.z = 8.0f;
    }
    Vector vecSrc;
    QAngle angForward;
    GetProjectileFireSetup(pPlayer, vecOffset, &vecSrc, &angForward);

    trace_t trace;
    CTraceFilterSimple traceFilter(this, COLLISION_GROUP_NONE);
    UTIL_TraceLine(pPlayer->EyePosition(), vecSrc, MASK_SOLID_BRUSHONLY, &traceFilter, &trace);

    CMomRocket::EmitRocket(trace.endpos, angForward, pPlayer);

    DecalPacket rocket = DecalPacket::Rocket(trace.endpos, angForward);
    g_pMomentumGhostClient->SendDecalPacket(&rocket);
#endif
}

void CMomentumRocketLauncher::SecondaryAttack()
{
    if (!(g_pGameModeSystem->GameModeIs(GAMEMODE_QUAD)))
        return;


    if (m_bPrimed || m_flThrowTime > 0.0f || m_bNeedsRepress)
        return;

    CMomentumPlayer *pPlayer = GetPlayerOwner();

    if (!pPlayer)
        return;

   // if (mom_conc_sound_timer_enable.GetBool())
        WeaponSound(GetWeaponSound(FRAGQ_SOUND_TIMER));

    m_bPrimed = true;
    m_bNeedsRepress = true;

    if (m_flTimer <= 0)
    {
        m_flTimer = gpGlobals->curtime;
    }
}
void CMomentumRocketLauncher::FizzleFrags() 
{
    m_bFizzleRepress = true;
#ifdef GAME_DLL
    const auto pOwner = GetPlayerOwner();
    if (pOwner && pOwner->IsAlive())
    {
        pOwner->DestroyGrenades(); //Fizzle only frags so players are not waiting 3 seconds for them to go away
        StopWeaponSound(GetWeaponSound(FRAGQ_SOUND_TIMER));
    }
#endif
   
}
//=========================================================================
// Everything below here is conc behavior copy and pasted for frags
//=========================================================================

bool CMomentumRocketLauncher::Deploy()
{
    m_bPrimed = false;
    m_flThrowTime = 0.0f;
    m_flTimer = 0.0f;
    m_bNeedsRepress = false;

    return BaseClass::Deploy();
}

bool CMomentumRocketLauncher::Holster(CBaseCombatWeapon *pSwitchingTo)
{
    m_bPrimed = false;
    m_flThrowTime = 0.0f;
    m_flTimer = 0.0f;
    m_bNeedsRepress = false;

    return BaseClass::Holster(pSwitchingTo);
}

void CMomentumRocketLauncher::ItemPostFrame()
{
    CMomentumPlayer *pPlayer = GetPlayerOwner();

    if (!pPlayer)
        return;

    // If they let go of the fire button, they want to throw the grenade.
    if (m_bPrimed && !(pPlayer->m_nButtons & IN_ATTACK2) && m_flNextSecondaryAttack <= gpGlobals->curtime)
    {
        StartGrenadeThrow();
        m_bPrimed = false;
        m_bNeedsRepress = false;

        if (m_flTimer > 0.0f && gpGlobals->curtime - m_flTimer > FRAGQ_THROW_DELAY) // throw conc with remaining fuse timer
        {
            ThrowGrenade(gpGlobals->curtime - m_flTimer);
        }
    }

    if (pPlayer->m_nButtons & IN_GRENADE1) //Is this fine to use for fizzle?
    {
        FizzleFrags();
    }



    if (m_flThrowTime > 0.0f && m_flThrowTime < gpGlobals->curtime) 
    {
        ThrowGrenade(FRAGQ_THROW_DELAY);
    }
    else if (m_flTimer > 0.0f && gpGlobals->curtime - m_flTimer >= FRAGQ_MAX_TIME) // explode in hand if grenade is still held when reaching max timer
    {
        ThrowGrenade(FRAGQ_MAX_TIME);
        m_bPrimed = false;
    }
    else
    {
        if (!(pPlayer->m_nButtons & IN_ATTACK2)) // Require player to release and repress +attack2 before another grenade can be thrown
        {
            m_bNeedsRepress = false;
        }

        BaseClass::ItemPostFrame();
    }
}

void CMomentumRocketLauncher::StartGrenadeThrow()
{
    m_flThrowTime = gpGlobals->curtime + (0.8f - (gpGlobals->curtime - m_flTimer));
}

void CMomentumRocketLauncher::ThrowGrenade(float flTimer)
{
#ifdef GAME_DLL
    CMomentumPlayer *pOwner = GetPlayerOwner();
    if (!pOwner)
        return;

    Vector vecVelocity;
    if (flTimer > 0.0f)
    {
        // TFC style throw setup, ever so slightly different than FF's implementation
        const QAngle angPlayer = pOwner->EyeAngles();
        Vector vecForward, vecRight, vecUp;
        AngleVectors(angPlayer, &vecForward, &vecRight, &vecUp);
        Vector vecSrc = pOwner->Weapon_ShootPosition(); // AbsOrigin + View Offset
        vecSrc += vecForward + vecRight + vecUp;
        vecVelocity = (vecForward * 600.0f) + (vecUp * 200.0f);
    }
    else
    {
        vecVelocity.Init();
    }

    const auto &vecSrc = pOwner->WorldSpaceCenter() + Vector(0.0f, 0.0f, 0.0f); // Thrown from the waist

    // Online uses angles, but we're packing 3 floats so whatever
    QAngle vecThrowOnline(vecVelocity.x, vecVelocity.y, vecVelocity.z);
    DecalPacket packet = DecalPacket::ConcThrow(vecSrc, vecThrowOnline, flTimer);
    g_pMomentumGhostClient->SendDecalPacket(&packet);

    CMomFragQProjectile::Create(flTimer, vecSrc, vecVelocity, pOwner);
#endif

    m_flThrowTime = 0.0f;
    m_flTimer = 0.0f;

    m_flNextSecondaryAttack = gpGlobals->curtime + 0.1f;
}