#include "cbase.h"

#include "mom_fraggrenade_quad.h"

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

//#define FRAGQ_LATERAL_POWER 2.74f whacky FF reverse engineered conc numbers
//#define FRAGQ_VERTICAL_POWER 4.10f

#define FRAGQ_LATERAL_POWER 50.0f //this is really lazy, need something better
#define FRAGQ_VERTICAL_POWER 50.0f

#define FRAGQ_WATER_SINK_RATE 64.0f
#define FRAGQ_WATER_VEL_DEC 0.5f
#define FRAGQ_WATER_REDUCE_THINK 0.2f

static MAKE_TOGGLE_CONVAR(mom_fragq_debug_show_radius, "0", FCVAR_REPLICATED, "Show conc explosion radius (for debugging).\n");

static MAKE_TOGGLE_CONVAR(mom_fragq_particle_trail_enable, "1", FCVAR_ARCHIVE | FCVAR_REPLICATED, "Toggle whether the conc grenade has a trail particle or not. 0 = OFF, 1 = ON\n");

static MAKE_TOGGLE_CONVAR(mom_fragq_sound_bounce_enable, "1", FCVAR_ARCHIVE | FCVAR_REPLICATED, "Toggle whether the conc makes a sound when it bounces. 0 = OFF, 1 = ON\n");
static MAKE_TOGGLE_CONVAR(mom_fragq_sound_fizzle_enable, "1", FCVAR_ARCHIVE | FCVAR_REPLICATED, "Toggle whether the conc makes a sound when it fizzles. 0 = OFF, 1 = ON\n");

#ifdef GAME_DLL
BEGIN_DATADESC(CMomFragQProjectile)
    DEFINE_THINKFUNC(GrenadeThink),
END_DATADESC()
#endif

IMPLEMENT_NETWORKCLASS_ALIASED(MomFragQProjectile, DT_MomFragQProjectile)

BEGIN_NETWORK_TABLE(CMomFragQProjectile, DT_MomFragQProjectile)
#ifdef CLIENT_DLL
    RecvPropFloat(RECVINFO(m_flDetonateTime)),
#else
    SendPropFloat(SENDINFO(m_flDetonateTime)),
#endif
END_NETWORK_TABLE()

LINK_ENTITY_TO_CLASS(momentum_fraggrenade_quad, CMomFragQProjectile)
PRECACHE_WEAPON_REGISTER(momentum_fraggrenade_quad);

void CMomFragQProjectile::Spawn()
{
    BaseClass::Spawn();
#ifdef CLIENT_DLL
    m_flNextBounceSoundTime = gpGlobals->curtime;

    //m_pEntPanel = new CHudConcEntPanel();
   // m_pEntPanel->Init(this);

    SetNextClientThink(gpGlobals->curtime);
#else
    SetModel(g_pWeaponDef->GetWeaponModel(WEAPON_CONCGRENADE, "world"));
    //SetSize(Vector(-4.051f, -3.714f, -4.333f), Vector(3.822f, 3.962f, 3.02f));
    SetSize(Vector(-1.01f, -1.01f, -1.01f), Vector(1.01f, 1.01f, 1.01f));
    SetMoveType(MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_CUSTOM); 

    // Rotate from the go
    SetLocalAngularVelocity(RandomAngle(-400, 400));

    SetGravity(GetGrenadeGravity());
    SetElasticity(GetGrenadeElasticity());
    SetFriction(GetGrenadeFriction());

    //m_vecLastOrigin = GetAbsOrigin();

    m_bHitwater = false;

    SetThink(&CMomFragQProjectile::GrenadeThink);
    SetNextThink(gpGlobals->curtime);
#endif
}

CMomFragQProjectile::~CMomFragQProjectile() //fix the hud stuff here
{
#ifdef CLIENT_DLL
   // if (m_pEntPanel)
  //      m_pEntPanel->DeletePanel();

  //  m_pEntPanel = nullptr;
#endif
}

void CMomFragQProjectile::Precache()
{
    BaseClass::Precache();
}

void CMomFragQProjectile::BounceSound()
{
    if (!mom_fragq_sound_bounce_enable.GetBool())
        return;

    if (gpGlobals->curtime > m_flNextBounceSoundTime && GetAbsVelocity().LengthSqr() > 1)
    {
        EmitSound(g_pWeaponDef->GetWeaponSound(WEAPON_CONCGRENADE, "bounce"));

        m_flNextBounceSoundTime = gpGlobals->curtime + 0.1f;
    }
}

#ifdef CLIENT_DLL

class CFragQDetonationProgressProxy : public CResultProxy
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

        m_pResult->SetFloatValue(clamp((gpGlobals->curtime - pEntity->m_flSpawnTime) / FRAGQ_MAX_TIME, 0.0f, 1.0f));
    }
};

EXPOSE_INTERFACE(CFragQDetonationProgressProxy, IMaterialProxy, "FragQDetProg" IMATERIAL_PROXY_INTERFACE_VERSION);

