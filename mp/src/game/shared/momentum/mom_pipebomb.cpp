#include "cbase.h"

#include "mom_pipebomb.h"

#include "weapon/weapon_def.h"

#ifdef GAME_DLL
#include "momentum/mom_player.h"
#include "momentum/mom_triggers.h"
#include "fx_mom_shared.h"
#else
#include "functionproxy.h"
#include "c_te_effect_dispatch.h"
#include "clienteffectprecachesystem.h"
#include "hud_concgrenade.h"
#include "mom_shareddefs.h"
#endif

#include "tier0/memdbgon.h"

#define PIPEBOMB_LATERAL_POWER 2.74f
#define PIPEBOMB_VERTICAL_POWER 4.10f

#define PIPEBOMB_WATER_SINK_RATE 64.0f
#define PIPEBOMB_WATER_VEL_DEC 0.5f
#define PIPEBOMB_WATER_REDUCE_THINK 0.2f

#define MOM_PIPEBOMB_ARMTIME 0.6f //equal to attack delay too, ignoring tfc's extra 0.01 delay from frametime math

static MAKE_TOGGLE_CONVAR(mom_pipebomb_debug_show_radius, "0", FCVAR_REPLICATED, "Show pipe explosion radius (for debugging).\n");

static MAKE_TOGGLE_CONVAR(mom_pipebomb_particle_trail_enable, "1", FCVAR_ARCHIVE | FCVAR_REPLICATED, "Toggle whether the pipe grenade has a trail particle or not. 0 = OFF, 1 = ON\n");

static MAKE_TOGGLE_CONVAR(mom_pipebomb_sound_bounce_enable, "1", FCVAR_ARCHIVE | FCVAR_REPLICATED, "Toggle whether the pipe makes a sound when it bounces. 0 = OFF, 1 = ON\n");
static MAKE_TOGGLE_CONVAR(mom_pipebomb_sound_fizzle_enable, "1", FCVAR_ARCHIVE | FCVAR_REPLICATED, "Toggle whether the pipe makes a sound when it fizzles. 0 = OFF, 1 = ON\n");

#ifdef GAME_DLL
BEGIN_DATADESC(CMomPipebombProjectile)
    DEFINE_THINKFUNC(GrenadeThink),
END_DATADESC()
#endif

IMPLEMENT_NETWORKCLASS_ALIASED(MomPipebombProjectile, DT_MomPipebombProjectile)

BEGIN_NETWORK_TABLE(CMomPipebombProjectile, DT_MomPipebombProjectile)
#ifdef CLIENT_DLL
    //RecvPropFloat(RECVINFO(m_flDetonateTime)),
#else
    //SendPropFloat(SENDINFO(m_flDetonateTime)),
#endif
END_NETWORK_TABLE()

LINK_ENTITY_TO_CLASS(momentum_pipebomb, CMomPipebombProjectile)
PRECACHE_WEAPON_REGISTER(momentum_pipebomb);

void CMomPipebombProjectile::Spawn()
    {
    BaseClass::Spawn();
#ifdef CLIENT_DLL
    m_flNextBounceSoundTime = gpGlobals->curtime;

   // m_pEntPanel = new CHudConcEntPanel();
    //m_pEntPanel->Init(this);

    SetNextClientThink(gpGlobals->curtime);
#else
    SetModel(g_pWeaponDef->GetWeaponModel(WEAPON_PIPEBOMBLAUNCHER, "world"));
    SetSize(Vector(-4.051f, -3.714f, -4.333f), Vector(3.822f, 3.962f, 3.02f));
    SetMoveType(MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_CUSTOM); //(MoveType, MoveCollide) FLYGRAVITY is predefined, fly_custom is made up junk, all defined in const.h
   
    // The important thing ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

    // Rotate from the go
    SetLocalAngularVelocity(RandomAngle(-400, 400));

    SetGravity(GetGrenadeGravity());
    SetElasticity(GetGrenadeElasticity());
    SetFriction(GetGrenadeFriction());
    m_flCreationTime = gpGlobals->curtime;

    m_bHitwater = false;

    SetThink(&CMomPipebombProjectile::GrenadeThink);
    SetNextThink(gpGlobals->curtime);
#endif
}

