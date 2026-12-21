// Thunder Flash I..VI. Shared native attacks only consume ammo / send events:
// the dedicated-server projectile constructors are absent from this mp.dll.
// V is CHuntGrenade (no suffix); native property objects retain every tier and
// VI modification value. Keep native charge phases, recharge and event effects.
static const DWORD HG_TABLES[6][2]={{0x118564cc,0x11855904},{0x1185681c,0x11855598},
    {0x11856b6c,0x11855210},{0x11856ebc,0x11854e50},{0x1185617c,0x11855c54},{0x1185720c,0x11854af4}};
static WeaponFn g_hgPrimary=nullptr,g_hgSecondary=nullptr,g_hgPost=nullptr;
static bool g_hgInstalled=false;
static std::string g_hgMap;
struct HgPlayer {FvIdentity owner,weapon;unsigned serial=0,played=0;int anim=-1;bool rightDown=false;};
struct HgShot
{
    FvIdentity owner,fx;int tier,type;V3 at,velocity;float last,until,explode=0;
    float damage,hitDamage,radius,slowTime,slowSpeed,scale,hitSize,afterWall,knock,seekAngle,expDelay;
    int penetration;bool walls,entered=false;std::vector<FvIdentity> hits;
};
static std::vector<HgPlayer> g_hgPlayers;
static std::vector<HgShot> g_hgShots;
static int HgTier(void* w)
{
    if (!w||!Readable(w,4))return -1;
    DWORD vt=*(DWORD*)w;
    for(int i=0;i<6;++i)for(int j=0;j<2;++j)if(vt==HG_TABLES[i][j]+g_mpDelta)return i;
    return -1;
}
static float HgProp(void* w,int offset,float fallback){return AcProp(w,offset,fallback);}
static float HgMode(void* w,int offset,float p,float z,float s){return AcMode(w,offset,p,z,s);}
static bool HgActive(const HgPlayer& s)
{
    return FvValid(s.owner)&&FvValid(s.weapon)&&Alive(s.owner.edict)&&
        CustomActiveItem((unsigned char*)s.owner.priv)==s.weapon.priv&&HgTier(s.weapon.priv)>=0;
}
static HgPlayer* HgState(void* w)
{
    if(HgTier(w)<0)return nullptr;void* owner=TmOwner(w);if(!owner||!Alive(owner))return nullptr;
    for(auto& s:g_hgPlayers)if(FvValid(s.weapon)&&s.weapon.priv==w)
    {
        if(!FvValid(s.owner)||s.owner.edict!=owner){s.owner=FvId(owner);s.anim=-1;s.played=s.serial;s.rightDown=false;}
        return &s;
    }
    g_hgPlayers.push_back({FvId(owner),TmWeaponId(w)});return &g_hgPlayers.back();
}
static void HgAnimate(HgPlayer& s,int seq)
{
    s.anim=seq;++s.serial;
    if(g_sendWeaponAnim)g_sendWeaponAnim(s.weapon.priv,nullptr,seq,0);
}
static const char* HgAsset(int tier,int type,bool explosion)
{
    if(explosion)return tier==5?(type?"sprites/ef_huntgrenade6_expB.spr":"sprites/ef_huntgrenade6_expA.spr")
        :(type?"sprites/ef_huntgrenade_expB.spr":"sprites/ef_huntgrenade_expA.spr");
    return tier==5?(type?"models/ef_huntgrenade6_MissileB.mdl":"sprites/ef_huntgrenade6_MissileA.spr")
        :(type?"models/ef_huntgrenade_MissileB.mdl":"sprites/ef_huntgrenade_MissileA.spr");
}
static void HgPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_hgInstalled)return;
    for(int tier:{0,5})for(int type:{0,1}){model(HgAsset(tier,type,false));model(HgAsset(tier,type,true));}
    for(const char* m:{"models/v_huntgrenade.mdl","models/p_huntgrenade.mdl","models/v_huntgrenade6.mdl","models/p_huntgrenade6.mdl"})model(m);
    for(const char* s:{"weapons/huntgrenade-1.wav","weapons/huntgrenade-2.wav","weapons/huntgrenade_shootA_exp.wav","weapons/huntgrenade_shootB_exp.wav"})sound(s);
    g_hgMap=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME));g_hgPlayers.clear();g_hgShots.clear();
}
static FvIdentity HgFx(V3 at,int tier,int type,bool explosion,float scale,float life)
{
    if(g_hgMap!=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME)))return {};
    size_t n=g_sfFx.size();SfFxSpawn(at,HgAsset(tier,type,explosion),nullptr,life);
    if(n==g_sfFx.size())return {};
    auto& fx=g_sfFx.back();auto v=Vars(fx.edict);
    F<int>(v,SF_EV_RENDERMODE)=5;F<float>(v,SF_EV_RENDERAMT)=255;
    for(int off:{0x154,0x158,0x15c})F<float>(v,off)=scale;
    if(!type||explosion){fx.start=Now();fx.fps=30;fx.frames=20;fx.loop=!explosion;}
    return FvId(fx.edict);
}
static void HgLaunch(void* w,int type)
{
    auto s=HgState(w);if(!s)return;int tier=HgTier(w);auto owner=s->owner.edict;
    V3 aim=J1Aim(owner),at=Eye(owner)+aim*20;
    HgShot shot;shot.owner=s->owner;shot.tier=tier;shot.type=type;shot.at=at;shot.last=Now();
    shot.velocity=aim*HgProp(w,type?2744:392,type?1600:800);
    shot.until=Now()+(type?HgMode(w,2576,1.5f,3,1.5f):HgProp(w,448,3));
    shot.damage=type?HgMode(w,3416,25,21800,4400):HgMode(w,504,60,22858,6200);
    shot.hitDamage=HgMode(w,3248,20,1500,1400);
    if(type==2){shot.damage*=3.f;shot.hitDamage*=3.f;}
    shot.radius=type?HgMode(w,3640,1,2.5f,3):HgMode(w,2016,2,4,2);shot.radius*=SF_METER;
    shot.slowTime=type?HgMode(w,3864,0,1,1):HgMode(w,1680,0,2,1);
    shot.slowSpeed=type?HgMode(w,4032,0,130,130):HgMode(w,1848,30,130,130);
    shot.scale=HgProp(w,type?4200:2184,1.5f);
    shot.hitSize=type?HgProp(w,3192,89)*.5f:16;
    shot.afterWall=HgProp(w,3136,1.5f);shot.walls=type&&HgProp(w,3080,1)>0;
    shot.penetration=(std::max)(1,(int)HgMode(w,2912,1,3,3));
    shot.knock=type?HgMode(w,4256,0,500,500):0;
    shot.seekAngle=HgProp(w,2352,9);
    shot.expDelay=HgProp(w,3808,.5f);
    shot.fx=HgFx(at,tier,type,false,type?1:HgProp(w,2240,.2f),shot.until-Now()+1);
    g_hgShots.push_back(shot);
}
static void __fastcall HgPrimary(void* w,void* edx)
{
    auto s=HgState(w);if(!s)return;auto p=(unsigned char*)w;auto v=Vars(s->owner.edict);
    int before=F<int>(p,0x160),type=(F<int>(v,SF_EV_BUTTON)&SF_IN_ATTACK2)?(F<int>(p,0x218)==3?2:1):0;
    if(type&&HgProp(w,2520,1)<=0){ImTimer(w,0x134,.2f);return;}
    g_hgPrimary(w,edx);
    if(F<int>(p,0x160)>=before)return;
    F<int>(p,0x1c0)=0;
    HgLaunch(w,type);
    if(!type){HgAnimate(*s,1);ImTimer(w,0x134,HgProp(w,2296,1.3f));ImTimer(w,0x13c,HgProp(w,2296,1.3f));ImTimer(w,0x144,1.04f);}
    else HgAnimate(*s,type==2?7:5);
}
static void __fastcall HgSecondary(void* w,void* edx)
{
    int tier=HgTier(w);if(tier==1||tier==2)return;
    if(HgProp(w,2520,1)<=0){ImTimer(w,0x13c,.2f);return;}
    auto s=HgState(w);if(!s)return;int old=F<int>((unsigned char*)w,0x218);
    g_hgSecondary(w,edx);int state=F<int>((unsigned char*)w,0x218);
    // Native client Think 02099620 reads m_iWeaponState (+1c0) for
    // charge loops and the range-limited Thunder Eye enemy outlines.
    F<int>((unsigned char*)w,0x1c0)=state;
    if(state!=old)HgAnimate(*s,state==1?3:state==2?4:6);
}
static void HgResetCharge(void* w)
{
    auto p=(unsigned char*)w;
    F<int>(p,0x218)=0;F<int>(p,0x1c0)=0;F<unsigned char>(p,0x224)=0;
    auto pev=F<unsigned char*>(p,8);if(pev)F<int>(pev,0x120)=0;
}
static bool HgShouldFireSecondary(bool tapOnly,int phase,bool right,bool wasRight)
{
    // II–III fire on the press edge; IV–VI fire on release at any charge level.
    return tapOnly ? right&&!wasRight : !right&&phase>0;
}
static void __fastcall HgPost(void* w,void* edx)
{
    auto s=HgState(w);if(!s){g_hgPost(w,edx);return;}auto p=(unsigned char*)w,v=Vars(s->owner.edict);
    int& buttons=F<int>(v,SF_EV_BUTTON);int saved=buttons&0x801;
    int tier=HgTier(w);if(tier==0){g_hgPost(w,edx);return;}
    bool tapOnly=tier<=2,right=(saved&SF_IN_ATTACK2)!=0,wasRight=s->rightDown;
    s->rightDown=right;
    __try{
        int phase=F<int>(p,0x218);
        if(tapOnly&&phase){HgResetCharge(w);HgAnimate(*s,0);phase=0;}
        if(HgShouldFireSecondary(tapOnly,phase,right,wasRight)){
            float time=((float(__cdecl*)())(0x10657cf0+g_mpDelta))();
            if(!F<int>(p,0x174)&&F<float>(p,0x134)<=time&&
               F<float>((unsigned char*)s->owner.priv,0x174)<=time){
                int clip=F<int>(p,0x160);buttons|=SF_IN_ATTACK2;
                HgPrimary(w,edx);
                if(F<int>(p,0x160)<clip)HgResetCharge(w);
            }
        }
        if(tapOnly){
            // Consume RMB throughout the hold so native charge never starts.
            if(right)buttons&=~0x801;
        }else if(right)buttons&=~1;
        else if(phase){
            if(F<int>(p,0x218)){HgResetCharge(w);HgAnimate(*s,0);}
            buttons&=~0x801;
        }
        g_hgPost(w,edx);
    }__finally{buttons=(buttons&~0x801)|saved;}
}
static float HgDistance(V3 at,V3 from,V3 to)
{
    V3 d=to-from,v=at-from;float square=d.x*d.x+d.y*d.y+d.z*d.z;
    float t=square>.001f?(v.x*d.x+v.y*d.y+v.z*d.z)/square:0;t=(std::max)(0.f,(std::min)(1.f,t));
    return Len(at-(from+d*t));
}
static void HgDamage(const HgShot& shot,void* enemy,float damage)
{
    if(!shot.type){FvDeal(enemy,shot.owner.edict,damage);return;}
    if(!FvValid(shot.owner)||!SfEnemy(enemy,shot.owner.edict)||damage<=0)return;
    auto target=FvId(enemy);
    void* rules=*(void**)(0x121cac30+g_mpDelta);
    auto table=rules&&Readable(rules,4)?*(void***)rules:nullptr;
    // The native floating-damage helper builds message 0xce and checks
    // target eligibility. Use its verified game-rules slot.
    const int slot=0x3f0/4;
    if(!target.priv||!shot.owner.priv||!table||!Readable(table+slot,4)||!table[slot]){
        FvDeal(enemy,shot.owner.edict,damage);return;
    }
    float before=F<float>(Vars(enemy),EV_HEALTH);
    // Suppress the automatic number for this hit. Publish the applied damage
    // ourselves once, so a piercing hit and its later explosion both report.
    FvDeal(enemy,shot.owner.edict,damage,true);
    if(!FvValid(target)||!FvValid(shot.owner))return;
    float dealt=before-(std::max)(0.f,F<float>(Vars(enemy),EV_HEALTH));
    if(dealt<=0)return;
    SfDmgInfo info;SfFillDmgInfo(info);
    int bits=0x1000000;
    using SendDamage=void(__fastcall*)(void*,void*,void*,void*,float,int*,SfDmgInfo*);
    ((SendDamage)table[slot])(rules,nullptr,shot.owner.priv,target.priv,dealt,&bits,&info);
}
static void HgExplode(HgShot& shot)
{
    FvKillFx(shot.fx);HgFx(shot.at,shot.tier,shot.type,true,shot.scale,20.f/30);
    SfFxSpawn(shot.at,nullptr,shot.type?"weapons/huntgrenade_shootB_exp.wav":"weapons/huntgrenade_shootA_exp.wav",.7f);
    ForEntitiesNear(shot.at,shot.radius,[&](void* enemy){
        if(!SfEnemy(enemy,shot.owner.edict)||(!shot.walls&&!FvSight(shot.at,enemy,shot.owner.edict)))return;
        HgDamage(shot,enemy,shot.damage);
        if(Alive(enemy)){FvSlowEnemy(enemy,shot.slowTime,shot.slowSpeed);if(shot.knock>0)SfKnock(enemy,shot.at,shot.knock,0);}
    });
}
static void HgFrame()
{
    for(size_t i=0;i<g_hgPlayers.size();)
    {
        auto& s=g_hgPlayers[i];if(!FvValid(s.owner)||!FvValid(s.weapon)||!Alive(s.owner.edict)||TmOwner(s.weapon.priv)!=s.owner.edict){g_hgPlayers.erase(g_hgPlayers.begin()+i);continue;}
        // Native one-second guard prevents double charging when OnFrame also runs.
        ((void(__fastcall*)(void*,void*,int))(0x10cf55f0+g_mpDelta))(s.weapon.priv,nullptr,0);
        if(!HgActive(s)){s.rightDown=(F<int>(Vars(s.owner.edict),SF_EV_BUTTON)&SF_IN_ATTACK2)!=0;F<int>((unsigned char*)s.weapon.priv,0x218)=0;F<int>((unsigned char*)s.weapon.priv,0x1c0)=0;F<unsigned char>((unsigned char*)s.weapon.priv,0x224)=0;}
        ++i;
    }
    for(size_t i=0;i<g_hgShots.size();)
    {
        auto& shot=g_hgShots[i];float now=Now();
        if(!FvValid(shot.owner)||!Alive(shot.owner.edict)){FvKillFx(shot.fx);g_hgShots.erase(g_hgShots.begin()+i);continue;}
        if(shot.explode){if(now>=shot.explode){HgExplode(shot);g_hgShots.erase(g_hgShots.begin()+i);continue;}++i;continue;}
        float dt=(std::max)(0.f,(std::min)(.1f,now-shot.last));shot.last=now;
        // Sweep every simulation step; fast missiles cannot skip enemies.
        V3 from=shot.at,to=from+shot.velocity*dt;
        if(!shot.type&&shot.tier>0)
        {
            void* best=nullptr;float closest=1e9f,speed=Len(shot.velocity);
            ForEntitiesNear(from,speed*(shot.until-now),[&](void* enemy){
                if(!SfEnemy(enemy,shot.owner.edict)||!FvSight(from,enemy,shot.owner.edict))return;
                V3 d=Center(enemy)-from;float n=Len(d);
                if(n<closest&&n>.001f&&speed>.001f&&(d.x*shot.velocity.x+d.y*shot.velocity.y+d.z*shot.velocity.z)/(n*speed)>=cosf(shot.seekAngle/RAD)){best=enemy;closest=n;}
            });
            if(best){V3 d=Center(best)-from;shot.velocity=d*(speed/(std::max)(.001f,Len(d)));to=from+shot.velocity*dt;}
        }
        TraceResult tr;Trace(from,to,shot.owner.edict,1,tr);bool wall=tr.flFraction<1||tr.fStartSolid||tr.fAllSolid;
        if(wall&&!shot.walls)to=Vec(tr.vecEndPos);
        if(wall&&shot.walls&&!shot.entered){shot.entered=true;shot.until=(std::min)(shot.until,now+shot.afterWall);}
        bool hit=false;std::vector<std::pair<float,void*>> candidates;
        ForEntitiesNear((from+to)*.5f,Len(to-from)*.5f+shot.hitSize+40,[&](void* enemy){
            if(!SfEnemy(enemy,shot.owner.edict)||HgDistance(Center(enemy),from,to)>shot.hitSize+16)return;
            for(auto& id:shot.hits)if(FvValid(id)&&id.edict==enemy)return;
            if(!shot.walls&&!FvSight(from,enemy,shot.owner.edict))return;
            candidates.push_back({Len(Center(enemy)-from),enemy});
        });
        std::sort(candidates.begin(),candidates.end(),[](const std::pair<float,void*>& a,const std::pair<float,void*>& b){return a.first<b.first;});
        for(auto& candidate:candidates)
        {
            void* enemy=candidate.second;
            shot.hits.push_back(FvId(enemy));hit=true;
            if(shot.type)HgDamage(shot,enemy,shot.hitDamage);
            if(!shot.type||(int)shot.hits.size()>=shot.penetration)
            {
                V3 travel=to-from,d=Center(enemy)-from;float square=travel.x*travel.x+travel.y*travel.y+travel.z*travel.z;
                float t=square>.001f?(d.x*travel.x+d.y*travel.y+d.z*travel.z)/square:0;
                to=from+travel*(std::max)(0.f,(std::min)(1.f,t));break;
            }
        }
        shot.at=to;PhMove(shot.fx,to);
        if(FvValid(shot.fx)&&shot.type){auto v=Vars(shot.fx.edict);F<float>(v,EV_ANGLES)=-PitchOf(shot.velocity);F<float>(v,EV_ANGLES+4)=atan2f(shot.velocity.y,shot.velocity.x)*RAD;}
        if(now>=shot.until||(wall&&!shot.walls)||(!shot.type&&hit)||(shot.type&&(int)shot.hits.size()>=shot.penetration))
        {
            if(shot.type){shot.explode=now+(std::max)(.001f,shot.expDelay);FvKillFx(shot.fx);}
            else{HgExplode(shot);g_hgShots.erase(g_hgShots.begin()+i);continue;}
        }
        ++i;
    }
}
static void FixThunderFlash(DWORD delta)
{
    if(g_hgInstalled)return;int count=0;
    for(auto& pair:HG_TABLES)for(DWORD a:pair)
    {
        auto vt=(void**)(a+delta);if(!Readable(vt,209*4)||vt[167]!=(void*)(0x10cf5100+delta)||vt[168]!=(void*)(0x10cf53e0+delta)||vt[111]!=(void*)(0x10b6e160+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,58*4,PAGE_READWRITE,&old))continue;
        g_hgPrimary=(WeaponFn)vt[167];g_hgSecondary=(WeaponFn)vt[168];g_hgPost=(WeaponFn)vt[111];
        vt[167]=(void*)HgPrimary;vt[168]=(void*)HgSecondary;vt[111]=(void*)HgPost;VirtualProtect(vt+111,58*4,old,&old);++count;
    }
    g_hgInstalled=count>0;Log("Thunder Flash I-VI: projectile attacks, II–III tap-only and IV–VI charged and uncharged release on %d tables; charged damage x3 and native overhead hit numbers",count);
}
static WeaponFn g_hgcThink=nullptr,g_hgcSecondary=nullptr,g_hgcPost=nullptr,g_hgcPrimary=nullptr;static DWORD g_hgcDelta=0;
static void* g_hgcTapWeapon=nullptr;
static bool g_hgcTapHeld=false;
static bool HgClientTapOnly(void* w)
{
    DWORD table=*(DWORD*)w;
    // Client RTTI: CHuntGrenade2 / CHuntGrenade3 and their template tables.
    return table==0x3009d04+g_hgcDelta||table==0x3008c2c+g_hgcDelta||
        table==0x300a054+g_hgcDelta||table==0x30088dc+g_hgcDelta;
}
static void __fastcall HgClientSecondary(void* w,void* edx)
{
    // Tier I has no secondary. II–III use the tap handler without native charge.
    if(F<int>((unsigned char*)w,0xe4)==710||HgClientTapOnly(w))return;
    g_hgcSecondary(w,edx);
}
static void __fastcall HgClientPost(void* w,void* edx)
{
    auto p=(unsigned char*)w;
    auto owner=F<unsigned char*>(p,0xd0);auto v=owner?F<unsigned char*>(owner,8):nullptr;
    if(g_hgcTapWeapon!=w){g_hgcTapWeapon=w;g_hgcTapHeld=false;}
    if(!v||F<int>(p,0xe4)==710){g_hgcPost(w,edx);return;}
    int& buttons=F<int>(v,SF_EV_BUTTON);int saved=buttons&0x801;
    bool tapOnly=HgClientTapOnly(w),right=(saved&SF_IN_ATTACK2)!=0,wasRight=g_hgcTapHeld;
    g_hgcTapHeld=right;
    __try{
        int phase=F<int>(p,0x218);
        if(tapOnly&&phase){HgResetCharge(w);phase=0;}
        if(HgShouldFireSecondary(tapOnly,phase,right,wasRight)){
            float time=((float(__cdecl*)())(0x2a29330+g_hgcDelta))();
            if(!F<int>(p,0x174)&&F<float>(p,0x134)<=time&&(!tapOnly||F<float>(owner,0x174)<=0)){
                buttons|=SF_IN_ATTACK2;
                g_hgcPrimary(w,edx);
                HgResetCharge(w);
            }
        }
        if(tapOnly){if(right)buttons&=~0x801;}
        else if(right)buttons&=~1;
        else if(phase){HgResetCharge(w);buttons&=~0x801;}
        g_hgcPost(w,edx);
    }__finally{buttons=(buttons&~0x801)|saved;}
}
static void __fastcall HgClientThink(void* w,void* edx)
{
    HgPlayer* state=nullptr;
    CqcEntityFn local=*(CqcEntityFn*)(0x3a83a68+g_hgcDelta);auto entity=local?local():nullptr;int index=entity?F<int>(entity,0):0;
    for(auto& s:g_hgPlayers)if(HgActive(s)&&SfIndex(s.owner.edict)==index&&F<int>((unsigned char*)w,0xe4)==F<int>((unsigned char*)s.weapon.priv,0xe4)){state=&s;break;}
    if(state)
    {
        auto server=(unsigned char*)state->weapon.priv,client=(unsigned char*)w;
        for(int off:{0x160,0x168,0x1c0,0x218})F<int>(client,off)=F<int>(server,off);
        F<float>(client,0x238)=F<float>(server,0x238);F<unsigned char>(client,0x224)=F<unsigned char>(server,0x224);
    }
    g_hgcThink(w,edx);
    if(state&&state->serial!=state->played)
    {
        int phase=F<int>((unsigned char*)state->weapon.priv,0x218),body=phase>=3?2:phase?1:0;
        ((void(__cdecl*)(int,int,int,int,float))(0x2a29180+g_hgcDelta))(state->anim,F<int>((unsigned char*)w,0xe4),body,1,0);
        state->played=state->serial;
    }
}
static void FixThunderFlashClient(HMODULE client)
{
    DWORD delta=(DWORD)client-0x1900000;if(g_hgcThink&&g_hgcDelta==delta)return;int count=0;
    for(DWORD a:{0x3009664UL,0x30099b4UL,0x3009d04UL,0x300a054UL,0x300a3a4UL,0x300a6f4UL,0x30092ccUL,0x3008f7cUL,0x3008c2cUL,0x30088dcUL,0x300858cUL,0x30081a4UL})
    {
        auto vt=(void**)(a+delta);if(!Readable(vt,169*4)||vt[147]!=(void*)(0x2099620+delta))continue;
        if(vt[111]!=(void*)(0x2099360+delta)||vt[167]!=(void*)(0x2099020+delta)||vt[168]!=(void*)(0x2099150+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,58*4,PAGE_READWRITE,&old))continue;
        g_hgcDelta=delta;g_hgcPost=(WeaponFn)vt[111];g_hgcPrimary=(WeaponFn)vt[167];g_hgcThink=(WeaponFn)vt[147];g_hgcSecondary=(WeaponFn)vt[168];
        vt[111]=(void*)HgClientPost;vt[147]=(void*)HgClientThink;vt[168]=(void*)HgClientSecondary;VirtualProtect(vt+111,58*4,old,&old);++count;
    }
    Log("Thunder Flash: native client charge vision/ammo state and confirmed animations synchronized on %d tables",count);
}
