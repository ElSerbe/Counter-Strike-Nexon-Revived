// Tyrant's Mace, item 8835 / knife helper 81. Its helper retains charging,
// swing/skill animation and sounds, but Deploy/Idle and damage are stubs.
// Restore only this helper via a private vtable, retaining its native prop
// object, initialization, class bonuses, gauge HUD and passive recharge.
static const DWORD TM_HELPER=0x11c19170, TM_VTABLE=0x11869bc4;
static bool g_tmInstalled=false;
static void* g_tmVtable[37];
static std::string g_tmMap;
typedef void(__fastcall* TmHelperFn)(void*,void*,void*);
struct TmSwing { FvIdentity owner,weapon; float at; };
struct TmArea
{
    FvIdentity owner,weapon;
    V3 at;
    float until,radius,damage,slowTime,slowSpeed;
    std::vector<FvIdentity> hits;
};
static std::vector<TmSwing> g_tmSwings;
static std::vector<TmArea> g_tmAreas;

static float TmProp(int offset,float fallback)
{
    unsigned char* prop=*(unsigned char**)(TM_HELPER+g_mpDelta+4);
    unsigned char* value=prop ? prop+offset : nullptr;
    if (!value || !Readable(value,0x24) || F<DWORD>(value,0x1c)==F<DWORD>(value,0x20))
        return fallback;
    float result=((SfPropGetFn)(SF_PROP_GET+g_mpDelta))(value,nullptr,0);
    return result==result ? result : fallback;
}

static float TmMode(int p,int z,int s,float pv,float zv,float sv)
{
    return CoopMode() ? TmProp(s,sv) : (ZombieMode(GameMode()) || GameMode()==MODE_TRAINING)
                                    ? TmProp(z,zv) : TmProp(p,pv);
}

static int TmVariant(void* weapon)
{
    // Native class-bonus selection in 0x10df6fe0 / 0x10df71f0.
    unsigned char* w=(unsigned char*)weapon;
    unsigned char* bonus=F<unsigned char*>(w,0x210);
    if (!bonus || !Readable(bonus,12)) return 0;
    typedef unsigned short(__fastcall* IdFn)(void*,void*);
    int id=((IdFn)(*(void***)weapon)[0x340/4])(weapon,nullptr);
    int type=F<int>(bonus,8);
    return type==(id|0x10000) ? 1 : type==(id|0x20000) ? 2 : 0;
}

static void* TmOwner(void* weapon)
{
    unsigned char* p=*(unsigned char**)((unsigned char*)weapon+WPN_PLAYER);
    return p && Readable(p,12) ? *(void**)(*(unsigned char**)(p+8)+EV_CONTAINING_ENTITY) : nullptr;
}

static FvIdentity TmWeaponId(void* weapon)
{
    return FvId(*(void**)(*(unsigned char**)((unsigned char*)weapon+8)+EV_CONTAINING_ENTITY));
}

static bool TmActive(const TmSwing& swing)
{
    if (!FvValid(swing.owner) || !FvValid(swing.weapon) || !Alive(swing.owner.edict)) return false;
    unsigned char* player=(unsigned char*)PrivateOf(swing.owner.edict);
    if (CustomActiveItem(player)!=swing.weapon.priv) return false;
    return ((int(__cdecl*)(void*))(0x110974b0+g_mpDelta))(swing.weapon.priv)==81;
}

static void TmGauge(void* weapon,int amount)
{
    ((int(__stdcall*)(void*,int))(0x10dfc4f0+g_mpDelta))(weapon,(std::max)(0,(std::min)(100,amount)));
}

static void TmPrecache(PrecacheFn model,PrecacheFn sound)
{
    if (!g_tmInstalled) return;
    model("models/v_tyrantmace.mdl"); model("models/p_tyrantmace.mdl");
    model("models/ef_tyrantmace_ice.mdl"); model("models/ef_tyrantmace_ice2.mdl");
    model("models/ef_tyrantmace_shockwave.mdl"); model("models/ef_tyrantmace_ice_hit.mdl");
    model("sprites/ef_tyrantmace_bmode.spr"); model("sprites/ef_tyrantmace_idle.spr");
    model("sprites/ef_tyrantmace_hit.spr");
    sound("weapons/tyrantmace_hit1.wav");
    sound("weapons/tyrantmace_hit2.wav"); sound("weapons/tyrantmace_skill_ready.wav");
    sound("weapons/tyrantmace_draw.wav"); sound("weapons/tyrantmace_skill_exp.wav");
    g_tmMap=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME));
}

