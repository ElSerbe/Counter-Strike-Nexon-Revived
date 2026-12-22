// Prometheus: retain CY25S2HK121's native primary/reload/event code.
// Direct IDA: secondary 112e0e10 omits the UFO factory and ammo spend;
// both class tables use the generic post-frame with no recharge logic.
// Review: one charge launches two simultaneous homing spheres. Each sticks
// for three .5s ticks before its area burst; walls detonate immediately.
static WeaponFn g_pmSecondary=nullptr;
struct PmUser {FvIdentity owner,weapon;float last=0,charge=0;};
struct PmOrb
{
    FvIdentity owner,weapon,effect,seeking,target;
    V3 at={},velocity={},attachment={};
    float start=0,last=0,until=0,tick=0;int ticks=0;
};
static std::vector<PmUser> g_pmUsers;
static std::vector<PmOrb> g_pmOrbs;
static bool PmWeapon(void* w)
{
    if(!w||!Readable(w,12))return false;DWORD vt=*(DWORD*)w;
    return vt==0x11934de4+g_mpDelta||vt==0x11935208+g_mpDelta;
}
static bool PmOwns(const FvIdentity& owner,const FvIdentity& weapon)
{return FvValid(owner)&&FvValid(weapon)&&Alive(owner.edict)&&PmWeapon(weapon.priv)&&TmOwner(weapon.priv)==owner.edict;}
static float PmMode(void* w,int off,float p,float z,float s)
{return CoopMode()?SfProp(w,off+112,s):(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?SfProp(w,off+56,z):SfProp(w,off,p);}
static bool PmActive(const PmUser& s)
{void* w=nullptr;if(!PmOwns(s.owner,s.weapon))return false;SfActiveClass(s.owner.edict,&w);return w==s.weapon.priv;}
static PmUser* PmState(void* w)
{
    if(!PmWeapon(w))return nullptr;void* owner=TmOwner(w);if(!owner||!Alive(owner))return nullptr;
    for(auto& s:g_pmUsers)if(s.weapon.priv==w&&PmOwns(s.owner,s.weapon))return &s;
    PmUser s;s.owner=FvId(owner);s.weapon=TmWeaponId(w);s.last=Now();
    g_pmUsers.push_back(s);return &g_pmUsers.back();
}
static void PmPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_pmSecondary)return;
    for(const char* name:{"sprites/ef_y25s2hk121_ufo.spr","sprites/ef_y25s2hk121_explosion.spr"})model(name);
    sound("weapons/y25s2hk121-2.wav");
    sound("weapons/y25s2hk121-1_exp.wav");
    g_pmOrbs.clear();g_pmUsers.clear();
}
static FvIdentity PmFx(void* w,V3 at,bool explosion)
{
    float life=explosion?(std::max)(.01f,SfProp(w,3080,1.5f)):30.f;
    size_t before=g_sfFx.size();
    SfFxSpawn(at,explosion?"sprites/ef_y25s2hk121_explosion.spr":"sprites/ef_y25s2hk121_ufo.spr",nullptr,life);
    if(g_sfFx.size()==before)return {};
    auto& fx=g_sfFx.back();auto v=Vars(fx.edict);
    // DDS art includes alpha and dark smoke. Preserve it with TransTexture.
    F<int>(v,SF_EV_RENDERMODE)=2;F<float>(v,SF_EV_RENDERAMT)=255;
    float scale=SfProp(w,explosion?3136:2968,explosion?2.f:.13f);
    for(int off:{0x154,0x158,0x15c})F<float>(v,off)=scale;
    F<int>(v,0x120)=0;F<float>(v,SF_EV_FRAMERATE)=0;
    fx.start=Now();fx.frames=explosion?25:32;fx.loop=!explosion;
    fx.fps=explosion?25/life:30*(std::max)(.01f,SfProp(w,2912,1));
    return FvId(fx.edict);
}
static void PmDamage(void* enemy,void* owner,float amount, void* weapon)
{if(amount>0&&SfDamageTarget(enemy,owner)){DhBlood(enemy,owner,amount);FvDeal(enemy,owner,amount,false,weapon);}}
static void PmExplode(PmOrb& b)
{
    FvKillFx(b.effect);void* w=b.weapon.priv;
    PmFx(w,b.at,true);
    // Keep the 2.92s sample alive past the 1.5s visible explosion. Each
    // detonation gets its own spatial emitter, so paired blasts can overlap.
    SfFxSpawn(b.at,nullptr,"weapons/y25s2hk121-1_exp.wav",3.1f);
    float radius=(std::max)(0.f,SfProp(w,2240,4))*SF_METER;
    ForEntitiesNear(b.at,radius+128,[&](void* e){
        if(SfDamageTarget(e,b.owner.edict)&&RvInRadius(e,b.at,radius)&&FvSight(b.at,e,b.owner.edict))
            PmDamage(e,b.owner.edict,PmMode(w,2072,10,910,1520),w);
    });
}
static FvIdentity PmSeek(const PmOrb& b)
{
    void* best=nullptr;float distance=8192;
    float speed=Len(b.velocity);V3 forward=speed>.001f?b.velocity*(1/speed):J1Aim(b.owner.edict);
    float cone=cosf(SfProp(b.weapon.priv,2520,30)/RAD);
    ForEntitiesNear(b.at,distance,[&](void* e){
        if(!SfEnemy(e,b.owner.edict)||!FvSight(b.at,e,b.owner.edict))return;
        V3 d=Center(e)-b.at;float n=Len(d);
        if(n<.001f||n>=distance||(d.x*forward.x+d.y*forward.y+d.z*forward.z)/n<cone)return;
        // Give each sphere a separate target when two enemies are available.
        bool claimed=false;for(const auto& other:g_pmOrbs)if(other.weapon.priv==b.weapon.priv&&other.start==b.start&&other.effect.edict!=b.effect.edict&&
            ((FvValid(other.seeking)&&other.seeking.edict==e)||(FvValid(other.target)&&other.target.edict==e)))claimed=true;
        if(claimed)return;
        best=e;distance=n;
    });
    return FvId(best);
}
static void PmAttach(PmOrb& b,void* enemy,float at)
{
    b.target=FvId(enemy);b.seeking={};
    float speed=Len(b.velocity);V3 direction=speed>.001f?b.velocity*(1/speed):V3{};
    // Embed the sphere at its hit point, rather than drawing a second large
    // floating ball over the victim. The reference leaves a narrow cyan edge.
    b.attachment=b.at-Center(enemy)+direction*SfProp(b.weapon.priv,3024,8);
    b.velocity={};b.tick=at;b.ticks=0;b.until=0;
}
static void PmAttached(PmOrb& b,float now)
{
    if(!FvValid(b.target)||!SfDamageTarget(b.target.edict,b.owner.edict))return;
    void* w=b.weapon.priv;float interval=(std::max)(.01f,SfProp(w,2296,.5f));
    int count=(std::max)(1,(int)SfProp(w,2352,3));
    b.at=Center(b.target.edict)+b.attachment;
    while(b.ticks<count&&now>=b.tick){
        PmDamage(b.target.edict,b.owner.edict,PmMode(w,1904,5,612,800),w);
        if(Alive(b.target.edict))FvSlowEnemy(b.target.edict,SfProp(w,2464,.5f),SfProp(w,2408,130));
        ++b.ticks;b.tick+=interval;
        // Explode just after the third hit, matching the native review cadence.
        if(b.ticks==count)b.until=b.tick-interval+.1f;
        if(!Alive(b.target.edict))break;
    }
}
static bool PmStep(PmOrb& b,float dt,float at)
{
    void* w=b.weapon.priv;
    if(!FvValid(b.seeking)||!SfEnemy(b.seeking.edict,b.owner.edict))b.seeking=PmSeek(b);
    if(FvValid(b.seeking)){
        V3 wanted=Center(b.seeking.edict)-b.at;float n=Len(wanted);
        if(n>.001f){
            // Preserve a visible curved flight instead of teleporting to the
            // target. Attenuation eases the sphere as it converges.
            float speed=(std::max)(200.f,SfProp(w,2632,1200)-SfProp(w,2688,200)*(at-b.start));
            V3 current=Len(b.velocity)>.001f?b.velocity*(1/Len(b.velocity)):wanted*(1/n);
            float turn=(std::min)(1.f,12*dt);V3 heading=current*(1-turn)+wanted*(turn/n);
            float length=Len(heading);if(length>.001f)b.velocity=heading*(speed/length);
        }
    }
    V3 end=b.at+b.velocity*dt;TraceResult tr={};Trace(b.at,end,b.owner.edict,0,tr);
    // The authored 9-unit size catches a grazing body hit even when the
    // centre line misses. A world trace still bounds the entire swept path.
    void* target=nullptr;float best=2;V3 delta=end-b.at;float length2=delta.x*delta.x+delta.y*delta.y+delta.z*delta.z;
    if(tr.pHit&&SfDamageTarget(tr.pHit,b.owner.edict)){target=tr.pHit;best=tr.flFraction;}
    float size=(std::max)(SfProp(w,2744,9),(std::max)(SfProp(w,2800,9),SfProp(w,2856,9)));
    ForEntitiesNear((b.at+end)*.5f,Len(delta)*.5f+size+128,[&](void* e){
        if(!SfDamageTarget(e,b.owner.edict)||!length2)return;
        V3 d=Center(e)-b.at;float t=(d.x*delta.x+d.y*delta.y+d.z*delta.z)/length2;
        t=(std::max)(0.f,(std::min)(1.f,t));
        if(t>=best||t>tr.flFraction||!RvInRadius(e,b.at+delta*t,size)||!FvSight(b.at,e,b.owner.edict))return;
        best=t;target=e;
    });
    if(target){b.at=b.at+delta*best;PmAttach(b,target,at);return false;}
    b.at=Vec(tr.vecEndPos);
    return tr.flFraction<1||tr.fStartSolid||tr.fAllSolid;
}
static void __fastcall PmSecondary(void* w,void* edx)
{
    auto state=PmState(w);if(!state||!PmActive(*state))return;
    auto bytes=(unsigned char*)w;
    if(F<int>(bytes,0x168)<=0||F<int>(bytes,0x174)||F<float>(bytes,0x134)>0||F<float>(bytes,0x13c)>0)return;
    V3 forward=J1Aim(state->owner.edict),eye=Eye(state->owner.edict);
    V3 side={-forward.y,forward.x,0};float n=Len(side);side=n>.001f?side*(1/n):V3{0,1,0};
    size_t before=g_pmOrbs.size();int count=(std::max)(1,(std::min)(8,(int)SfProp(w,1568,2)));
    for(int i=0;i<count;++i){
        PmOrb b;b.owner=state->owner;b.weapon=state->weapon;
        float offset=(i-(count-1)*.5f)*2*SfProp(w,2576,25);
        V3 spawn=eye+forward*20+side*offset;
        TraceResult tr={};Trace(eye,spawn,b.owner.edict,0,tr);b.at=Vec(tr.vecEndPos);
        b.velocity=forward*SfProp(w,2632,1200);b.start=b.last=Now();b.until=Now()+(std::max)(.01f,SfProp(w,1848,2));
        b.seeking=PmSeek(b);
        // One sphere per eligible enemy, up to SPNumShot. An unaimed shot
        // still launches one sphere, allowing the demonstrated wall burst.
        if(i>0&&!FvValid(b.seeking))break;
        b.effect=PmFx(w,b.at,false);
        if(!FvValid(b.effect)){
            for(size_t j=before;j<g_pmOrbs.size();++j)FvKillFx(g_pmOrbs[j].effect);
            g_pmOrbs.resize(before);return;
        }
        g_pmOrbs.push_back(b);
        if(tr.flFraction<1||tr.fStartSolid||tr.fAllSolid)g_pmOrbs.back().until=Now();
    }
    // Retain the native 0.5/1.3s timers, animation 4 and special firing sound.
    g_pmSecondary(w,edx);--F<int>(bytes,0x168);
}
static void PmFrame()
{
    if(!g_pmSecondary)return;float now=Now();
    for(int i=1;i<=32;++i){void* e=SfEdictOf(i),*w=nullptr;
        if(e&&!*(int*)e&&PrivateOf(e)&&Alive(e))SfActiveClass(e,&w);
        if(PmWeapon(w))PmState(w);
    }
    for(size_t i=0;i<g_pmUsers.size();){
        auto& s=g_pmUsers[i];if(!PmOwns(s.owner,s.weapon)){g_pmUsers.erase(g_pmUsers.begin()+i);continue;}
        auto w=(unsigned char*)s.weapon.priv;int cap=(std::max)(0,(int)SfProp(w,1512,5));
        int& ammo=F<int>(w,0x168);ammo=(std::max)(0,(std::min)(cap,ammo));
        float elapsed=(std::max)(0.f,now-s.last);s.last=now;
        float interval=(std::max)(.01f,PmMode(w,1624,20,10,10));
        if(ammo==cap)s.charge=0;
        else if(PmActive(s)){
            s.charge+=elapsed;int amount=(int)(s.charge/interval);
            if(amount){ammo=(std::min)(cap,ammo+amount);s.charge-=amount*interval;if(ammo==cap)s.charge=0;}
        }
        ++i;
    }
    for(size_t i=0;i<g_pmOrbs.size();){
        auto& b=g_pmOrbs[i];bool remove=!PmOwns(b.owner,b.weapon),explode=false;
        if(!remove){
            if(b.target.edict){
                if(!FvValid(b.target)||!SfDamageTarget(b.target.edict,b.owner.edict))explode=true;
                else{PmAttached(b,now);explode=b.until>0&&now>=b.until;}
            }else{
                float end=(std::min)(now,b.until),at=b.last;
                while(at<end&&!explode&&!b.target.edict){float dt=(std::min)(.02f,end-at);at+=dt;explode=PmStep(b,dt,at);}
                if(b.target.edict)PmAttached(b,now);else if(now>=b.until)explode=true;
            }
            b.last=now;PhMove(b.effect,b.at);
            if(explode){PmExplode(b);remove=true;}
        }
        if(remove){FvKillFx(b.effect);g_pmOrbs.erase(g_pmOrbs.begin()+i);}else ++i;
    }
}
static void FixPrometheus(DWORD delta)
{
    if(g_pmSecondary)return;int count=0;
    for(DWORD address:{0x11934de4UL,0x11935208UL}){
        auto vt=(void**)(address+delta);
        if(!Readable(vt,189*4)||vt[167]!=(void*)(0x112e0bb0+delta)||vt[168]!=(void*)(0x112e0e10+delta))continue;
        DWORD old;if(!VirtualProtect(vt+168,4,PAGE_READWRITE,&old))continue;
        g_pmSecondary=(WeaponFn)vt[168];vt[168]=(void*)PmSecondary;VirtualProtect(vt+168,4,old,&old);++count;
    }
    Log("Prometheus: held-weapon recharge, twin homing UFOs, attached damage and original explosion art restored on %d tables",count);
}
// The original client has an empty weapon Think and never selects the two
// authored emissive skins. Apply authoritative charge state after prediction.
static DWORD g_pmcDelta=0;static WeaponFn g_pmcPost=nullptr;
static void* PmAuthority()
{
    auto local=*(CqcEntityFn*)(0x3a83a68+g_pmcDelta);
    auto player=local?local():nullptr;int index=player&&Readable(player,4)?F<int>(player,0):0;
    if(index<1||index>32)return nullptr;void* owner=SfEdictOf(index),*server=nullptr;
    if(!owner||*(int*)owner||!PrivateOf(owner)||!Alive(owner))return nullptr;
    SfActiveClass(owner,&server);return PmWeapon(server)?server:nullptr;
}
static void PmSelectSkin(unsigned char* header,unsigned char* entity)
{
    if(!g_pmcPost||!header||!entity||!Readable(header,244)||memcmp(header,"IDST",4)||
       !strstr((const char*)header+8,"v_y25s2hk121")||!Readable(entity,0x348))return;
    auto view=*(CqcEntityFn*)(0x3a83a6c+g_pmcDelta);
    if(!view||view()!=entity)return;void* server=PmAuthority();auto net=WeaponNet(NetPm);if(!server&&!net)return;
    // Prediction/network interpolation may replace the entity after PostFrame.
    // Select the authored blue family immediately before studio rendering.
    F<unsigned short>(entity,0x310)=(server?F<int>((unsigned char*)server,0x168):net->data[0])>0?1:0;
}
static void __fastcall PmClientPost(void* weapon,void* edx)
{
    g_pmcPost(weapon,edx);
    if(!PmAuthority())if(auto net=WeaponNet(NetPm,weapon)){
        F<int>((unsigned char*)weapon,0x168)=net->data[0];
        auto view=*(CqcEntityFn*)(0x3a83a6c+g_pmcDelta);auto entity=view?view():nullptr;
        if(entity&&Readable(entity,0x348))F<unsigned short>(entity,0x310)=net->data[0]>0?1:0;return;
    }
    auto local=*(CqcEntityFn*)(0x3a83a68+g_pmcDelta);
    auto view=*(CqcEntityFn*)(0x3a83a6c+g_pmcDelta);
    auto player=local?local():nullptr;int index=player&&Readable(player,4)?F<int>(player,0):0;
    if(index<1||index>32)return;void* owner=SfEdictOf(index),*server=nullptr;
    if(!owner||*(int*)owner||!PrivateOf(owner)||!Alive(owner))return;
    SfActiveClass(owner,&server);if(!PmWeapon(server))return;
    int ammo=F<int>((unsigned char*)server,0x168);
    F<int>((unsigned char*)weapon,0x168)=ammo;
    auto entity=view?view():nullptr;
    if(entity&&Readable(entity,0x348))F<unsigned short>(entity,0x310)=ammo>0?1:0;
}
static void FixPrometheusClient(HMODULE client)
{
    FixConquerorStudio();
    DWORD delta=(DWORD)client-0x1900000;if(g_pmcPost&&g_pmcDelta==delta)return;int count=0;
    for(DWORD address:{0x30a09f4UL,0x30a0e18UL}){
        auto vt=(void**)(address+delta);
        if(!Readable(vt,169*4)||vt[111]!=(void*)(0x25cfe00+delta)||vt[168]!=(void*)(0x24fc200+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,4,PAGE_READWRITE,&old))continue;
        g_pmcDelta=delta;g_pmcPost=(WeaponFn)vt[111];vt[111]=(void*)PmClientPost;
        VirtualProtect(vt+111,4,old,&old);++count;
    }
    Log("Prometheus: native green/cyan emissive skins follow real special ammo on %d client tables",count);
}