CMomPipebombProjectile::~CMomPipebombProjectile()
{
#ifdef CLIENT_DLL
    if (m_pEntPanel)
        m_pEntPanel->DeletePanel();

    m_pEntPanel = nullptr;
#endif
}

void CMomPipebombProjectile::Precache()
{
    BaseClass::Precache();
}

void CMomPipebombProjectile::BounceSound()
{
    if (!mom_pipebomb_sound_bounce_enable.GetBool())
        return;

    if (gpGlobals->curtime > m_flNextBounceSoundTime && GetAbsVelocity().LengthSqr() > 1)
    {
        EmitSound(g_pWeaponDef->GetWeaponSound(WEAPON_CONCGRENADE, "bounce"));

        m_flNextBounceSoundTime = gpGlobals->curtime + 0.1f;
    }
}

#ifdef CLIENT_DLL

class CPipebombDetonationProgressProxy : public CResultProxy
{
public:
    void OnBind(void *pC_BaseEntity) override
    {
        Assert(m_pResult);

        if (!pC_BaseEntity)
            return;

        const auto pEntity = BindArgToEntity(pC_BaseEntity);
        if (!pEntity)
            return;

        m_pResult->SetFloatValue(clamp((gpGlobals->curtime - pEntity->m_flSpawnTime) / PIPEBOMB_MAX_TIME, 0.0f, 1.0f));
    }
};

EXPOSE_INTERFACE(CPipebombDetonationProgressProxy, IMaterialProxy, "PipebombDetProg" IMATERIAL_PROXY_INTERFACE_VERSION);

void CMomPipebombProjectile::CreateTrailParticles()
{
    if (!mom_pipebomb_particle_trail_enable.GetBool())
        return;

    ParticleProp()->Create(g_pWeaponDef->GetWeaponParticle(WEAPON_CONCGRENADE, "Trail"), PATTACH_ABSORIGIN_FOLLOW);
}

void CMomPipebombProjectile::ClientThink()
{
    if (!IsInWorld())
    {
        return;
    }

    if (GetGroundEntity() && (GetAbsVelocity() == vec3_origin))
    {
        if (GetGroundEntity()->GetMoveType() != MOVETYPE_PUSH)
            SetMoveType(MOVETYPE_NONE);
    }

    BaseClass::ClientThink();
    SetNextClientThink(gpGlobals->curtime);
}

#else

CMomPipebombProjectile* CMomPipebombProjectile::Create(const Vector &position, const Vector &velocity, CBaseEntity *pOwner)
{
    const auto pPipebomb = dynamic_cast<CMomPipebombProjectile *>(CreateNoSpawn("momentum_pipebomb", position, vec3_angle, pOwner));

    if (pPipebomb)
    {
        DispatchSpawn(pPipebomb);
        pPipebomb->InitExplosive(pOwner, velocity, vec3_angle);
    }

    return pPipebomb;
}

void CMomPipebombProjectile::PlayFizzleSound()
{
    if (mom_pipebomb_sound_fizzle_enable.GetBool())
    {
        EmitSound(g_pWeaponDef->GetWeaponSound(WEAPON_CONCGRENADE, "fizzle"));
    }
}

void CMomPipebombProjectile::Destroy()
{
    BaseClass::Destroy();

    SetModelName(NULL_STRING);
    AddSolidFlags(FSOLID_NOT_SOLID);
    SetAbsVelocity(vec3_origin);
}

