#include "cbase.h"

#include "mom_rocket.h"

#include "mom_shareddefs.h"
#include "weapon/weapon_def.h"

#ifndef CLIENT_DLL
#include "momentum/fx_mom_shared.h"
#include "momentum/mom_triggers.h"
#endif

#include "mom_system_gamemode.h"
#include "tier0/memdbgon.h"

#define MOM_ROCKET_SPEED 1100.0f
#define MOM_ROCKET_SPEED_TFC 900.0f //needs to be verified

IMPLEMENT_NETWORKCLASS_ALIASED(MomRocket, DT_MomRocket);

BEGIN_NETWORK_TABLE(CMomRocket, DT_MomRocket)
END_NETWORK_TABLE();

LINK_ENTITY_TO_CLASS(momentum_rocket, CMomRocket);
PRECACHE_WEAPON_REGISTER(momentum_rocket);

#ifdef GAME_DLL
static MAKE_TOGGLE_CONVAR(mom_rj_sound_trail_enable, "1", FCVAR_ARCHIVE, "Toggles the rocket trail sound. 0 = OFF, 1 = ON\n");
static MAKE_TOGGLE_CONVAR(mom_rj_sound_fizzle_enable, "1", FCVAR_ARCHIVE | FCVAR_REPLICATED, "Toggles the rocket fizzle sound. 0 = OFF, 1 = ON\n");
static MAKE_TOGGLE_CONVAR(mom_rj_decals_enable, "1", FCVAR_ARCHIVE, "Toggles creating decals on rocket explosion. 0 = OFF, 1 = ON\n");
#else
static MAKE_TOGGLE_CONVAR(mom_rj_particle_trail_enable, "1", FCVAR_ARCHIVE, "Toggles the rocket trail particle. 0 = OFF, 1 = ON\n");
static MAKE_CONVAR(mom_rj_rocket_drawdelay, "0.2", FCVAR_ARCHIVE, "Determines how long it takes for rockets to start being drawn after spawning.\n", 0, 1);
#endif

void CMomRocket::Spawn()
{
    BaseClass::Spawn();

#ifdef GAME_DLL
    SetModel(g_pWeaponDef->GetWeaponModel(WEAPON_ROCKETLAUNCHER, "rocket"));

    SetMoveType(MOVETYPE_FLY, MOVECOLLIDE_FLY_CUSTOM);
    AddEFlags(EFL_NO_WATER_VELOCITY_CHANGE);
    AddEffects(EF_BONEMERGE);
    SetSize(Vector(0, 0, 0), Vector(0, 0, 0));

    SetGravity(0.0f);

    SetTouch(&CMomRocket::RocketTouch);
    SetNextThink(gpGlobals->curtime);

    SpawnRocketSurprise();
#endif
}

#ifdef CLIENT_DLL

float CMomRocket::GetDrawDelayTime()
{
    return mom_rj_rocket_drawdelay.GetFloat();
}

void CMomRocket::CreateTrailParticles()
{
    if (!mom_rj_particle_trail_enable.GetBool())
        return;

    ParticleProp()->Create(g_pWeaponDef->GetWeaponParticle(WEAPON_ROCKETLAUNCHER, "RocketTrail"), PATTACH_POINT_FOLLOW, "trail");
}

#else

void CMomRocket::StopTrailSound()
{
    StopSound(g_pWeaponDef->GetWeaponSound(WEAPON_ROCKETLAUNCHER, "RocketTrail"));
}

void CMomRocket::SpawnRocketSurprise()
{
    if (random->RandomInt(0, 10000) != 234 /*official number picked by kurt*/)
        return;

    const auto pModelEnt = CreateNoSpawn("prop_dynamic", GetAbsOrigin(), GetAbsAngles(), this);
    if (pModelEnt)
    {
        pModelEnt->SetModel(g_pWeaponDef->GetWeaponModel(WEAPON_ROCKETLAUNCHER, "surprise"));
        pModelEnt->AddEffects(EF_NOSHADOW);
        DispatchSpawn(pModelEnt);
        pModelEnt->FollowEntity(this);
    }
}

float CMomRocket::GetDamageAmount()
{
    switch (g_pGameModeSystem->GetGameMode()->GetType())
    {
        case (GAMEMODE_RJ):
        {
            return 90.0f;
        }
        case (GAMEMODE_DEFRAG):
        {
            return 50.0f;
        }
        case (GAMEMODE_QUAD):
        {
            return 102.0f; //TFC varies from 92-112
        }                  
        default:           
        {
            return 90.0f;
        }
    }
}

void CMomRocket::Destroy()
{
    StopTrailSound();

    BaseClass::Destroy();
}