void CMomFragQProjectile::CreateTrailParticles()
{
    if (!mom_fragq_particle_trail_enable.GetBool())
        return;

    ParticleProp()->Create(g_pWeaponDef->GetWeaponParticle(WEAPON_CONCGRENADE, "Trail"), PATTACH_ABSORIGIN_FOLLOW);
}

void CMomFragQProjectile::ClientThink()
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

CMomFragQProjectile* CMomFragQProjectile::Create(float fTimer, const Vector &position, const Vector &velocity, CBaseEntity *pOwner)
{
    const auto pFragQ = dynamic_cast<CMomFragQProjectile *>(CreateNoSpawn("momentum_fraggrenade_quad", position, vec3_angle, pOwner));
    
    if (pFragQ)
    {
        DispatchSpawn(pFragQ);
        pFragQ->InitExplosive(pOwner, velocity, vec3_angle);

        pFragQ->m_vecLastOrigin = position;
       
        if (fTimer >= FRAGQ_MAX_TIME) //fTimer is amount of time conc was held before being thrown; HH will equal fuse time (3.8)
        {
            pFragQ->SetHandheld(true);
            pFragQ->SetDetonateTimerLength(0);
        }
        else
        {
            pFragQ->SetDetonateTimerLength(FRAGQ_MAX_TIME - fTimer); //3.8 - time grenade was held before being thrown
        }
    }

    return pFragQ;
}

void CMomFragQProjectile::PlayFizzleSound()
{
    if (mom_fragq_sound_fizzle_enable.GetBool())
    {
        EmitSound(g_pWeaponDef->GetWeaponSound(WEAPON_CONCGRENADE, "fizzle"));
    }
}

void CMomFragQProjectile::Destroy()
{
    BaseClass::Destroy();

    SetModelName(NULL_STRING);
    AddSolidFlags(FSOLID_NOT_SOLID);
    SetAbsVelocity(vec3_origin);
}

void CMomFragQProjectile::Explode()
{
    if (m_bIsHandheld)
    {
        SetAbsOrigin(m_vecLastOrigin);
    }

    const auto& vecOrigin = GetAbsOrigin();

    const Vector vecSpot = vecOrigin + Vector(0, 0, 8);
    trace_t tr;
    UTIL_TraceLine(vecSpot, vecSpot + Vector(0, 0, -32), MASK_SHOT_HULL, this, COLLISION_GROUP_NONE, &tr);

    // Pull out a bit
    if (!CloseEnough(tr.fraction, 1.0f))
    {
        SetAbsOrigin(tr.endpos + (tr.plane.normal * 1.0f)); //Technically wrong to pull out 1 unit here before we do it again in Knockback function
    }                                                       //I'm sure you'll fix this for me natan :D

    // Effect
    CPVSFilter filter(vecOrigin);
    TE_TFExplosion(filter, vecOrigin, tr.plane.normal, WEAPON_CONCGRENADE, m_bIsHandheld);

    Warning("Last Grenade Origin %6.3f %6.3f %6.3f \n", m_vecLastOrigin.x, m_vecLastOrigin.y, m_vecLastOrigin.z);

    // Knockback from damage simulation
    const CTakeDamageInfo info(this, GetOwnerEntity(), vec3_origin, vecOrigin, GetDamage(), GetDamageType());
    TFCKnockbackFromDamage(info, GetDamageAmount(), 450.0f, &tr, m_bIsHandheld);

    if (mom_fragq_debug_show_radius.GetBool())
    {
        DrawRadius();
    }

    Destroy();
}