void CMomPipebombProjectile::Explode()
{
    // Prevent practice mode or ghost pipebombss from affecting us
    //if (GetDamage() > 0.0f)
    //    AffectEntitiesInRadius();

    const auto& vecOrigin = GetAbsOrigin();

    const Vector vecSpot = vecOrigin + Vector(0, 0, 8);
    trace_t tr;
    UTIL_TraceLine(vecSpot, vecSpot + Vector(0, 0, -32), MASK_SHOT_HULL, this, COLLISION_GROUP_NONE, &tr);

    // Pull out a bit
    if (!CloseEnough(tr.fraction, 1.0f))
    {
        SetAbsOrigin(tr.endpos + (tr.plane.normal * 1.0f));
    }

    CPVSFilter filter(vecOrigin);
    TE_TFExplosion(filter, vecOrigin, tr.plane.normal, WEAPON_CONCGRENADE, m_bIsHandheld);

    // Knockback from damage simulation
    float flRadius = 121.0f; //154 - 32 kind of
    const CTakeDamageInfo info(this, GetOwnerEntity(), vec3_origin, vecOrigin, GetDamage(), GetDamageType());
    TFCKnockbackFromDamage(info, 120.0f, flRadius, &tr, 0);

    if (mom_pipebomb_debug_show_radius.GetBool())
    {
        DrawRadius();
    }

    Destroy();
}

void CMomPipebombProjectile::AffectEntitiesInRadius()
{
    CBaseEntity *pEntity;

    for (CEntitySphereQuery sphere(GetAbsOrigin(), GetGrenadeRadius()); (pEntity = sphere.GetCurrentEntity()) != nullptr; sphere.NextEntity())
    {
        if (!pEntity || !pEntity->IsPlayer() || !pEntity->IsAlive())
            continue;

        // Make handheld pipebombs not push other players
        if (pEntity != GetOwnerEntity() && m_bIsHandheld)
            continue;

        Vector vecDistance = pEntity->WorldSpaceCenter() - GetAbsOrigin();
        float flDistance = vecDistance.Length();
        Vector vecResult;

        // TFC considers a distance < 16units to be a handheld
        // However in FF sometimes the distance can be more with a handheld
        // But we don't want to lose the trait of a handheld-like jump with a drop pipebomb so an extra flag here helps out.
        // Remember that m_bIsHandheld only affects the grenade owner

        if ((pEntity == GetOwnerEntity() && m_bIsHandheld) || flDistance < 16.0f)
        {
            // These values are close (~within 0.01) of TFC
            float flLateralPower = PIPEBOMB_LATERAL_POWER;
            float flVerticalPower = PIPEBOMB_VERTICAL_POWER;

            Vector vecVelocity = pEntity->GetAbsVelocity();
            float flHorizontalSpeed = vecVelocity.Length2D();

            vecResult = Vector(vecVelocity.x * flLateralPower, vecVelocity.y * flLateralPower, vecVelocity.z * flVerticalPower);
            DevMsg("[Handheld pipebomb] not on the ground or too close (%f)\n", flHorizontalSpeed);

            DevMsg(2, "[Handheld pipebomb] flDistance = %f\n", flDistance);
        }
        else
        {
            float verticalDistance = vecDistance.z;
            vecDistance.z = 0;
            float horizontalDistance = vecDistance.Length();

            // Normalize the lateral direction of this
            vecDistance /= horizontalDistance;

            // This is the equation I've calculated for drop pipebombs
            // It's accurate to about ~0.001 of TFC so pretty sure this is the
            // damn thing they use.
            vecDistance *= horizontalDistance * (8.4f - 0.015f * flDistance);
            vecDistance.z = verticalDistance * (12.6f - 0.0225f * flDistance);

            vecResult = vecDistance;
        }

        pEntity->SetAbsVelocity(vecResult);

        IGameEvent *pEvent = gameeventmanager->CreateEvent("player_explosive_hit");
        if (pEvent)
        {
            pEvent->SetFloat("speed", vecResult.Length());
            gameeventmanager->FireEvent(pEvent);
        }
    }
}

