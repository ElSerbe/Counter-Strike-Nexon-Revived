// Ice Cream Blade, knife 93. IDA: helper 11c1f3a8 / vtable 1186c830.
// Deploy, idle and hit callbacks are shells. Keep the native property object
// and alternating slash animation/sound callback 10e26d70. This is not the
// Runebreaker's charge attack: RMB detonates the ice cream applied by LMB.
static const DWORD IC_HELPER=0x11c1f3a8, IC_VTABLE=0x1186c830;
static bool g_icInstalled=false;
static void* g_icVtable[37];
static std::string g_icMap;
struct IcSwing { FvIdentity owner,weapon; float at; bool secondary; };
struct IcMark
{
    FvIdentity owner,weapon,target,fx;
    int count; float until,tick;
};
static std::vector<IcSwing> g_icSwings;
static std::vector<IcMark> g_icMarks;

static float IcProp(int offset,float fallback,int index=0)
{
    auto p=*(unsigned char**)(IC_HELPER+g_mpDelta+4);
    if (!p || !Readable(p+offset,0x24)) return fallback;
    auto begin=F<float*>(p+offset,0x1c),end=F<float*>(p+offset,0x20);
    if (!begin || (DWORD)end<(DWORD)begin || index<0 ||
        (DWORD)end-(DWORD)begin<4u*(index+1) || !Readable(begin+index,4)) return fallback;
    float v=begin[index]; return v==v ? v : fallback;
}
static int IcModeOffset(int p,int z,int s)
{
    return CoopMode() ? s : (ZombieMode(GameMode()) || GameMode()==MODE_TRAINING) ? z : p;
}
static float IcMode(int p,int z,int s,float pv,float zv,float sv,int index=0)
{
    int off=IcModeOffset(p,z,s);
    return IcProp(off,off==s ? sv : off==z ? zv : pv,index);
}
static void IcPrecache(PrecacheFn model,PrecacheFn sound)
{
    if (!g_icInstalled) return;
    model("models/v_y25s1runeblade.mdl");model("models/p_y25s1runeblade.mdl");
    model("sprites/ef_y25s1runeblade_hit.spr");
    model("sprites/ef_y25s1runeblade_explo1.spr");model("sprites/ef_y25s1runeblade_explo2.spr");
    sound("weapons/y25s1runeblade_wall.wav");sound("weapons/y25s1runeblade_draw.wav");
    sound("weapons/y25s1runeblade_slash1.wav");sound("weapons/y25s1runeblade_slash2.wav");
    sound("weapons/y25s1runeblade_fx1.wav");sound("weapons/y25s1runeblade_fx2.wav");
    sound("weapons/y25s1runeblade_exp1.wav");sound("weapons/y25s1runeblade_exp2.wav");
    sound("weapons/y25s1runeblade_exp_fx.wav");sound("weapons/y25s1runeblade_bmode.wav");
    g_icMap=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME));
    g_icSwings.clear();g_icMarks.clear();
}
static bool IcActive(const IcSwing& swing)
{
    if (!FvValid(swing.owner) || !FvValid(swing.weapon) || !Alive(swing.owner.edict)) return false;
    return CustomActiveItem((unsigned char*)swing.owner.priv)==swing.weapon.priv &&
        ((int(__cdecl*)(void*))(0x110974b0+g_mpDelta))(swing.weapon.priv)==93;
}
static void IcCancel(void* weapon)
{
    g_icSwings.erase(std::remove_if(g_icSwings.begin(),g_icSwings.end(),
        [&](const IcSwing& s){return s.weapon.priv==weapon;}),g_icSwings.end());
}
static int __fastcall IcDeploy(void* helper,void*,void* weapon)
{
    KnifeRunSpeed(helper,weapon,56);
    IcCancel(weapon);
    F<int>((unsigned char*)weapon,0x64)=0;
    F<int>((unsigned char*)weapon,0x1c0)=0;
    typedef int(__fastcall* Fn)(void*,void*,const char*,const char*,int,const char*,int,float,float);
    return ((Fn)(0x11524130+g_mpDelta))(weapon,nullptr,"models/v_y25s1runeblade.mdl",
        "models/p_y25s1runeblade.mdl",1,"knife",0,IcProp(224,0.75f),1.0f);
}
static int __fastcall IcHolster(void*,void*,void* weapon){IcCancel(weapon);return 1;}
static int __fastcall IcIdle(void*,void*,void* weapon)
{
    float now=((float(__cdecl*)())(0x10657cf0+g_mpDelta))();
    if (F<float>((unsigned char*)weapon,0x144)<=now)
    {
        if (g_sendWeaponAnim) g_sendWeaponAnim(weapon,nullptr,0,0);
        ImTimer(weapon,0x144,4.0f);
    }
    return 1;
}
static FvIdentity IcSprite(V3 at,const char* asset,float life,float scale,bool loop)
{
    if (g_icMap!=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME))) return {};
    size_t before=g_sfFx.size();SfFxSpawn(at,asset,nullptr,life);
    if (before==g_sfFx.size()) return {};
    auto& fx=g_sfFx.back();fx.start=Now();fx.fps=30;fx.frames=30;fx.loop=loop;
    auto v=Vars(fx.edict);F<int>(v,SF_EV_RENDERMODE)=5;F<float>(v,SF_EV_RENDERAMT)=255;
    F<float>(v,SF_EV_SCALE)=scale;
    F<float>(v,SF_EV_SCALE+4)=scale;F<float>(v,SF_EV_SCALE+8)=scale;
    return FvId(fx.edict);
}
static V3 IcMarkPosition(void* target)
{
    return (SfActor(target)?Origin(target):Center(target))+V3{0,0,IcProp(3752,40)};
}
static void IcApplyMark(void* owner,void* target,const FvIdentity& weapon)
{
    IcMark* mark=nullptr;
    for (auto& m:g_icMarks)
        if (FvValid(m.owner)&&FvValid(m.target)&&m.owner.edict==owner&&m.target.edict==target)
        {mark=&m;break;}
    float duration=IcMode(952,1008,1064,1,5,5);
    if (mark && Now()>mark->until)
    {
        mark->count=0;
        mark->tick=Now()+IcMode(1120,1176,1232,1,5,5);
    }
    if (!mark)
    {
        g_icMarks.push_back({FvId(owner),weapon,FvId(target),{},0,0,Now()+IcMode(1120,1176,1232,1,5,5)});
        mark=&g_icMarks.back();
    }
    mark->count=(std::min)(mark->count+1,(int)IcMode(784,840,896,1,5,5));
    mark->until=Now()+duration;
    FvKillFx(mark->fx);
    mark->fx=IcSprite(IcMarkPosition(target),"sprites/ef_y25s1runeblade_hit.spr",duration,IcProp(3808,0.8f),true);
    SfSound(target,mark->count>=5 ? "weapons/y25s1runeblade_fx2.wav" : "weapons/y25s1runeblade_fx1.wav");
}
static void __fastcall IcPrimary(void* self,void*,void* weapon)
{
    void* owner=TmOwner(weapon);if (!owner || !Alive(owner)) return;
    ((TmHelperFn)(0x10e26d70+g_mpDelta))(self,nullptr,weapon);
    IcCancel(weapon);
    g_icSwings.push_back({FvId(owner),TmWeaponId(weapon),Now()+IcProp(280,0.12f),false});
}
static void __fastcall IcSecondary(void* self,void*,void* weapon)
{
    void* owner=TmOwner(weapon);if (!owner || !Alive(owner)) return;
    ((TmHelperFn)(0x10e26ef0+g_mpDelta))(self,nullptr,weapon);
    if (g_sendWeaponAnim) g_sendWeaponAnim(weapon,nullptr,4,0);
    auto player=F<unsigned char*>((unsigned char*)weapon,WPN_PLAYER);
    ((void(__fastcall*)(void*,void*,int))(*(void***)player)[139])(player,nullptr,5);
    IcCancel(weapon);
    g_icSwings.push_back({FvId(owner),TmWeaponId(weapon),Now()+IcProp(2632,0.35f),true});
}
static float IcExplosionDamage(int stacks)
{
    static const float z[]={0,500,1000,2000,4000,11000},s[]={0,2000,2500,3000,4500,6500};
    stacks=(std::max)(0,(std::min)(5,stacks));
    return IcMode(2912,2968,3024,stacks ? 30.0f : 0.0f,z[stacks],s[stacks],stacks);
}
static void IcHit(const IcSwing& swing)
{
    void* owner=swing.owner.edict;
    if (swing.secondary)
    {
        for (size_t i=0;i<g_icMarks.size();)
        {
            IcMark mark=g_icMarks[i];
            if (mark.owner.edict!=owner || !FvValid(mark.owner)) {++i;continue;}
            g_icMarks.erase(g_icMarks.begin()+i);FvKillFx(mark.fx);
            if (!FvValid(mark.target) || !SfDamageTarget(mark.target.edict,owner) || Now()>mark.until) continue;
            void* target=mark.target.edict;
            V3 at=Origin(target);
            IcSprite(at,"sprites/ef_y25s1runeblade_explo1.spr",1,IcProp(3864,0.9f),false);
            IcSprite(at,"sprites/ef_y25s1runeblade_explo2.spr",1,IcProp(3864,0.9f),false);
            SfSound(target,mark.count>=5 ? "weapons/y25s1runeblade_exp2.wav" : "weapons/y25s1runeblade_exp1.wav");
            FvDeal(target,owner,IcExplosionDamage(mark.count),false,swing.weapon.priv);
            if (Alive(target)) SfKnock(target,Origin(owner),IcMode(3080,3136,3192,0,500,0),IcMode(3248,3304,3360,0,190,0));
        }
        return;
    }
    V3 eye=Eye(owner),aim=J1Aim(owner);bool hit=false;
    float range=IcProp(112,165),angle=IcProp(168,165);
    ForEntitiesNear(eye,range,[&](void* enemy){
        if (!SfDamageTarget(enemy,owner) || !TmInSwing(eye,aim,SfDamagePoint(enemy,eye,owner),range,angle) || !FvSight(eye,enemy,owner)) return;
        float damage=IcMode(560,616,672,63,1000,3400);
        V3 d=Center(enemy)-eye;float length=Len(d);
        auto v=Vars(enemy);float yaw=F<float>(v,(F<int>(v,EV_FLAGS)&FL_CLIENT)?EV_VANGLE+4:EV_ANGLES+4)/RAD;
        if (SfActor(enemy) && length>0 && (d.x*cosf(yaw)+d.y*sinf(yaw))/length>0.8f) damage*=IcProp(728,3);
        FvDeal(enemy,owner,damage,false,swing.weapon.priv);hit=true;
        if (Alive(enemy))
        {
            IcApplyMark(owner,enemy,swing.weapon);
            FvSlowEnemy(enemy,IcMode(2296,2352,2408,0,1,1),IcMode(2464,2520,2576,0,140,150));
        }
    });
    if (hit)
    {
        ImTimer(swing.weapon.priv,0x134,IcProp(336,0.45f)-IcProp(280,0.12f));
        ImTimer(swing.weapon.priv,0x13c,IcProp(392,0.47f)-IcProp(280,0.12f));
    }
    else
    {
        TraceResult tr;Trace(eye,eye+aim*range,owner,1,tr);
        if (tr.flFraction<1) SfSound(owner,"weapons/y25s1runeblade_wall.wav");
    }
}
static void IcFrame()
{
    for (size_t i=0;i<g_icSwings.size();)
    {
        auto swing=g_icSwings[i];
        if (!IcActive(swing)) {g_icSwings.erase(g_icSwings.begin()+i);continue;}
        if (Now()<swing.at) {++i;continue;}
        g_icSwings.erase(g_icSwings.begin()+i);IcHit(swing);
    }
    for (size_t i=0;i<g_icMarks.size();)
    {
        auto& mark=g_icMarks[i];
        if (!FvValid(mark.owner)||!FvValid(mark.target)||!Alive(mark.owner.edict)||!SfDamageTarget(mark.target.edict,mark.owner.edict))
        {FvKillFx(mark.fx);g_icMarks.erase(g_icMarks.begin()+i);continue;}
        if (FvValid(mark.fx)) PhMove(mark.fx,IcMarkPosition(mark.target.edict));
        if (Now()>=mark.tick && mark.tick<=mark.until)
        {
            static const float z[]={0,250,300,400,500,600},s[]={0,250,300,350,400,450};
            int count=(std::max)(0,(std::min)(5,mark.count));
            FvDeal(mark.target.edict,mark.owner.edict,IcMode(1288,1344,1400,count?10.0f:0.0f,z[count],s[count],count),false,FvValid(mark.weapon)?mark.weapon.priv:nullptr);
            mark.tick=Now()+(std::max)(0.05f,IcMode(1120,1176,1232,1,5,5));
        }
        if (Now()>mark.until)
        {FvKillFx(mark.fx);g_icMarks.erase(g_icMarks.begin()+i);continue;}
        ++i;
    }
}
static void FixIceCreamBlade(DWORD delta)
{
    if (g_icInstalled) return;
    auto obj=(DWORD*)(IC_HELPER+delta);auto vt=(DWORD*)(IC_VTABLE+delta);
    if (!Readable(obj,8)||obj[0]!=IC_VTABLE+delta||!Readable(vt,sizeof(g_icVtable))||
        vt[2]!=MP_KNIFE_STUB_DEPLOY+delta||vt[7]!=0x10e26d70+delta||vt[8]!=0x10e26ef0+delta)
    {Log("Ice Cream Blade: unexpected helper; repair skipped");return;}
    memcpy(g_icVtable,vt,sizeof(g_icVtable));
    g_icVtable[2]=(void*)IcDeploy;g_icVtable[4]=(void*)IcHolster;g_icVtable[6]=(void*)IcIdle;
    g_icVtable[7]=(void*)IcPrimary;g_icVtable[8]=(void*)IcSecondary;
    InterlockedExchangePointer((PVOID volatile*)obj,g_icVtable);g_icInstalled=true;
    Log("Ice Cream Blade: deploy, slashes, ice-cream stacks and Marshmallow detonation restored");
}