static int __fastcall TmHelperPrecache(void* self,void*)
{
    int result=((int(__fastcall*)(void*,void*))(0x10df6be0+g_mpDelta))(self,nullptr);
    TmPrecache(*(PrecacheFn*)(MP_PRECACHE_MODEL+g_mpDelta),*(PrecacheFn*)(MP_PRECACHE_SOUND+g_mpDelta));
    return result;
}

static int __fastcall TmDeploy(void* helper,void*,void* weapon)
{
    KnifeRunSpeed(helper,weapon,1568);
    typedef int(__fastcall* DeployFn)(void*,void*,const char*,const char*,int,const char*,int,float,float);
    return ((DeployFn)(0x11524130+g_mpDelta))(weapon,nullptr,"models/v_tyrantmace.mdl",
        "models/p_tyrantmace.mdl",1,"knife",0,TmProp(56,0.3f),31.0f/30.0f);
}

static int __fastcall TmHolster(void*,void*,void* weapon)
{
    g_tmSwings.erase(std::remove_if(g_tmSwings.begin(),g_tmSwings.end(),
        [&](const TmSwing& s){return s.weapon.priv==weapon;}),g_tmSwings.end());
    return 1;
}

static int __fastcall TmIdle(void*,void*,void* weapon)
{
    float time=((float(__cdecl*)())(0x10657cf0+g_mpDelta))();
    unsigned char* w=(unsigned char*)weapon;
    if (F<float>(w,0x144)<=time)
    {
        if (g_sendWeaponAnim) g_sendWeaponAnim(weapon,nullptr,0,0);
        F<float>(w,0x144)=time+91.0f/30.0f;
    }
    return 1;
}

static bool TmFloor(V3 from,void* owner,V3& at)
{
    TraceResult tr;
    Trace(from+V3{0,0,16},from-V3{0,0,1024},owner,1,tr);
    if (tr.fStartSolid || tr.fAllSolid || tr.flFraction>=1 || tr.vecPlaneNormal[2]<0.5f) return false;
    at=Vec(tr.vecEndPos)+V3{0,0,1}; return true;
}

static void TmEffect(V3 at,const char* model,float life,V3 direction,bool additive,float scale=1.0f)
{
    if (g_tmMap!=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME))) return;
    size_t before=g_sfFx.size(); SfFxSpawn(at,model,nullptr,life);
    if (g_sfFx.size()==before) return;
    unsigned char* v=Vars(g_sfFx.back().edict);
    F<float>(v,EV_ANGLES+4)=atan2f(direction.y,direction.x)*RAD;
    F<int>(v,SF_EV_RENDERMODE)=additive ? 5 : 0;
    F<float>(v,SF_EV_RENDERAMT)=255;
    F<float>(v,SF_EV_SCALE)=scale;
}

// MPToCL2 opcode 68: client.dll 0x02808950, jump-table entry 0x0280c304.
// Payload is three engine coordinates. The original client creates four radial
// ice models at scale 1.5, the 60-frame bmode sprite, and skill_exp sound.
// Keep these on the client: one server ice model misses most of this effect.
static bool TmGlacialEffect(V3 at)
{
    int message=*(int*)(0x121d298c+g_mpDelta);
    if (!message || !g_MessageBegin || !g_WriteByte || !g_WriteCoord || !g_MessageEnd) return false;
    float origin[3]={at.x,at.y,at.z};
    g_MessageBegin(4 /* MSG_PVS */,message,origin,nullptr);
    g_WriteByte(68);
    for (float coord : origin) g_WriteCoord(coord);
    g_MessageEnd();
    return true;
}

static void TmHitSprite(V3 at)
{
    size_t before=g_sfFx.size();
    SfFxSpawn(at,"sprites/ef_tyrantmace_hit.spr",nullptr,18.0f/30.0f);
    if (g_sfFx.size()==before) return;
    SfFx& fx=g_sfFx.back();
    fx.start=Now(); fx.fps=30; fx.frames=18;
    unsigned char* v=Vars(fx.edict);
    F<int>(v,SF_EV_RENDERMODE)=5;
    F<float>(v,SF_EV_RENDERAMT)=255;
    F<float>(v,SF_EV_SCALE)=0.5f;
}

static bool TmInSwing(V3 eye,V3 direction,V3 target,float range,float angle)
{
    V3 d=target-eye; float distance=Len(d);
    if (distance>range) return false;
    return distance<0.001f || (d.x*direction.x+d.y*direction.y+d.z*direction.z)/distance
                                      >=cosf(angle*0.5f/RAD);
}