//-----------------------------------------------------------------------------
// Purpose: Resolve MOVECOLLIDE_FLY_CUSTOM like GoldSrc
//-----------------------------------------------------------------------------
void CMomPipebombProjectile::ResolveFlyCollisionCustom(trace_t &trace, Vector &vecVelocity) //this is fed the Vector "move" calculated in PhysicsAddGravityMove
{
    // Assume all surfaces have the same elasticity
    //float flSurfaceElasticity = 1.0; not needed now?
    
    //float backoff = 1.0f + GetElasticity(); - 
    float backoff = 2.0f - GetElasticity(); // Elasticity corresponds to "friction" in HL1, Friction = 0.8 for HL1 frag grenade

    Vector vecAbsVelocity;

    PhysicsClipVelocity(GetAbsVelocity(), trace.plane.normal, vecAbsVelocity, backoff); //Identical to HL1 assuming GetAbsVelocity() and vecAbsVelocity are correct

    if ((trace.plane.normal[2] > 0.7f) && (vecAbsVelocity.z < 8.0f)) // Mimic HL1's PM_CatagorizePosition behavior HL1 checked for > 180 u/s but we're doing the opposite
    {                                                                 // After throwing 1000 pipebombs on _void, looks like it's exactly 49.0f 50 is too high and 48 breaks flat ground
        vecAbsVelocity *= GetFriction();                              // 48.0 is the cutoff where pipebombs start sliding too far on flat ground   
    }                                                                // Azul says pipebomb throw speed = 632, with this number the vertical speed check needs to be a lot lower
                                                                     // or otherwise friction needs to be lower. 10ish feels good?
    // Get the total velocity (player + conveyors, etc.)
    VectorAdd(vecAbsVelocity, GetBaseVelocity(), vecVelocity); //C = A + B



    // stop if on ground
    if (trace.plane.normal[2] > 0.7f) //Maybe give this the vertical speed check too?
    {
        float speed;

        //if (pmove->velocity[2] < pmove->movevars->gravity * pmove->frametime)
        //{
        //    // we're rolling on the ground, add static friction.
        //    pmove->onground = trace.ent;
        //    pmove->velocity[2] = 0;
        //}

        speed = DotProduct(vecVelocity, vecVelocity); // this gives huge numbers, need to be moving at like 10 u/s to satisfy below if condition

        if (speed < (30 * 30)) //&& !(GetFlags() & FL_BASEVELOCITY))
        {
            SetGroundEntity(trace.m_pEnt);
            SetAbsVelocity(vec3_origin); //Final check to stop pipebombs slowly rolling on ground and never stopping, not responsible for being stuck in a push_trigger 
            SetLocalAngularVelocity(vec3_angle);
        }
        else
        {
            SetAbsVelocity(vecVelocity); // Some HL1 check for PM_PushEntity here but might not matter
        }
    }
    else
    {
        SetAbsVelocity(vecVelocity); // Not how HL1 does it but fine?
    }
    BounceSound();
    //SetAbsVelocity(vec3_origin);
}

// Override CBaseEntity::IsInWorld to ignore speed
bool CMomPipebombProjectile::IsInWorld() const
{
    if (!edict())
        return true;

    if (GetAbsOrigin().x >= MAX_COORD_INTEGER)
        return false;
    if (GetAbsOrigin().y >= MAX_COORD_INTEGER)
        return false;
    if (GetAbsOrigin().z >= MAX_COORD_INTEGER)
        return false;
    if (GetAbsOrigin().x <= MIN_COORD_INTEGER)
        return false;
    if (GetAbsOrigin().y <= MIN_COORD_INTEGER)
        return false;
    if (GetAbsOrigin().z <= MIN_COORD_INTEGER)
        return false;

    return true;
}