//-----------------------------------------------------------------------------
// Purpose: Resolve MOVECOLLIDE_FLY_CUSTOM like GoldSrc
//-----------------------------------------------------------------------------
void CMomFragQProjectile::ResolveFlyCollisionCustom(
    trace_t &trace, Vector &vecVelocity) // this is fed the Vector "move" calculated in PhysicsAddGravityMove
{
    float backoff =
        2.0f - GetElasticity(); // Elasticity corresponds to "friction" in HL1, Friction = 0.8 for HL1 frag grenade

    Vector vecAbsVelocity = vec3_origin;

    PhysicsClipVelocity(GetAbsVelocity(), trace.plane.normal, vecAbsVelocity,
                        backoff); // Identical logic to HL1 and ReHLDS, but xash uses a stop_epsilon = 1 instead of 0.1
    SetAbsVelocity(vecAbsVelocity);

    // Warning("vecVelocity = %6.3f %6.3f %6.3f\n", vecVelocity.x, vecVelocity.y, vecVelocity.z);
    //Warning("AbsVelocity = %6.3f %6.3f %6.3f\n\n", vecAbsVelocity.x, vecAbsVelocity.y, vecAbsVelocity.z);

    // VectorAdd(vecAbsVelocity, GetBaseVelocity(), vecVelocity); //This probably doesn't belong here now NEWLY
    // COMMENTED OUT

    // stop if on ground
    if (trace.plane.normal[2] > 0.7f)
    {
        float speed;

        VectorAdd(vecAbsVelocity, GetBaseVelocity(),
                  vecVelocity); // VectorAdd( ent->v.velocity, ent->v.basevelocity, move );

        // vecVelocity is the Move vector from the PhysicsToss function
        speed = DotProduct(
            vecVelocity,
            vecVelocity); // this gives huge numbers, need to be moving at like 10 u/s to satisfy below if condition

        // Warning("vecVelocity(move) = %6.3f, %6.3f, %6.3f\n", vecVelocity.x, vecVelocity.y, vecVelocity.z);
        // if (vecVelocity.z < (GetActualGravity(this) * gpGlobals->frametime)) //Using move here but maybe this is
        // supposed to be vecAbsVelocity instead? if (abs(vecAbsVelocity.z) < GetVerticalSpeedThreshold()) //Need
        // absolute value here
        if (vecAbsVelocity.z < GetVerticalSpeedThreshold())
        {
            vecAbsVelocity.z = 0.0f;
            SetAbsVelocity(vecAbsVelocity);
            AddFlag(FL_ONGROUND); // Do we want to actually set this or just use a bool, this should only affect
                                  // friction speedloss?
            SetGroundEntity(trace.m_pEnt);
        }

        //Warning("Speed = %6.3f\n", speed);
        if (speed < (30 * 30)) //&& !(GetFlags() & FL_BASEVELOCITY))
        {
            AddFlag(FL_ONGROUND);
            SetGroundEntity(trace.m_pEnt);
            SetAbsVelocity(vec3_origin); // Final check to stop concs slowly rolling on ground and never stopping, not
                                         // responsible for being stuck in a push_trigger
            SetLocalAngularVelocity(vec3_angle);
        }
        else
        {
            // VectorScale(pmove->velocity, (1.0 - trace.fraction) * pmove->frametime * 0.9, move);
            // trace = PM_PushEntity(move);
            float flScaleThing = (1.0f - trace.fraction) * gpGlobals->frametime * 0.9;

            VectorScale(GetAbsVelocity(), flScaleThing, vecVelocity);
            // Warning("Scaled vecVelocity(move) = %6.3f, %6.3f, %6.3f\n", vecVelocity.x, vecVelocity.y, vecVelocity.z);
            VectorMA(vecVelocity, flScaleThing, GetBaseVelocity(), vecVelocity);
            // Warning("VectorMA vecVelocity(move) = %6.3f, %6.3f, %6.3f\n", vecVelocity.x, vecVelocity.y,
            // vecVelocity.z);

            PhysicsPushEntity(vecVelocity, &trace); // HL1 does this but feels sus here
            // if (GetFlags() & FL_ONGROUND)
            //{
            //    vecAbsVelocity *= GetFriction(); //TFC calls friction when we get through SV_PushEntity=>SV_Impact
            //}

            // SetAbsVelocity(vecAbsVelocity);
        }
    }
    if (GetFlags() & FL_ONGROUND)
    {
        vecAbsVelocity *= GetFriction(); // TFC calls friction when we get through SV_PushEntity=>SV_Impact
    }

    SetAbsVelocity(vecAbsVelocity);
    BounceSound();
}

void CMomFragQProjectile::SetDetonateTimerLength(float timer)
{
    m_flDetonateTime = gpGlobals->curtime + timer; //0 for HH, varies for thrown grenades based on how long they were held
}

// Override CBaseEntity::IsInWorld to ignore speed
bool CMomFragQProjectile::IsInWorld() const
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

void CMomFragQProjectile::DrawRadius()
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

void CMomFragQProjectile::GrenadeThink()
{
    if (!IsInWorld())
    {
        Fizzle();
        return;
    }

    if (gpGlobals->curtime > m_flDetonateTime)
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

    m_vecLastOrigin = GetAbsOrigin(); //We need the Frag's origin from the previous tick to determine HH launch direction
}

void CMomFragQProjectile::WaterCheck()
{
    if (GetWaterLevel() == 0)
        return;

    if (!m_bHitwater)
    {
        SetAbsVelocity(GetAbsVelocity() * FRAGQ_WATER_VEL_DEC);
        m_bHitwater = true;

        m_flHitwaterTimer = gpGlobals->curtime;
    }

    if ((m_flHitwaterTimer + FRAGQ_WATER_REDUCE_THINK) < gpGlobals->curtime)
    {
        SetAbsVelocity(GetAbsVelocity() * FRAGQ_WATER_VEL_DEC);
        m_flHitwaterTimer = gpGlobals->curtime;
    }
}

void CMomFragQProjectile::TFCKnockbackFromDamage(const CTakeDamageInfo &info, float flBaseDamage, float flRadius, trace_t *pTrace, bool bIsHHFrag)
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

