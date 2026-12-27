// Demolition Hammer (83) and Black Dragon (121). Restore server behavior
// while retaining the native helper's property initialization and client FX.
static bool g_dhInstalled=false;
static void* g_dhVtables[2][38]; // (one more than the other knives: the last was read past the end of our copy)
static std::string g_dhMap;
struct DhAttack {FvIdentity owner,weapon;float at;bool secondary,smash,charged;};
struct DhPole {FvIdentity owner,effect;V3 at;float until;};
static std::vector<DhAttack> g_dhAttacks;
static std::vector<DhPole> g_dhPoles;

static float DhProp(int offset,float fallback)
{
    unsigned char* prop=*(unsigned char**)(0x11c09958+g_mpDelta+4);
    unsigned char* value=prop ? prop+offset : nullptr;
    if (!value || !Readable(value,0x24) || F<DWORD>(value,0x1c)==F<DWORD>(value,0x20)) return fallback;
    float result=((SfPropGetFn)(SF_PROP_GET+g_mpDelta))(value,nullptr,0);
    return result==result ? result : fallback;
}
static float DhMode(int off,float p,float z,float s)
{
    return CoopMode() ? DhProp(off+112,s) : (ZombieMode(GameMode()) || GameMode()==MODE_TRAINING)
        ? DhProp(off+56,z) : DhProp(off,p);
}
static int DhIndex(void* weapon)
{
    return ((int(__cdecl*)(void*))(0x110974b0+g_mpDelta))(weapon);
}
static bool DhActive(const DhAttack& a)
{
    if (!FvValid(a.owner) || !FvValid(a.weapon) || !Alive(a.owner.edict)) return false;
    unsigned char* p=(unsigned char*)PrivateOf(a.owner.edict);
    return p && CustomActiveItem(p)==a.weapon.priv && (DhIndex(a.weapon.priv)==83 || DhIndex(a.weapon.priv)==121);
}
static void DhGauge(void* weapon,int amount)
{
    unsigned char* w=(unsigned char*)weapon;
    F<int>(w,WPN_CLIP)=(std::max)(0,(std::min)((int)DhProp(280,100),amount));
    // Original client 0x020f28e0 watches this state for blue/red head aura
    // and the looping idle sound. Clip alone does not change the aura.
    F<int>(w,0x1c0)=F<int>(w,WPN_CLIP)>=DhProp(3360,100) ? 1 : 0;
}
static void DhTimers(void* weapon,float primary,float secondary,float idle)
{
    unsigned char* w=(unsigned char*)weapon;
    float time=((float(__cdecl*)())(0x10657cf0+g_mpDelta))();
    for (int i=0;i<3;++i) {
        int offset=0x134+8*i;float next=time+(i==0?primary:i==1?secondary:idle);
        F<float>(w,offset+4)=next-F<float>(w,offset);F<float>(w,offset)=next;
    }
}
static void DhPrecache(PrecacheFn model,PrecacheFn sound)
{
    if (!g_dhInstalled) return;
    for (const char* m:{"models/v_dvhammer.mdl","models/p_dvhammer.mdl","models/v_dvhammer17th.mdl","models/p_dvhammer17th.mdl",
         "models/dvhammer_spike.mdl","models/ef_dvhammer.mdl","models/ef_dvhammer2.mdl","sprites/ef_dvhammer_blue.spr",
         "sprites/ef_dvhammer_red.spr","sprites/ef_dvhammer_explo.spr","sprites/ef_dvhammer_spikeexplo.spr"}) model(m);
    for (const char* s:{"weapons/dvhammer_draw.wav","weapons/dvhammer_idle1.wav","weapons/dvhammer_idle2.wav",
         "weapons/dvhammer_slash1.wav","weapons/dvhammer_slash2.wav","weapons/dvhammer_slash1_b.wav","weapons/dvhammer_slash2_b.wav",
         "weapons/dvhammer_change.wav","weapons/dvhammer_pin.wav","weapons/dvhammer_skill_exp.wav",
         "weapons/dvhammer_skill_exp1.wav","weapons/dvhammer_slash_hit.wav",
         "weapons/dgaxe_wall_metal1.wav","weapons/dgaxe_wall_metal2.wav",
         "weapons/dgaxe_wall_stone1.wav","weapons/dgaxe_wall_stone2.wav"}) sound(s);
    g_dhMap=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME));
}
static int __fastcall DhHelperPrecache(void*,void*)
{
    DhPrecache(*(PrecacheFn*)(MP_PRECACHE_MODEL+g_mpDelta),*(PrecacheFn*)(MP_PRECACHE_SOUND+g_mpDelta));return 1;
}
static int __fastcall DhDeploy(void* helper,void*,void* weapon)
{
    KnifeRunSpeed(helper,weapon,56);
    unsigned char* w=(unsigned char*)weapon;F<int>(w,0x64)=0;
    DhGauge(weapon,F<int>(w,WPN_CLIP));F<float>(w,0x248)=Now()+DhProp(336,0.5f);
    bool black=DhIndex(weapon)==121;
    typedef int(__fastcall* DeployFn)(void*,void*,const char*,const char*,int,const char*,int,float,float);
    return ((DeployFn)(0x11524130+g_mpDelta))(weapon,nullptr,black?"models/v_dvhammer17th.mdl":"models/v_dvhammer.mdl",
        black?"models/p_dvhammer17th.mdl":"models/p_dvhammer.mdl",F<int>(w,0x1c0)?6:1,"knife",0,DhProp(168,0.3f),DhProp(112,1));
}
static int __fastcall DhHolster(void*,void*,void* weapon)
{
    g_dhAttacks.erase(std::remove_if(g_dhAttacks.begin(),g_dhAttacks.end(),[&](const DhAttack& a){return a.weapon.priv==weapon;}),g_dhAttacks.end());return 1;
}
static int __fastcall DhIdle(void*,void*,void* weapon)
{
    unsigned char* w=(unsigned char*)weapon;
    float time=((float(__cdecl*)())(0x10657cf0+g_mpDelta))();
    if (F<float>(w,0x144)<=time) {
        if (g_sendWeaponAnim) g_sendWeaponAnim(weapon,nullptr,F<int>(w,0x1c0)?5:0,0);
        F<float>(w,0x144)=time+181.0f/30.0f;
    }return 1;
}
static void DhEffect(V3 at,const char* model,float life,V3 direction,const char* sound=nullptr,int frames=0,float scale=1)
{
    if (g_dhMap!=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME))) return;
    size_t before=g_sfFx.size();SfFxSpawn(at,model,nullptr,life);
    if (g_sfFx.size()==before) return;
    SfFx& fx=g_sfFx.back();unsigned char* v=Vars(fx.edict);
    F<float>(v,EV_ANGLES+4)=atan2f(direction.y,direction.x)*RAD;
    F<int>(v,SF_EV_RENDERMODE)=strstr(model,"spike.mdl") ? 0 : 5;
    F<float>(v,SF_EV_RENDERAMT)=255;F<float>(v,SF_EV_SCALE)=scale;
    if(frames){fx.start=Now();fx.fps=30;fx.frames=frames;}
    if(sound) SfSound(fx.edict,sound);
}
static V3 DhGroundAim(void* owner,V3 direction)
{
    direction.z=0;float length=Len(direction);
    if(length>0.001f)return direction*(1.0f/length);
    float yaw=F<float>(Vars(owner),EV_VANGLE+4)/RAD;
    return {cosf(yaw),sinf(yaw),0};
}
// The original TraceAttack blood helper, 0x11408120 -> 0x1152fe50.
// Direct TakeDamage restores health loss but omits this visual feedback.
static void DhBlood(void* enemy,void* owner,float damage)
{
    if(!SfActor(enemy))return;
    void* priv=PrivateOf(enemy);if(!priv || damage<=0)return;
    typedef int(__fastcall* BloodColorFn)(void*,void*);
    int color=((BloodColorFn)(*(void***)priv)[0x58/4])(priv,nullptr);
    if(color==-1)return; // non-flesh entities retain their native no-blood rule
    V3 at=Center(enemy),from=Eye(owner),d=at-from;float length=Len(d);
    if(length>0.001f)at=at-d*(16.0f/length);
    ((void(__cdecl*)(float,float,float,int,float))(0x1152fe50+g_mpDelta))(at.x,at.y,at.z,color,damage);
}
static void DhWallSound(void* weapon)
{
    // Native selector uses this knife's sound table (four metal/stone samples),
    // random variation and pitch. Its second argument is integer volume, not float.
    ((int(__stdcall*)(void*,int))(0x110b1230+g_mpDelta))(weapon,1);
}
static bool DhWallHit(void* owner,void* weapon,V3 eye,V3 direction,float range)
{
    TraceResult tr;Trace(eye,eye+direction*range,owner,0,tr);
    if(tr.fStartSolid || tr.fAllSolid || tr.flFraction>=1)return false;
    if(tr.pHit && (F<int>(Vars(tr.pHit),EV_FLAGS)&(FL_CLIENT|FL_MONSTER)))return false;
    DhWallSound(weapon);return true;
}
static void DhDamage(void* owner,void* enemy,float damage,V3 from,int knockOffset,float pxy,float pz,float zxy,float zz)
{
    DhBlood(enemy,owner,damage);
    FvDeal(enemy,owner,damage);
    float xy=0,z=0;
    // Knockback properties interleave XY/Z rather than mode triples.
    if (ZombieMode(GameMode()) || GameMode()==MODE_TRAINING) {xy=DhProp(knockOffset+112,zxy);z=DhProp(knockOffset+168,zz);}
    else if (CoopMode()){xy=DhProp(knockOffset+224,0);z=DhProp(knockOffset+280,0);}
    else {xy=DhProp(knockOffset,pxy);z=DhProp(knockOffset+56,pz);}
    if(xy>0 || z>0) SfKnock(enemy,from,xy,z);
}
static void DhPoleWave(const DhPole& pole,V3 direction)
{
    FvKillFx(pole.effect);
    direction=DhGroundAim(pole.owner.edict,direction);
    // ef_dvhammer2 is the complete electric field, extending along local -X.
    DhEffect(pole.at,"models/ef_dvhammer2.mdl",1,direction*(-1),"weapons/dvhammer_skill_exp.wav");
    ForEntitiesNear(pole.at,DhProp(4536,500),[&](void* e){
        if(SfDamageTarget(e,pole.owner.edict) && TmInSwing(pole.at+V3{0,0,32},direction,Center(e),DhProp(4536,500),DhProp(4592,85)) && FvSight(pole.at+V3{0,0,32},e,pole.owner.edict))
            DhDamage(pole.owner.edict,e,DhMode(4648,60,7400,8100),pole.at,4816,0,0,1000,200);
    });
}
static void DhSpawnPole(void* owner,V3 direction)
{
    direction=DhGroundAim(owner,direction);
    V3 from=Eye(owner),end=from+direction*DhProp(4368,90);TraceResult tr;Trace(from,end,owner,1,tr);
    if(tr.flFraction<1)end=Vec(tr.vecEndPos)-direction*4;
    V3 floor;if(!TmFloor(end,owner,floor))return;
    DhEffect(floor,"models/ef_dvhammer.mdl",0.5f,direction,"weapons/dvhammer_pin.wav",0,DhProp(4312,1));
    size_t before=g_sfFx.size();DhEffect(floor,"models/dvhammer_spike.mdl",DhProp(4480,6)+0.2f,direction);
    if(g_sfFx.size()!=before)g_dhPoles.push_back({FvId(owner),FvId(g_sfFx.back().edict),floor,Now()+DhProp(4480,6)});
}
static void DhHit(const DhAttack& a)
{
    void* owner=a.owner.edict;V3 eye=Eye(owner),direction=J1Aim(owner);
    float range=DhProp(a.secondary?3416:a.smash?2072:952,a.secondary?270:a.smash?160:184);
    float angle=a.secondary?360.0f:DhProp(a.smash?2016:896,a.smash?360:260);
    V3 hitOrigin=a.secondary?Origin(owner):eye;
    bool hit=false,flesh=false;
    if(!a.secondary)for(size_t i=0;i<g_dhPoles.size();){
        DhPole pole=g_dhPoles[i];
        if(FvValid(pole.owner) && pole.owner.edict==owner && FvValid(pole.effect) && Now()<pole.until &&
           TmInSwing(eye,direction,pole.at+V3{0,0,24},range,angle) && FvSight(eye,pole.effect.edict,owner)) {
            g_dhPoles.erase(g_dhPoles.begin()+i);DhPoleWave(pole,direction);hit=true;
        }else ++i;
    }
    int damageOffset=a.secondary?3472:a.smash?(a.charged?2632:2128):(a.charged?1512:1008);
    float damage=a.secondary?DhMode(damageOffset,60,6500,7700):a.smash?DhMode(damageOffset,60,a.charged?2500:2300,a.charged?7220:7020):DhMode(damageOffset,50,a.charged?2350:2100,a.charged?6700:6500);
    int knockOffset=a.secondary?3640:a.smash?(a.charged?2800:2296):(a.charged?1680:1176);
    ForEntitiesNear(hitOrigin,range,[&](void* e){
        if(!SfDamageTarget(e,owner) || !TmInSwing(hitOrigin,direction,Center(e),range,angle) || !FvSight(eye,e,owner))return;
        float dealt=damage;V3 delta=Center(e)-eye;float distance=Len(delta);
        unsigned char* v=Vars(e);float yaw=F<float>(v,(F<int>(v,EV_FLAGS)&FL_CLIENT)?EV_VANGLE+4:EV_ANGLES+4)/RAD;
        if(!a.secondary && distance>0 && (delta.x*cosf(yaw)+delta.y*sinf(yaw))/distance>0.8f)dealt*=DhProp(224,3);
        DhDamage(owner,e,dealt,Origin(owner),knockOffset,0,0,a.secondary?200:a.smash?(a.charged?650:550):(a.charged?700:600),200);
        if(a.secondary) {
            int slowOffset=CoopMode()?4200:(ZombieMode(GameMode()) || GameMode()==MODE_TRAINING)?4088:3976;
            FvSlowEnemy(e,DhProp(slowOffset,slowOffset==4088?2.0f:0.0f),DhProp(slowOffset+56,slowOffset==4088?130.0f:0.0f));
        }hit=true;flesh=true;
    });
    if(flesh)SfSound(owner,"weapons/dvhammer_slash_hit.wav");
    else if(hit)DhWallSound(a.weapon.priv); // hammer striking its planted pole
    else DhWallHit(owner,a.weapon.priv,eye,direction,range);
    if(a.secondary)DhSpawnPole(owner,direction);
}
static void __fastcall DhPrimary(void*,void*,void* weapon)
{
    void* owner=TmOwner(weapon);if(!owner || !Alive(owner))return;
    unsigned char* w=(unsigned char*)weapon;
    bool charged=F<int>(w,WPN_CLIP)>=DhProp(3360,100);
    bool smash=++F<int>(w,0x64)>=DhProp(784,5);if(smash)F<int>(w,0x64)=0;
    F<int>(w,0x238)=smash?1:0;
    auto player=PrivateOf(owner);if(player)((void(__fastcall*)(void*,void*,int))(*(void***)player)[139])(player,nullptr,5);
    if(g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,smash?(charged?8:3):(charged?7:2),0);
    SfSound(owner,smash?(charged?"weapons/dvhammer_slash2_b.wav":"weapons/dvhammer_slash2.wav"):(charged?"weapons/dvhammer_slash1_b.wav":"weapons/dvhammer_slash1.wav"));
    DhTimers(weapon,DhProp(616,0.9f),DhProp(672,0.4f),DhProp(728,1.8f));
    g_dhAttacks.push_back({FvId(owner),TmWeaponId(weapon),Now()+DhProp(840,0.55f),false,smash,charged});
}
static void __fastcall DhSecondary(void*,void*,void* weapon)
{
    unsigned char* w=(unsigned char*)weapon;int cost=(int)DhProp(3360,100);
    if(F<int>(w,WPN_CLIP)<cost)return;
    void* owner=TmOwner(weapon);if(!owner || !Alive(owner))return;
    auto player=PrivateOf(owner);if(player)((void(__fastcall*)(void*,void*,int))(*(void***)player)[139])(player,nullptr,5);
    if(g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,F<int>(w,WPN_CLIP)>=cost*2?9:10,0);
    SfSound(owner,"weapons/dvhammer_slash2_b.wav");DhGauge(weapon,F<int>(w,WPN_CLIP)-cost);
    F<float>(w,0x248)=Now()+DhProp(336,0.5f);
    DhTimers(weapon,DhProp(3136,0.9f),DhProp(3192,1),DhProp(3248,2.7f));
    g_dhAttacks.push_back({FvId(owner),TmWeaponId(weapon),Now()+DhProp(3304,0.8f),true,false,true});
}
static void DhFrame()
{
    if(!g_dhInstalled)return;
    for(int i=1;i<=32;++i){
        void* e=SfPlayerAt(i);if(!e || *(int*)e || !PrivateOf(e) || !Alive(e))continue;
        void* weapon=SfOwnedWeapon(e,[](void* w){if(F<int>((unsigned char*)w,0xe4)!=29)return false;int i=DhIndex(w);return i==83||i==121;});
        if(!weapon)continue;
        bool active=CustomActiveItem((unsigned char*)PrivateOf(e))==weapon;
        unsigned char* w=(unsigned char*)weapon;float interval=(std::max)(0.01f,DhProp(336,0.5f));
        if(F<float>(w,0x248)>Now()+interval*2 || F<float>(w,0x248)<=0)F<float>(w,0x248)=Now()+interval;
        if(Now()>=F<float>(w,0x248)){
            int ticks=(std::min)(100,1+(int)((Now()-F<float>(w,0x248))/interval));
            bool was=F<int>(w,0x1c0)!=0;DhGauge(weapon,F<int>(w,WPN_CLIP)+ticks*(int)DhProp(392,7));
            F<float>(w,0x248)=Now()+interval;
            if(active && !was && F<int>(w,0x1c0) && F<float>(w,0x134)<=((float(__cdecl*)())(0x10657cf0+g_mpDelta))())
                {if(g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,4,0);F<float>(w,0x144)=((float(__cdecl*)())(0x10657cf0+g_mpDelta))()+31.0f/30.0f;}
        }
    }
    for(size_t i=0;i<g_dhAttacks.size();){
        DhAttack a=g_dhAttacks[i];if(!DhActive(a)){g_dhAttacks.erase(g_dhAttacks.begin()+i);continue;}
        if(Now()<a.at){++i;continue;}g_dhAttacks.erase(g_dhAttacks.begin()+i);DhHit(a);
    }
    for(size_t i=0;i<g_dhPoles.size();){
        DhPole pole=g_dhPoles[i];
        if(!FvValid(pole.owner) || !Alive(pole.owner.edict) || !FvValid(pole.effect)){
            FvKillFx(pole.effect);g_dhPoles.erase(g_dhPoles.begin()+i);continue;}
        if(Now()<pole.until){++i;continue;}g_dhPoles.erase(g_dhPoles.begin()+i);FvKillFx(pole.effect);
        DhEffect(pole.at,"sprites/ef_dvhammer_explo.spr",1,V3{1,0,0},"weapons/dvhammer_skill_exp1.wav",30);
        ForEntitiesNear(pole.at,DhProp(5152,100),[&](void* e){
            if(SfDamageTarget(e,pole.owner.edict) && FvSight(pole.at+V3{0,0,16},e,pole.owner.edict))
                DhDamage(pole.owner.edict,e,DhMode(5208,20,2500,5400),pole.at,5376,0,0,200,300);
        });
    }
}
static void FixDemolitionHammer(DWORD delta)
{
    if(g_dhInstalled)return;
    const DWORD objects[2]={0x11c09958,0x11c0a038},tables[2]={0x118603fc,0x118608ac};
    for(int i=0;i<2;++i){
        DWORD* object=(DWORD*)(objects[i]+delta);DWORD* vt=(DWORD*)(tables[i]+delta);
        if(!Readable(object,8) || object[0]!=tables[i]+delta || !Readable(vt,sizeof(g_dhVtables[i])) || vt[7]!=0x10d5af30+delta || vt[8]!=0x10d5b1d0+delta)
            {Log("Demolition Hammer: unexpected helper %d; repair skipped",i);continue;}
        memcpy(g_dhVtables[i],vt,sizeof(g_dhVtables[i]));
        g_dhVtables[i][0]=(void*)DhHelperPrecache;g_dhVtables[i][2]=(void*)DhDeploy;g_dhVtables[i][4]=(void*)DhHolster;
        g_dhVtables[i][6]=(void*)DhIdle;g_dhVtables[i][7]=(void*)DhPrimary;g_dhVtables[i][8]=(void*)DhSecondary;
        InterlockedExchangePointer((PVOID volatile*)object,g_dhVtables[i]);g_dhInstalled=true;
    }
    Log("Demolition Hammer: safe deploy, recharge, swing/smash damage, charged slam and steel pole restored");
}