void CMomPipebombProjectile::DrawRadius()
{
    const float flRadius = GetGrenadeRadius();
    Vector pos = GetAbsOrigin();
    int r = 255;
    int g = 255, b = 255;
    float flLifetime = 10.0f;
    bool bDepthTest = true;

    Vector edge, lastEdge;
    NDebugOverlay::Line(pos, pos + Vector(0, 0, 50), r, g, b, !bDepthTest, flLifetime);

    lastEdge = Vector(flRadius + pos.x, pos.y, pos.z);
    float angle;
    for (angle = 0.0f; angle <= 360.0f; angle += 22.5f)
    {
        edge.x = flRadius * cosf(DEG2RAD(angle)) + pos.x;
        edge.y = pos.y;
        edge.z = flRadius * sinf(DEG2RAD(angle)) + pos.z;

        NDebugOverlay::Line(edge, lastEdge, r, g, b, !bDepthTest, flLifetime);

        lastEdge = edge;
    }

    lastEdge = Vector(pos.x, flRadius + pos.y, pos.z);
    for (angle = 0.0f; angle <= 360.0f; angle += 22.5f)
    {
        edge.x = pos.x;
        edge.y = flRadius * cosf(DEG2RAD(angle)) + pos.y;
        edge.z = flRadius * sinf(DEG2RAD(angle)) + pos.z;

        NDebugOverlay::Line(edge, lastEdge, r, g, b, !bDepthTest, flLifetime);

        lastEdge = edge;
    }

    lastEdge = Vector(pos.x, flRadius + pos.y, pos.z);
    for (angle = 0.0f; angle <= 360.0f; angle += 22.5f)
    {
        edge.x = flRadius * cosf(DEG2RAD(angle)) + pos.x;
        edge.y = flRadius * sinf(DEG2RAD(angle)) + pos.y;
        edge.z = pos.z;

        NDebugOverlay::Line(edge, lastEdge, r, g, b, !bDepthTest, flLifetime);

        lastEdge = edge;
    }
}

void CMomPipebombProjectile::GrenadeThink()
{
    if (!IsInWorld())
    {
        Fizzle();
        return;
    }

    bool tempthing = 0;
    if (tempthing)
    {     
        Explode();  
        return;
    }

    if (GetGroundEntity() && (GetAbsVelocity() == vec3_origin))
    {
        if (GetGroundEntity()->GetMoveType() != MOVETYPE_PUSH)
            SetMoveType(MOVETYPE_NONE);
    }

    SetNextThink(gpGlobals->curtime);
    WaterCheck();
}

void CMomPipebombProjectile::WaterCheck()
{
    if (GetWaterLevel() == 0)
        return;

    if (!m_bHitwater)
    {
        SetAbsVelocity(GetAbsVelocity() * PIPEBOMB_WATER_VEL_DEC);
        m_bHitwater = true;

        m_flHitwaterTimer = gpGlobals->curtime;
    }

    if ((m_flHitwaterTimer + PIPEBOMB_WATER_REDUCE_THINK) < gpGlobals->curtime)
    {
        SetAbsVelocity(GetAbsVelocity() * PIPEBOMB_WATER_VEL_DEC);
        m_flHitwaterTimer = gpGlobals->curtime;
    }
}

bool CMomPipebombProjectile::IsArmed() const
{
#ifdef CLIENT_DLL
    Warning("SpawnTime Time = %6.3f \n", m_flSpawnTime);
    return (gpGlobals->curtime - m_flSpawnTime) >= MOM_PIPEBOMB_ARMTIME;
#else
    Warning("Creation Time = %6.3f \n", m_flCreationTime);
    return (gpGlobals->curtime - m_flCreationTime) >= MOM_PIPEBOMB_ARMTIME;
#endif
}

void CMomPipebombProjectile::TFCKnockbackFromDamage(const CTakeDamageInfo &info, float flBaseDamage, float flRadius, trace_t *pTrace, bool bIsHHFrag)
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

        if ((abs(vecInflictor.x - vecAttacker.x) <= XYBoundNoFalloff) && // can move this and clean up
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