void CMomRocket::PlayFizzleSound()
{
    if (mom_rj_sound_fizzle_enable.GetBool())
    {
        EmitSound(g_pWeaponDef->GetWeaponSound(WEAPON_ROCKETLAUNCHER, "RocketFizzle"));
    }
}

void CMomRocket::Explode(trace_t *pTrace, CBaseEntity *pOther)
{
    if (CNoGrenadesZone::IsInsideNoGrenadesZone(this))
    {
        Fizzle();
        return;
    }

    // Make invisible
    SetModelName(NULL_STRING);
    SetSolid(SOLID_NONE);
    m_takedamage = DAMAGE_NO;

    // Pull out a bit
    if (!CloseEnough(pTrace->fraction, 1.0f))
    {
        SetAbsOrigin(pTrace->endpos + (pTrace->plane.normal * 1.0f)); //Technically wrong to pull out 1 unit here before we do it again in Knockback function
    }                                                                 //I'm sure you'll fix this for me natan :D

    const auto vecOrigin = GetAbsOrigin();

    // Effect
    CPVSFilter filter(vecOrigin);
    TE_TFExplosion(filter, vecOrigin, pTrace->plane.normal, WEAPON_ROCKETLAUNCHER);

    // Damage
    const CTakeDamageInfo info(this, GetOwnerEntity(), vec3_origin, vecOrigin, GetDamage(), GetDamageType());

    if (!g_pGameModeSystem->GameModeIs(GAMEMODE_QUAD))
    {
        RadiusDamage(info, vecOrigin, MOM_EXPLOSIVE_RADIUS, CLASS_NONE, nullptr);
    }
    else if (g_pGameModeSystem->GameModeIs(GAMEMODE_QUAD))
    {
        TFCKnockbackFromDamage(info, GetDamageAmount(), GetTFCRocketRadius(), pTrace, 0); // info, damage, radius, trace
    }
    StopTrailSound();

    if (mom_rj_decals_enable.GetBool() && pOther && !pOther->IsPlayer())
    {
        UTIL_DecalTrace(pTrace, "RocketScorch");
    }

    UTIL_Remove(this);
}

void CMomRocket::RocketTouch(CBaseEntity *pOther)
{
    Assert(pOther);

    // Don't touch triggers
    if (pOther->IsSolidFlagSet(FSOLID_TRIGGER | FSOLID_VOLUME_CONTENTS))
        return;

    // Handle hitting skybox (disappear).
    const trace_t *pTrace = &GetTouchTrace();
    if (pTrace->surface.flags & SURF_SKY)
    {
        StopTrailSound();

        UTIL_Remove(this);
        return;
    }

    // Explode
    trace_t trace;
    memcpy(&trace, pTrace, sizeof(trace_t));
    Explode(&trace, pOther);
}