static void TmHit(const TmSwing& swing)
{
    void* owner=swing.owner.edict; void* weapon=swing.weapon.priv;
    int variant=TmVariant(weapon);
    V3 eye=Eye(owner),direction=J1Aim(owner);
    float range=TmProp(variant==2 ? 5264 : 672,182);
    float angle=TmProp(variant==2 ? 5320 : 728,variant==2 ? 245.0f : 230.0f);
    float damage=variant==1 ? TmMode(4144,4200,4256,63,1964,5180)
                : variant==2 ? TmMode(5600,5656,5712,63,1964,4880) : TmMode(1064,1120,1176,63,1764,5180);
    bool hit=false;
    ForEntitiesNear(eye,range,[&](void* enemy){
        if (!SfDamageTarget(enemy,owner) || !TmInSwing(eye,direction,SfDamagePoint(enemy,eye,owner),range,angle) || !FvSight(eye,enemy,owner)) return;
        V3 d=Center(enemy)-eye; float distance=Len(d);
        unsigned char* v=Vars(enemy);
        float yaw=F<float>(v,(F<int>(v,EV_FLAGS)&FL_CLIENT) ? EV_VANGLE+4 : EV_ANGLES+4)/RAD;
        float dealt=damage;
        if (SfActor(enemy) && distance>0 && (d.x*cosf(yaw)+d.y*sinf(yaw))/distance>0.8f) dealt*=TmProp(1232,3);
        float health=F<float>(v,EV_HEALTH);
        FvDeal(enemy,owner,dealt);
        if(!SfActor(enemy)){hit=true;return;}
        float lost=(std::max)(0.0f,health-F<float>(v,EV_HEALTH));
        float ratio=variant==1 ? TmMode(3584,3640,3696,0.1f,0.0026f,0.001f)
                   : variant==2 ? TmMode(4704,4760,4816,0.1f,0.0311f,0.005f) : TmMode(112,168,224,0.1f,0.0196f,0.001f);
        float cap=variant==1 ? TmMode(3976,4032,4088,10,33,15)
                 : variant==2 ? TmMode(5040,5096,5152,8,50,16) : TmMode(504,560,616,10,45,15);
        TmGauge(weapon,F<int>((unsigned char*)weapon,WPN_CLIP)+(int)(std::min)(cap,lost*ratio));
        TmHitSprite(Center(enemy));
        hit=true;
    });
    if (hit) SfSound(owner,(F<int>((unsigned char*)weapon,0x64)&1)
                         ? "weapons/tyrantmace_hit1.wav" : "weapons/tyrantmace_hit2.wav");
    else
    {
        TraceResult tr; Trace(eye,eye+direction*range,owner,1,tr);
        if (tr.flFraction<1) SfSound(owner,"weapons/janus9_stone1.wav");
    }
}

static void __fastcall TmPrimary(void* self,void*,void* weapon)
{
    ((TmHelperFn)(0x10df6ce0+g_mpDelta))(self,nullptr,weapon);
    void* owner=TmOwner(weapon);
    if (owner && Alive(owner)) g_tmSwings.push_back({FvId(owner),TmWeaponId(weapon),Now()+TmProp(784,0.12f)});
}

