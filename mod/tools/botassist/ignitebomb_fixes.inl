// Ignite-10, grenade type 21 / item 8886. The native throw dispatch returns
// zero and CHEGrenadeImpl_Ignitebomb::SecondaryAttack is an empty function.
// Keep native pin/throw physics, ammunition handling and deploy/retire logic.
static bool g_ibInstalled=false;
static int g_ibExplosion=0;
static std::string g_ibMap;
struct IbBomb {FvIdentity entity,owner;float until;bool impact=false;};
static std::vector<IbBomb> g_ibBombs;
static float IbMode(float pvp,float zombie,float scenario)
{
    return CoopMode()?scenario:(ZombieMode(GameMode()) || GameMode()==MODE_TRAINING)?zombie:pvp;
}
static void IbPrecache(PrecacheFn model,PrecacheFn sound)
{
    model("models/w_ignitebomb.mdl");model("models/ef_ignitebomb.mdl");
    g_ibExplosion=model("sprites/ef_ignite_bomb.spr");
    sound("weapons/ignitebomb_exp.wav");sound("weapons/ignitebomb_exp2.wav");
    sound("weapons/ignitebomb_pullpin.wav");sound("weapons/ignitebomb_deploy.wav");
    g_ibMap=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME));
}
static void IbFx(V3 at,void* source,bool secondary)
{
    if(!g_ibExplosion || g_ibMap!=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME)))return;
    if(secondary){
        // The first-person sphere/flame burst is already in v_ignitebomb's
        // bmode sequence. Supply its world model for the other players only.
        size_t before=g_sfFx.size();SfFxSpawn(Eye(source),"models/ef_ignitebomb.mdl",nullptr,31.0f/30);
        if(g_sfFx.size()!=before){
            unsigned char* v=Vars(g_sfFx.back().edict);V3 aim=J1Aim(source);
            F<float>(v,EV_ANGLES)=-asinf((std::max)(-1.0f,(std::min)(1.0f,aim.z)))*RAD;
            F<float>(v,EV_ANGLES+4)=atan2f(aim.y,aim.x)*RAD;
            F<int>(v,SF_EV_RENDERMODE)=5;F<float>(v,SF_EV_RENDERAMT)=255;
            F<void*>(v,EV_OWNER)=source;F<int>(v,EV_FLAGS)|=0x100; // FL_SKIPLOCALHOST: viewmodel supplies local FX
        }
        SfSound(source,"weapons/ignitebomb_exp2.wav");return;
    }
    float origin[3]={at.x,at.y,at.z};
    g_MessageBegin(4,23,origin,nullptr);g_WriteByte(3); // TE_EXPLOSION, suppress generic HE audio
    g_WriteCoord(at.x);g_WriteCoord(at.y);g_WriteCoord(at.z);g_WriteShort(g_ibExplosion);
    // Original 45-frame flame/sphere sprite: 1.5 seconds at 30 fps. A generic
    // HE fireball at scale 3 made both attacks look unlike the reference.
    g_WriteByte(10);g_WriteByte(30);g_WriteByte(4);
    g_WriteByte(0); // CSNZ TE_EXPLOSION extension, also emitted by native barrels and GunBlast
    g_MessageEnd();
    SfSound(source,"weapons/ignitebomb_exp.wav");
}
static void IbDeal(void* enemy,void* owner,void* inflictor,float damage)
{
    if(damage<=0)return;
    if(SfObstacle(enemy,owner)){SfHurt(enemy,owner,damage,2);return;}
    if(!enemy || !Alive(enemy))return;
    void* priv=PrivateOf(enemy);if(!priv)return;
    DWORD options[8]={0,1,0,0,0x01010000,0x00000100,0,0};
    bool applying=g_fvApplying;g_fvApplying=true;
    __try {
        ((TakeDamageFn)(*(void***)priv)[17])(priv,nullptr,Vars(inflictor),Vars(owner),damage,64,(int)options);
    } __finally {g_fvApplying=applying;}
}
static bool IbInFront(V3 relative,V3 aim,float range)
{
    return Len(relative)<=range && relative.x*aim.x+relative.y*aim.y+relative.z*aim.z>=0;
}
static void IbDetonate(IbBomb& bomb)
{
    if(!FvValid(bomb.entity))return;
    void* entity=bomb.entity.edict;unsigned char* v=Vars(entity);
    V3 at=Origin(entity)+V3{0,0,8};
    if(bomb.impact){
        V3 velocity=Vec((float*)(v+EV_VELOCITY));float speed=Len(velocity);
        if(speed>1){
            V3 direction=velocity*(1/speed);TraceResult tr={};
            Trace(Origin(entity)-direction*32,Origin(entity)+direction*32,entity,1,tr);
            if(!tr.fStartSolid && !tr.fAllSolid && tr.flFraction<1)
                at=Vec(tr.vecEndPos)+Vec(tr.vecPlaneNormal)*4;
        }
    }
    // Disable touch/think before damage, so recursive game callbacks cannot
    // detonate the same bomb twice. The owner identity survives weapon swaps.
    F<void*>((unsigned char*)bomb.entity.priv,76)=nullptr;
    F<void*>((unsigned char*)bomb.entity.priv,80)=nullptr;
    F<int>(v,EV_SOLID_OFS)=0;F<float>(v,EV_TAKEDAMAGE)=0;
    if(FvValid(bomb.owner)){
        void* owner=bomb.owner.edict;float radius=170;
        IbFx(at,entity,false);
        ForEntitiesNear(at,radius,[&](void* enemy){
            if((enemy!=owner && !SfDamageTarget(enemy,owner)) || !FvSight(at,enemy,entity))return;
            float falloff=(std::max)(0.0f,1-Len(Center(enemy)-at)/radius);
            // Retain the existing repair's mode balance. This binary has no
            // Ignite-10 damage property block from which to recover new values.
            IbDeal(enemy,owner,entity,IbMode(120,1500,1500)*falloff);
        });
    }
    F<int>(v,EV_FLAGS)|=SF_FL_KILLME;
}
static void __fastcall IbTouch(void* grenade,void*,void* other)
{
    for(auto& bomb:g_ibBombs){
        if(bomb.entity.priv!=grenade || !FvValid(bomb.entity))continue;
        if(other && FvValid(bomb.owner) && other==bomb.owner.priv)return;
        bomb.impact=true;return; // any solid contact, including world geometry
    }
}
static void IbThrown(void* grenade,void* ownerPev)
{
    unsigned char* g=(unsigned char*)grenade;unsigned char* pev=g?F<unsigned char*>(g,8):nullptr;
    if(!pev || !ownerPev)return;
    void* entity=F<void*>(pev,EV_CONTAINING_ENTITY);
    void* owner=F<void*>((unsigned char*)ownerPev,EV_CONTAINING_ENTITY);
    if(!entity || !owner)return;
    if(g_ibMap==String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME)))
        (*(SfSetModelFn*)(MP_SET_MODEL+g_mpDelta))(entity,"models/w_ignitebomb.mdl");
    // The native HE constructor supplies the owner's velocity, grenade arc,
    // gravity and parts metadata. Replace only its fuse and collision callbacks.
    F<void*>(g,76)=nullptr;F<void*>(g,80)=(void*)IbTouch;
    // w_ignitebomb has idle/roll1/roll2 only. The HE constructor selected
    // sequence 3..6, leaving this model on an invalid animation.
    F<int>(pev,SF_EV_SEQUENCE)=1;F<float>(pev,SF_EV_FRAME)=0;
    F<float>(pev,SF_EV_ANIMTIME)=Now();F<float>(pev,SF_EV_FRAMERATE)=1;
    F<float>(pev,0x114)=0;F<float>(pev,SF_EV_DMGTIME)=Now()+10;
    F<float>(pev,EV_TAKEDAMAGE)=0;
    g_ibBombs.push_back({FvId(entity),FvId(owner),Now()+10,false});
}
static void __fastcall IbSecondary(void* helper,void*)
{
    unsigned char* w=helper?F<unsigned char*>((unsigned char*)helper,4):nullptr;
    void* owner=w?TmOwner(w):nullptr;
    if(!owner || !Alive(owner) || F<int>(w,WPN_GREN_TYPE)!=GREN_IGNITE || F<float>(w,WPN_START_THROW)!=0)return;
    float timebase=((float(__cdecl*)())(0x10657cf0+g_mpDelta))();
    if(F<float>(w,0x13c)>timebase || F<float>(w,0x134)>timebase)return;
    int type=F<int>(w,WPN_AMMO_TYPE);if(type<0 || type>=32)return;
    unsigned char* player=(unsigned char*)PrivateOf(owner);int& ammo=F<int>(player,PL_AMMO+type*4);
    if(ammo<=0)return;
    --ammo; // one activation, one grenade; holding RMB is cooldown-gated
    if(g_sendWeaponAnim)g_sendWeaponAnim(w,nullptr,4,0);
    ImTimer(w,0x134,1.05f);ImTimer(w,0x13c,1.05f);ImTimer(w,0x144,1.05f);
    // Let the original WeaponIdle draw the next bomb or retire the empty one.
    F<float>(w,WPN_RELEASE_THROW)=(std::max)(.001f,Now());
    V3 eye=Eye(owner),aim=J1Aim(owner),at=eye+aim*60;
    TraceResult tr={};Trace(eye,at,owner,1,tr);at=Vec(tr.vecEndPos);
    IbFx(at,owner,true);
    ForEntitiesNear(eye,8.5f*SF_METER,[&](void* enemy){
        if(!SfDamageTarget(enemy,owner) || !IbInFront(Center(enemy)-eye,aim,8.5f*SF_METER) || !FvSight(eye,enemy,owner))return;
        IbDeal(enemy,owner,owner,IbMode(60,750,750));DhBlood(enemy,owner,IbMode(60,750,750));
        if(Alive(enemy))FvSlowEnemy(enemy,3,100);
    });
}
static void IbFrame()
{
    for(size_t i=0;i<g_ibBombs.size();){
        IbBomb& bomb=g_ibBombs[i];
        if(!FvValid(bomb.entity)){g_ibBombs.erase(g_ibBombs.begin()+i);continue;}
        if(!FvValid(bomb.owner)){FvKillFx(bomb.entity);g_ibBombs.erase(g_ibBombs.begin()+i);continue;}
        if(bomb.impact || Now()>=bomb.until){IbDetonate(bomb);g_ibBombs.erase(g_ibBombs.begin()+i);continue;}
        ++i;
    }
}
static void FixIgniteBomb(DWORD delta)
{
    if(g_ibInstalled)return;
    void** vt=(void**)(0x118c7f84+delta);
    if(!Readable(vt,0x2c) || vt[2]!=(void*)(0x10657440+delta) || vt[10]!=(void*)(0x110503a0+delta))return;
    DWORD old;if(!VirtualProtect(vt+2,4,PAGE_READWRITE,&old))return;
    vt[2]=(void*)IbSecondary;VirtualProtect(vt+2,4,old,&old);g_ibInstalled=true;
    Log("IGNITE-10: native throw physics, contact explosion and forward slowing Ignite Blast restored");
}