CMomRocket *CMomRocket::EmitRocket(const Vector &vecOrigin, const QAngle &vecAngles, CBaseEntity *pOwner)
{
    const auto pRocket = dynamic_cast<CMomRocket *>(CreateNoSpawn("momentum_rocket", vecOrigin, vecAngles, pOwner));
    if (!pRocket)
        return nullptr;

    DispatchSpawn(pRocket);

    Vector vecForward;
    AngleVectors(vecAngles, &vecForward);

    Vector velocity = vecForward * MOM_ROCKET_SPEED;
    if (g_pGameModeSystem->GameModeIs(GAMEMODE_QUAD))
    {
        velocity = vecForward * MOM_ROCKET_SPEED_TFC;
    }

    QAngle angles;
    VectorAngles(velocity, angles);

    pRocket->InitExplosive(pOwner, velocity, angles);

    if (mom_rj_sound_trail_enable.GetBool())
    {
        pRocket->EmitSound(g_pWeaponDef->GetWeaponSound(WEAPON_ROCKETLAUNCHER, "RocketTrail"));
    }

    return pRocket;
}
void CMomRocket::TFCKnockbackFromDamage(const CTakeDamageInfo &info, float flBaseDamage, float flRadius, trace_t *pTrace, bool bIsHHFrag)
{
        CBaseEntity *pAttacker = info.GetAttacker();   // player
        //CBaseEntity *pInflictor = info.GetInflictor(); // explosive

        unsigned int MASK_RADIUS_DAMAGE = MASK_SHOT & (~CONTENTS_HITBOX); 

        Vector vecInflictor = info.GetInflictor()->WorldSpaceCenter() + Vector(0.0f, 0.0f, 1.0f); //TFC gives all explosions Z + 1.0 in addition to the 32 unit pull out
        Vector vecAttacker = info.GetAttacker()->WorldSpaceCenter();


        // Frag HH standing still on the ground sends you straight up at 2000 u/s. Walking while on the ground gives you
        // no height, only horizontal speed.
        // TFC also allowed this mid-air if your speed was 0, 0, 0 u/s, but I don't think we want the stalling for extra
        // reloads that this would enable. To achieve this then, we need to shift the origin down while standing still on
        // the ground, and also account for the HL1 global z + 1.0.
        if (bIsHHFrag == 1)
        {
            if (info.GetAttacker()->GetAbsVelocity() == vec3_origin && info.GetAttacker()->GetFlags() & FL_ONGROUND)
            {
                vecInflictor = vecInflictor - Vector(0.0f, 0.0f, 2.0f);
            }
            else
            {
                vecInflictor = vecInflictor - Vector(0.0f, 0.0f, 1.0f);
            }
        }


        //At some point we thought things were based on eye level for whatever reason. Does not seem to actually be needed anywhere.
        //Leaving this here for now in case people find some inaccuracies and maybe it is actually needed somewhere. Prob just delete though
        //Vector vecAttacker = info.GetAttacker()->WorldSpaceCenter() + Vector(0.0f, 0.0f, 22.4f); // TFC Standing view offset => {0, 0, 28} * RANDOM_FLOAT( 0.5, 1.1 )
        //if (info.GetAttacker()->GetFlags() & FL_DUCKING)
        //{
        //    vecAttacker = vecAttacker - Vector(0.0f, 0.0f, 9.6f); // TFC Crouched view offset => {0, 0, 12} * RANDOM_FLOAT( 0.5, 1.1 )
        //}

        Vector vecDirection = vecAttacker - info.GetInflictor()->WorldSpaceCenter();
        VectorNormalize(vecDirection); //vecDir is normalized vector from Damage Source Center() to this->origin

        //Going to need to do this elsewhere, some calculations like vecDirection do not want the offset while others do. Handled in Explode()
        if (!CloseEnough(pTrace->fraction, 1.0f)) 
        {
            vecInflictor += (pTrace->plane.normal * 32.0f); //TFC pulls out 32 unit
        }

        trace_t tr;

        UTIL_TraceLine(vecInflictor, vecAttacker, MASK_RADIUS_DAMAGE, info.GetInflictor(), COLLISION_GROUP_PROJECTILE, &tr);
        {
            if (tr.fraction != 1.0) //Make sure the explosive isn't behind a wall
            {
                return;
            }
            trace_t playerTrace;
            Ray_t ray;
            float smallestFraction = tr.fraction;
            const float maxRange = 450.0f; // Large because Frag's radius is huge

            ray.Init(vecInflictor, vecAttacker);

            enginetrace->ClipRayToEntity(ray, MASK_RADIUS_DAMAGE, pAttacker, &playerTrace); //Shorten trace to stop at the player's bounding box

            if (playerTrace.fraction < smallestFraction)
            {
                tr = playerTrace;
            }
        }

        float flDistanceToEntity = (tr.endpos - vecInflictor).Length(); // Trace endpoint should be where the trace hits the player's hitbox

        Warning("flDistanceToEntity = %6.3f \n", flDistanceToEntity);

        if (flDistanceToEntity < 0) // Sanity check
        {
            flDistanceToEntity = 0.0f;
        }

        //Simulating the area where TFC considers explosions to be sufficiently close such that 0 damage fall off is applied.
        #define ZBoundNoFalloff 36.0f 
        #define XYBoundNoFalloff 18.0f 

        if ((abs(vecInflictor.x - vecAttacker.x) <= XYBoundNoFalloff) && // TODO, remove this and 0 out the flDistance directly, need to move this thing
            (abs(vecInflictor.y - vecAttacker.y) <= XYBoundNoFalloff) &&
            (abs(vecInflictor.z - vecAttacker.z) <= ZBoundNoFalloff))
        {
            flDistanceToEntity = 0.0f;
        }

        //Warning("flDistanceToEntity Checked = %6.3f \n", flDistanceToEntity);

        float flReducedDmgVal = (flBaseDamage - 0.5 * (flDistanceToEntity));
                                                             
        if (flReducedDmgVal < 0 || (flDistanceToEntity > flRadius)) //Feel free to give things a "proper" radius as this is a bit silly, does work though
        {
            flReducedDmgVal = 0;
        }

        Warning("flReducedDmgVal = %6.3f \n", flReducedDmgVal);

        if (flReducedDmgVal > flBaseDamage) //shouldn't actually need this
        {
            flReducedDmgVal = flBaseDamage;
        }

        // Formula for how TFC determines knockback from quad damage. Remove the 4 if you ever want regular TFC knockback.
        Vector FinalVelocity = pAttacker->GetAbsVelocity() + 8 * floor(4 * 0.9 * 0.75 * flReducedDmgVal) * vecDirection;

        pAttacker->SetAbsVelocity(FinalVelocity); //Only thing that should affect player speed for modes using this function
}
#endif