static void __fastcall TmSecondary(void* self,void*,void* weapon)
{
    if (F<int>((unsigned char*)weapon,WPN_CLIP)<100) return;
    ((TmHelperFn)(0x10df6e90+g_mpDelta))(self,nullptr,weapon);
    void* owner=TmOwner(weapon); if (!owner || !Alive(owner)) return;
    int variant=TmVariant(weapon);
    TmGauge(weapon,0);
    V3 direction=J1Aim(owner),floor;
    direction.z=0; float flat=Len(direction);
    direction=flat>0.001f ? direction*(1.0f/flat) : V3{1,0,0};
    float radius=TmProp(1624,4.6f)*SF_METER;
    float damage=variant==1 ? TmMode(4312,4368,4424,20,900,1500) : TmMode(1680,1736,1792,20,800,1500);
    ForEntitiesNear(Origin(owner),radius,[&](void* enemy){
        if (!SfDamageTarget(enemy,owner) || !FvSight(Eye(owner),enemy,owner)) return;
        FvDeal(enemy,owner,damage);
        if (CoopMode() || FvZombieMode()) SfKnock(enemy,Origin(owner),TmProp(1848,950),TmProp(1904,200));
    });
    if (TmFloor(Origin(owner),owner,floor))
    {
        TmEffect(floor,"models/ef_tyrantmace_shockwave.mdl",1,direction,true);
    }
    TraceResult tr; V3 eye=Eye(owner),end=eye+direction*(TmProp(1960,7)*SF_METER);
    Trace(eye,end,owner,1,tr);
    if (tr.flFraction<1) end=Vec(tr.vecEndPos)-direction*4;
    if (!TmFloor(end,owner,floor)) return;
    if (!TmGlacialEffect(floor))
        TmEffect(floor,"models/ef_tyrantmace_ice.mdl",1.5f,direction,false);
    size_t before=g_sfFx.size();
    // ice2 is the entire authored animated trail, not one ice segment.
    // Its bone-transformed ice vertices span up to 248.8 local X units;
    // repeating it at one-meter intervals extends well past the endpoint.
    V3 start=Origin(owner),path=floor-start;
    path.z=0;
    float trailDistance=(std::max)(0.0f,Len(path)-32.0f);
    V3 ground;
    if (trailDistance>0 && TmFloor(start,owner,ground))
        TmEffect(ground,"models/ef_tyrantmace_ice2.mdl",3,direction,false,
                 (std::min)(1.0f,trailDistance/250.0f));
    // The forward glacier has its own emitter, so its sound does not replace
    // skill.wav on the owner's weapon channel during the raising animation.
    if (g_sfFx.size()!=before) SfSound(g_sfFx.back().edict,"weapons/tyrantmace_skill_exp.wav");
    TmArea area;
    area.owner=FvId(owner); area.weapon=TmWeaponId(weapon); area.at=floor;
    area.until=Now()+TmProp(2072,1);
    area.radius=TmProp(2016,5.2f)*SF_METER;
    area.damage=variant==1 ? TmMode(4480,4536,4592,60,11770,11468) : TmMode(2240,2296,2352,60,8500,10240);
    area.slowTime=TmProp(2128,1.8f); area.slowSpeed=TmProp(2184,120);
    g_tmAreas.push_back(area);
}

static void TmFrame()
{
    for (size_t k=0;k<g_tmSwings.size();)
    {
        TmSwing swing=g_tmSwings[k];
        if (!TmActive(swing)) {g_tmSwings.erase(g_tmSwings.begin()+k);continue;}
        if (Now()<swing.at) {++k;continue;}
        g_tmSwings.erase(g_tmSwings.begin()+k);
        TmHit(swing);
    }
    for (size_t k=0;k<g_tmAreas.size();)
    {
        TmArea& area=g_tmAreas[k];
        if (!FvValid(area.owner) || !Alive(area.owner.edict) || Now()>=area.until)
        {g_tmAreas.erase(g_tmAreas.begin()+k);continue;}
        ForEntitiesNear(area.at,area.radius,[&](void* enemy){
            if (!SfDamageTarget(enemy,area.owner.edict) || !FvSight(area.at+V3{0,0,16},enemy,area.owner.edict)) return;
            for (const FvIdentity& id:area.hits) if (FvValid(id) && id.edict==enemy) return;
            area.hits.push_back(FvId(enemy));
            FvDeal(enemy,area.owner.edict,area.damage,false,FvValid(area.weapon)?area.weapon.priv:nullptr);
            FvSlowEnemy(enemy,area.slowTime,area.slowSpeed);

        });
        ++k;
    }
}

static void FixTyrantMace(DWORD delta)
{
    if (g_tmInstalled) return;
    DWORD* obj=(DWORD*)(TM_HELPER+delta);
    DWORD* vt=(DWORD*)(TM_VTABLE+delta);
    if (!Readable(obj,8) || obj[0]!=TM_VTABLE+delta || !Readable(vt,sizeof(g_tmVtable)) ||
        vt[2]!=0x106581d0+delta || vt[7]!=0x10df6ce0+delta || vt[8]!=0x10df6e90+delta || vt[26]!=0x10df6fe0+delta)
    {Log("Tyrant Mace: unexpected knife helper; repair skipped");return;}
    memcpy(g_tmVtable,vt,sizeof(g_tmVtable));
    g_tmVtable[0]=(void*)TmHelperPrecache;
    g_tmVtable[2]=(void*)TmDeploy; g_tmVtable[6]=(void*)TmIdle; g_tmVtable[4]=(void*)TmHolster;
    g_tmVtable[7]=(void*)TmPrimary; g_tmVtable[8]=(void*)TmSecondary;
    InterlockedExchangePointer((PVOID volatile*)obj,g_tmVtable);
    g_tmInstalled=true;
    Log("Tyrant Mace: models, melee damage and Glacial Impact restored; native gauge retained");
}
