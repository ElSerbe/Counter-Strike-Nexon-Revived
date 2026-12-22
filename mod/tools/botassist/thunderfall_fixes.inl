// Thunderfall: direct IDA CASUSAS12 tables and ASUSAS12_prop, supplied review.
// Keep native shotgun, cast animation, timers and ammo recharge. The surviving
// secondary spends ammo but omits its projectile/impact/strike factories.
static const DWORD ASU_TABLES[]={0x11819624,0x1181996c};
static WeaponFn g_asuPrimary=nullptr,g_asuSecondary=nullptr;
struct AsuUser {FvIdentity owner,weapon;};
struct AsuBall {FvIdentity owner,weapon,effect;V3 at={},velocity={};float last=0,end=0;};
struct AsuStorm {FvIdentity owner,weapon;V3 at={};float next=0;int left=0,pulse=0;unsigned seed=1;};
static std::vector<AsuUser> g_asuUsers;
static std::vector<AsuBall> g_asuBalls;
static std::vector<AsuStorm> g_asuStorms;
static bool AsuWeapon(void* w)
{return w&&Readable(w,0x220)&&(*(DWORD*)w==ASU_TABLES[0]+g_mpDelta||*(DWORD*)w==ASU_TABLES[1]+g_mpDelta);}
static bool AsuOwns(const FvIdentity& owner,const FvIdentity& weapon)
{return FvValid(owner)&&FvValid(weapon)&&Alive(owner.edict)&&AsuWeapon(weapon.priv)&&TmOwner(weapon.priv)==owner.edict;}
static bool AsuActive(const AsuUser& s)
{void* w=nullptr;if(!AsuOwns(s.owner,s.weapon))return false;SfActiveClass(s.owner.edict,&w);return w==s.weapon.priv;}
static AsuUser* AsuState(void* w)
{
    if(!AsuWeapon(w))return nullptr;void* owner=TmOwner(w);if(!owner||!Alive(owner))return nullptr;
    for(auto& s:g_asuUsers)if(s.weapon.priv==w&&AsuOwns(s.owner,s.weapon))return &s;
    AsuUser s={FvId(owner),TmWeaponId(w)};g_asuUsers.push_back(s);return &g_asuUsers.back();
}
static float AsuMode(void* w,int off,float normal,float zombie,float scenario)
{return CoopMode()?SfProp(w,off+112,scenario):(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?SfProp(w,off+56,zombie):SfProp(w,off,normal);}
static FvIdentity AsuFx(V3 at,const char* model,float scale,float life,int frames,bool loop=false)
{
    if(g_sfFx.size()>=384)return {};size_t before=g_sfFx.size();SfFxSpawn(at,model,nullptr,life);
    if(before==g_sfFx.size())return {};auto& f=g_sfFx.back();auto v=Vars(f.edict);
    // Original effect models already carry additive material flags; DDS sprites
    // have black backgrounds and need additive entity blending.
    F<int>(v,SF_EV_RENDERMODE)=strstr(model,".spr")?5:0;F<float>(v,SF_EV_RENDERAMT)=255;
    for(int o:{0x154,0x158,0x15c})F<float>(v,o)=scale;
    F<int>(v,SF_EV_SEQUENCE)=0;F<float>(v,SF_EV_FRAMERATE)=0;
    f.start=Now();f.fps=30;f.frames=frames;f.loop=loop;return FvId(f.edict);
}
static void AsuSound(V3 at,const char* sound,float life)
{if(g_sfFx.size()<384)SfFxSpawn(at,nullptr,sound,life);}
static bool AsuInCylinder(void* e,V3 at,float radius,float height)
{V3 d=Center(e)-at;return d.x*d.x+d.y*d.y<=radius*radius&&fabsf(d.z)<=height;}
static void AsuDamage(void* e,void* owner,float damage, void* weapon)
{
    if(damage<=0||!SfDamageTarget(e,owner))return;if(SfObstacle(e,owner)){SfHurt(e,owner,damage,2);return;}float before=F<float>(Vars(e),EV_HEALTH);
    DhBlood(e,owner,damage);FvDeal(e,owner,damage,false,weapon);
    if(F<float>(Vars(e),EV_HEALTH)<before)SboNativeHit(owner);
}
static void AsuArea(const AsuUser& s,V3 at,float radius,float height,float damage,float duration,float speed)
{
    ForEntitiesNear(at,sqrtf(radius*radius+height*height)+128,[&](void* e){
        if(!SfDamageTarget(e,s.owner.edict)||!AsuInCylinder(e,at,radius,height)||!FvSight(at,e,s.owner.edict))return;
        AsuDamage(e,s.owner.edict,damage,s.weapon.priv);if(Alive(e)&&duration>0&&speed>0)FvSlowEnemy(e,duration,speed);
    });
}
static void __fastcall AsuPrimary(void* w,void* edx)
{
    auto s=AsuState(w);if(!s||!AsuActive(*s))return;
    struct Before {FvIdentity entity;float hp;};std::vector<Before> before;
    int threshold=(int)AsuMode(w,392,0,5,5),clip=F<int>((unsigned char*)w,0x160);
    if(threshold>0)ForEntitiesNear(Eye(s->owner.edict),SfProp(w,1456,7000)+128,[&](void* e){
        if(SfDamageTarget(e,s->owner.edict))before.push_back({FvId(e),F<float>(Vars(e),EV_HEALTH)});
    });
    g_asuPrimary(w,edx);
    if(threshold<=0||F<int>((unsigned char*)w,0x160)!=clip-1)return;
    void* target=nullptr;float nearest=1e9f;
    for(auto& b:before)if(FvValid(b.entity)&&F<float>(Vars(b.entity.edict),EV_HEALTH)<b.hp){
        float d=Len(Center(b.entity.edict)-Eye(s->owner.edict));if(d<nearest){nearest=d;target=b.entity.edict;}
    }
    if(!target)return;
    // Count successful trigger pulls, not eight individual pellets. Native
    // holster/deploy resets this same counter. Reference procs at40->35->30.
    int& count=F<int>((unsigned char*)w,0x218);if(++count<threshold)return;count=0;
    V3 at=Center(target);AsuFx(at,"models/ef_asusas12_ball01.mdl",1,31/30.f,31);
    AsuSound(at,"weapons/asusas12_exp1.wav",2.4f);
    float radius=AsuMode(w,1232,0,8,8)*SF_METER;
    AsuArea(*s,at,radius,radius,AsuMode(w,224,0,7990,6400),AsuMode(w,896,0,1.5f,0),AsuMode(w,1064,0,120,0));
    float force=AsuMode(w,560,0,1500,0),up=AsuMode(w,728,0,150,0);
    if(force>0||up>0)ForEntitiesNear(at,radius+128,[&](void* e){
        if(SfEnemy(e,s->owner.edict)&&RvInRadius(e,at,radius)&&FvSight(at,e,s->owner.edict))SfKnock(e,Eye(s->owner.edict),force,up);
    });
}
static void AsuExplode(AsuBall& b)
{
    void* w=b.weapon.priv;FvKillFx(b.effect);b.effect={};
    float scale=SfProp(w,2856,.8f);
    AsuFx(b.at,"sprites/ef_asusas12_Bhit.spr",scale,17/30.f,17);
    V3 ground=b.at;TmFloor(b.at,b.owner.edict,ground);
    AsuFx(ground,"models/ef_asusas12_Hit02.mdl",scale,41/30.f,41);
    AsuSound(b.at,"weapons/asusas12-2_exp.wav",4.3f);
    AsuArea({b.owner,b.weapon},b.at,AsuMode(w,2464,8,8,8)*SF_METER,SfProp(w,2632,5)*SF_METER,
        AsuMode(w,2688,2,3068,3900),AsuMode(w,3080,0,1.5f,0),AsuMode(w,2912,0,100,0));
    AsuStorm storm;storm.owner=b.owner;storm.weapon=b.weapon;storm.at=b.at;
    storm.seed=(unsigned)(Now()*1000.f)^(unsigned)SfIndex(b.owner.edict)*2654435761u;
    storm.next=Now()+(std::max)(.01f,SfProp(w,3416,.3f));
    storm.left=(std::max)(0,(std::min)(32,(int)AsuMode(w,3248,7,7,7)));g_asuStorms.push_back(storm);
}
static bool AsuStep(AsuBall& b,float dt)
{
    void* w=b.weapon.priv;V3 end=b.at+b.velocity*dt,delta=end-b.at;
    TraceResult tr={};Trace(b.at,end,b.owner.edict,0,tr);
    float best=tr.flFraction,size=(std::max)(0.f,SfProp(w,2296,20));
    float length2=delta.x*delta.x+delta.y*delta.y+delta.z*delta.z;bool hit=tr.flFraction<1||tr.fStartSolid||tr.fAllSolid;
    // Swept authored projectile size catches grazing players without tunneling
    // through them or selecting an enemy behind the world trace endpoint.
    if(length2>.0001f)ForEntitiesNear((b.at+end)*.5f,Len(delta)*.5f+size+128,[&](void* e){
        if(!SfDamageTarget(e,b.owner.edict))return;V3 d=Center(e)-b.at;
        float t=(std::max)(0.f,(std::min)(1.f,(d.x*delta.x+d.y*delta.y+d.z*delta.z)/length2));
        if(t>best||!RvInRadius(e,b.at+delta*t,size)||!FvSight(b.at,e,b.owner.edict))return;
        best=t;hit=true;
    });
    b.at=b.at+delta*best;
    // Keep blast queries outside the struck wall rather than starting in it.
    if(tr.flFraction<1&&!tr.pHit&&Len(delta)>.001f)b.at=b.at-delta*(2.f/Len(delta));
    return hit;
}
static void __fastcall AsuSecondary(void* w,void* edx)
{
    auto s=AsuState(w);if(!s||!AsuActive(*s)||F<int>((unsigned char*)w,0x168)<=0||F<int>((unsigned char*)w,0x174))return;
    if(g_asuBalls.size()>=64)return;
    AsuBall b;b.owner=s->owner;b.weapon=s->weapon;
    V3 eye=Eye(s->owner.edict),aim=J1Aim(s->owner.edict);TraceResult tr={};Trace(eye,eye+aim*20,b.owner.edict,0,tr);b.at=Vec(tr.vecEndPos);
    b.velocity=aim*SfProp(w,2408,1400);b.last=Now();b.end=Now()+(std::max)(.01f,SfProp(w,2240,2));
    b.effect=AsuFx(b.at,"sprites/ef_asusas12_trailB.spr",(std::max)(.01f,SfProp(w,2296,20)/50.f),3,27,true);
    if(!FvValid(b.effect))return;
    int before=F<int>((unsigned char*)w,0x168);g_asuSecondary(w,edx);
    // Native deadline gate decides acceptance and spends exactly one charge.
    if(F<int>((unsigned char*)w,0x168)!=before-1){FvKillFx(b.effect);return;}
    AsuSound(eye,"weapons/asusas12-2.wav",5.7f);
    if(tr.flFraction<1||tr.fStartSolid||tr.fAllSolid)b.end=Now();g_asuBalls.push_back(b);
}
static void AsuStrike(AsuStorm& storm)
{
    void* w=storm.weapon.priv;float radius=AsuMode(w,3472,10,10,10)*SF_METER,height=SfProp(w,3640,15)*SF_METER;
    std::vector<FvIdentity> targets;ForEntitiesNear(storm.at,sqrtf(radius*radius+height*height)+128,[&](void* e){
        if(SfDamageTarget(e,storm.owner.edict)&&AsuInCylinder(e,storm.at,radius,height)&&FvSight(storm.at,e,storm.owner.edict))targets.push_back(FvId(e));
    });
    // Reacquire each pulse so dead/out-of-range targets cannot soak later hits.
    // A stable per-shot shuffle distributes strikes without changing gameplay RNG.
    storm.seed=storm.seed*1664525u+1013904223u;
    void* target=targets.empty()?nullptr:targets[(storm.seed>>16)%targets.size()].edict;
    V3 at=target?Center(target):storm.at;
    if(target){
        AsuFx(at,"models/ef_asusas12_ball02.mdl",1,31/30.f,31);
        AsuDamage(target,storm.owner.edict,AsuMode(w,3696,1,530,3100),w);
        float duration=AsuMode(w,4424,0,1.5f,0),speed=AsuMode(w,4592,0,100,0);
        if(Alive(target)&&duration>0&&speed>0)FvSlowEnemy(target,duration,speed);
    }
    V3 ground=at;TmFloor(at,storm.owner.edict,ground);
    AsuFx(ground,"models/ef_asusas12_Hit.mdl",SfProp(w,2856,.8f),41/30.f,41);
    AsuSound(at,storm.pulse%2?"weapons/asusas12_exp2.wav":"weapons/asusas12_exp1.wav",4);
    int off=target?3864:4032;
    AsuArea({storm.owner,storm.weapon},at,AsuMode(w,off,5,5,5)*SF_METER,SfProp(w,4200,3)*SF_METER,
        AsuMode(w,4256,2,3068,2120),AsuMode(w,4760,0,1.5f,0),AsuMode(w,4928,0,100,0));
    ++storm.pulse;--storm.left;storm.next+=(std::max)(.01f,SfProp(w,3416,.3f));
}
static void AsuPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_asuSecondary)return;
    for(const char* s:{"sprites/ef_asusas12_trailB.spr","sprites/ef_asusas12_Bhit.spr","models/ef_asusas12_ball01.mdl","models/ef_asusas12_ball02.mdl","models/ef_asusas12_Hit.mdl","models/ef_asusas12_Hit02.mdl"})model(s);
    for(const char* s:{"weapons/asusas12-2.wav","weapons/asusas12-2_exp.wav","weapons/asusas12_exp1.wav","weapons/asusas12_exp2.wav"})sound(s);
    g_asuUsers.clear();g_asuBalls.clear();g_asuStorms.clear();
}
static void AsuFrame()
{
    if(!g_asuSecondary)return;float now=Now();
    for(int i=1;i<=32;++i){void* e=SfEdictOf(i),*w=nullptr;if(e&&!*(int*)e&&PrivateOf(e)&&Alive(e))SfActiveClass(e,&w);if(AsuWeapon(w))AsuState(w);}
    for(size_t i=0;i<g_asuUsers.size();){auto& s=g_asuUsers[i];if(!AsuOwns(s.owner,s.weapon)){g_asuUsers.erase(g_asuUsers.begin()+i);continue;}
        if(AsuActive(s))((void(__fastcall*)(void*,void*,int))(0x10b96e80+g_mpDelta))(s.weapon.priv,nullptr,0);++i;
    }
    for(size_t i=0;i<g_asuBalls.size();){auto& b=g_asuBalls[i];bool remove=!AsuOwns(b.owner,b.weapon),explode=false;
        if(!remove){float end=(std::min)(now,b.end),at=b.last;while(at<end&&!explode){float dt=(std::min)(.02f,end-at);at+=dt;explode=AsuStep(b,dt);}b.last=end;PhMove(b.effect,b.at);
            if(explode||now>=b.end){AsuExplode(b);remove=true;}}
        if(remove){FvKillFx(b.effect);g_asuBalls.erase(g_asuBalls.begin()+i);}else ++i;
    }
    for(size_t i=0;i<g_asuStorms.size();){auto& s=g_asuStorms[i];if(!AsuOwns(s.owner,s.weapon)){g_asuStorms.erase(g_asuStorms.begin()+i);continue;}
        while(s.left>0&&now>=s.next)AsuStrike(s);if(s.left<=0)g_asuStorms.erase(g_asuStorms.begin()+i);else ++i;
    }
}
static void FixThunderfall(DWORD delta)
{
    if(g_asuSecondary)return;int count=0;
    for(DWORD a:ASU_TABLES){auto vt=(void**)(a+delta);if(!Readable(vt,209*4)||vt[167]!=(void*)(0x10b966f0+delta)||vt[168]!=(void*)(0x10b96d30+delta)||vt[200]!=(void*)(0x10b96e80+delta))continue;
        DWORD old;if(!VirtualProtect(vt+167,8,PAGE_READWRITE,&old))continue;g_asuPrimary=(WeaponFn)vt[167];g_asuSecondary=(WeaponFn)vt[168];vt[167]=(void*)AsuPrimary;vt[168]=(void*)AsuSecondary;VirtualProtect(vt+167,8,old,&old);++count;}
    Log("Thunderfall revision1: original shotgun/recharge retained; native orb and seven-strike Thunder Strike on %d tables",count);
}
static DWORD g_asucDelta=0;static WeaponFn g_asucPost=nullptr;
static void* AsuAuthority()
{
    auto get=*(CqcEntityFn*)(0x3a83a68+g_asucDelta);auto player=get?get():nullptr;int i=player&&Readable(player,4)?F<int>(player,0):0;
    if(i<1||i>32)return nullptr;void* owner=SfEdictOf(i),*w=nullptr;if(!owner||*(int*)owner||!PrivateOf(owner)||!Alive(owner))return nullptr;
    SfActiveClass(owner,&w);return AsuWeapon(w)?w:nullptr;
}
static void AsuSync(void* w)
{auto server=(unsigned char*)AsuAuthority();if(!server)return;auto client=(unsigned char*)w;F<int>(client,0x168)=F<int>(server,0x168);F<int>(client,0x1c0)=F<int>(server,0x168)>0;}
static void __fastcall AsuClientPost(void* w,void* edx)
{AsuSync(w);g_asucPost(w,edx);AsuSync(w);}
static void AsuSelectSkin(unsigned char* header,unsigned char* entity)
{
    if(!g_asucPost||!header||!entity||!Readable(header,244)||memcmp(header,"IDST",4)||!strstr((char*)header+8,"v_asusas12")||F<int>(header,196)!=2||!Readable(entity,0x348))return;
    auto get=*(CqcEntityFn*)(0x3a83a6c+g_asucDelta);auto server=(unsigned char*)AsuAuthority();if(server&&get&&get()==entity)F<unsigned short>(entity,0x310)=F<int>(server,0x168)>0?1:0;
}
static void FixThunderfallClient(HMODULE client)
{
    DWORD delta=(DWORD)client-0x1900000;if(g_asucPost&&g_asucDelta==delta)return;FixConquerorStudio();int count=0;
    for(DWORD a:{0x2fd730cUL,0x2fd7734UL}){auto vt=(void**)(a+delta);if(!Readable(vt,209*4)||vt[168]!=(void*)(0x1f51500+delta)||vt[111]!=(void*)(0x25cfe00+delta)||vt[147]!=(void*)(0x1f51800+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,4,PAGE_READWRITE,&old))continue;g_asucPost=(WeaponFn)vt[111];g_asucDelta=delta;vt[111]=(void*)AsuClientPost;VirtualProtect(vt+111,4,old,&old);++count;}
    Log("Thunderfall revision1: original readiness/controllers retained; charged skin tracks real special ammo on %d client tables",count);
}
