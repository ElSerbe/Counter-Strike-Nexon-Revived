// Genocider I..VI. Direct IDA MCP: primary bullets survive; the coordinate
// updater is empty and RMB only spends gauge/plays sound/sets recovery.
// Keep native property objects, bullet code and modification-category getters.
static WeaponFn g_gncPrimary=nullptr,g_gncSecondary=nullptr;
static const DWORD GNC_TABLES[]={0x118971cc,0x118975cc,0x1189796c,0x11897d30,0x118980d8,0x11898440,
    0x118987bc,0x11898b10,0x11898e78,0x118991e0,0x1189956c,0x118998f8};
struct GncUser
{
    FvIdentity owner,weapon,marker;int tier=0,shots=0,stage=0,markerStage=0;
    float last=0,charge=0,lastShot=0,immune=0;V3 coordinate={};
};
struct GncStorm
{
    FvIdentity owner,weapon,wave;V3 at={},aim={};float start=0,last=0,travelEnd=0,next=0;
    int attacks=0;bool sounded=false;std::vector<FvIdentity> hit;
};
struct GncVisual {FvIdentity effect;float start=0;};
static std::vector<GncUser> g_gncUsers;static std::vector<GncStorm> g_gncStorms;
static std::vector<GncVisual> g_gncVisuals;
static int GncTier(void* w)
{
    if(!w||!Readable(w,0xe8))return -1;DWORD vt=*(DWORD*)w;bool ours=false;
    for(DWORD table:GNC_TABLES)if(vt==table+g_mpDelta){ours=true;break;}
    int id=F<int>((unsigned char*)w,0xe4);return ours&&id>=615&&id<=620?id-615:-1;
}
static bool GncOwns(const FvIdentity& owner,const FvIdentity& weapon)
{return FvValid(owner)&&FvValid(weapon)&&Alive(owner.edict)&&GncTier(weapon.priv)>=0&&TmOwner(weapon.priv)==owner.edict;}
static bool GncActive(const GncUser& s)
{void* w=nullptr;if(!GncOwns(s.owner,s.weapon))return false;SfActiveClass(s.owner.edict,&w);return w==s.weapon.priv;}
static int GncUpgrade(void* w,int category)
{return GncTier(w)==5?((int(__fastcall*)(void*,void*,int))(0x11527040+g_mpDelta))(w,nullptr,category):1;}
static float GncProp(void* w,int base,float fallback,int category=-1,int second=0,int third=0)
{
    int level=category>=0?GncUpgrade(w,category):1;
    return SfProp(w,level>=3&&third?third:level>=2&&second?second:base,fallback);
}
static float GncMode(void* w,int off,float p,float z,float s)
{return CoopMode()?SfProp(w,off+112,s):(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?SfProp(w,off+56,z):SfProp(w,off,p);}
static float GncDamage(void* w,bool passive,int stage=1)
{
    int level=GncUpgrade(w,0),off;
    if(passive)off=(GncTier(w)==5&&level>=3?5076:GncTier(w)==5&&level>=2?4572:1900)+(stage-1)*168;
    else off=stage==1?(GncTier(w)==5&&level>=3?6084:GncTier(w)==5&&level>=2?5916:3180):
        (GncTier(w)==5&&level>=3?6420:GncTier(w)==5&&level>=2?6252:3796);
    return GncMode(w,off,passive?7:stage==1?8:3,passive?1000:stage==1?3500:1960,passive?1000:stage==1?3500:1960);
}
static GncUser* GncState(void* w)
{
    int tier=GncTier(w);if(tier<0)return nullptr;void* owner=TmOwner(w);if(!owner||!Alive(owner))return nullptr;
    for(auto& s:g_gncUsers)if(s.weapon.priv==w&&GncOwns(s.owner,s.weapon))return &s;
    GncUser s;s.owner=FvId(owner);s.weapon=TmWeaponId(w);s.tier=tier;s.last=Now();
    g_gncUsers.push_back(s);return &g_gncUsers.back();
}
static void GncPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_gncPrimary)return;
    for(const char* name:{"models/ef_satellitemg_hitB.mdl","models/ef_satellitemg_explosion.mdl","models/ef_satellitemg_explosion2.mdl",
        "sprites/ef_satellitemg_shoot01.spr","sprites/ef_satellitemg_shoot02.spr","sprites/ef_satellitemg_shoot03.spr"})model(name);
    for(const char* name:{"weapons/satellitemg-1_exp.wav","weapons/satellitemg-2_exp.wav","weapons/satellitemg-2.wav"})sound(name);
    g_gncUsers.clear();g_gncStorms.clear();g_gncVisuals.clear();
}
static FvIdentity GncFx(V3 at,const char* name,float scale,float life,bool loop=false,int frames=0)
{
    if(g_sfFx.size()>=384)return {}; // leave entity capacity for gameplay
    size_t before=g_sfFx.size();SfFxSpawn(at,name,nullptr,life);if(before==g_sfFx.size())return {};
    auto& f=g_sfFx.back();auto v=Vars(f.edict);
    // These original DDS sprites have opaque alpha, including black borders.
    // Additive rendering removes their black background without editing art.
    F<int>(v,SF_EV_RENDERMODE)=5;
    F<float>(v,SF_EV_RENDERAMT)=255;for(int off:{0x154,0x158,0x15c})F<float>(v,off)=scale;
    F<float>(v,SF_EV_FRAMERATE)=0;F<int>(v,0x120)=0;
    if(frames){f.start=Now();f.frames=frames;f.fps=30;f.loop=loop;}
    else g_gncVisuals.push_back({FvId(f.edict),Now()});
    return FvId(f.edict);
}
static void GncSound(V3 at,bool special)
{
    if(g_sfFx.size()<384)SfFxSpawn(at,nullptr,special?"weapons/satellitemg-2_exp.wav":"weapons/satellitemg-1_exp.wav",special?6.f:6.8f);
}
static V3 GncGround(V3 at,void* owner,float down)
{
    TraceResult tr={};Trace(at,at-V3{0,0,down},owner,1,tr);
    return tr.flFraction<1&&!tr.fStartSolid?Vec(tr.vecEndPos)+V3{0,0,2}:at;
}
static void GncHit(void* e,void* owner,float damage,float duration,float speed,float gravity, void* weapon)
{
    if(!SfDamageTarget(e,owner))return;DhBlood(e,owner,damage);FvDeal(e,owner,damage,false,weapon);
    if(Alive(e))FvSlowEnemy(e,duration,speed,gravity);
}
static void GncResetRun(GncUser& s)
{FvKillFx(s.marker);s.marker={};s.markerStage=s.stage=s.shots=0;
    if(FvValid(s.weapon)&&s.tier>0)F<int>((unsigned char*)s.weapon.priv,0x220)=0;}
static void GncCoordinate(GncUser& s)
{
    void* w=s.weapon.priv;float range=SfProp(w,1508,30)*SF_METER;
    TraceResult tr={};V3 eye=Eye(s.owner.edict);Trace(eye,eye+J1Aim(s.owner.edict)*range,s.owner.edict,0,tr);
    s.coordinate=Vec(tr.vecEndPos);
    if(s.stage!=s.markerStage||!FvValid(s.marker)){
        FvKillFx(s.marker);const char* sprites[]={"sprites/ef_satellitemg_shoot01.spr","sprites/ef_satellitemg_shoot02.spr","sprites/ef_satellitemg_shoot03.spr"};
        s.marker=GncFx(s.coordinate,sprites[s.stage-1],.2f,120,true,s.stage==3?10:8);s.markerStage=s.stage;
    }
    PhMove(s.marker,s.coordinate-J1Aim(s.owner.edict)*2);
}
static void GncRelease(GncUser& s)
{
    if(!s.stage||!GncActive(s)){GncResetRun(s);return;}
    void* w=s.weapon.priv;V3 at=GncGround(s.coordinate,s.owner.edict,SfProp(w,1564,7)*SF_METER);
    float scale=SfProp(w,1788,1.3f)+(s.stage-1)*SfProp(w,1844,.2f);
    GncFx(at,"models/ef_satellitemg_hitB.mdl",scale,2.05f);
    GncSound(at,false);
    float radius=SfProp(w,1340,4)*SF_METER,damage=GncDamage(w,true,s.stage);
    ForEntitiesNear(at,radius+128,[&](void* e){if(SfDamageTarget(e,s.owner.edict)&&RvInRadius(e,at,radius)&&FvSight(at+V3{0,0,8},e,s.owner.edict))
        GncHit(e,s.owner.edict,damage,GncProp(w,1620,1.2f,1,5804,5860),SfProp(w,1676,150),SfProp(w,1732,1),w);});
    GncResetRun(s);
}
static void __fastcall GncPrimary(void* w,void* edx)
{
    int before=F<int>((unsigned char*)w,0x160);g_gncPrimary(w,edx);
    if(F<int>((unsigned char*)w,0x160)>=before)return;
    auto s=GncState(w);if(!s||s->tier<1)return;s->lastShot=Now();++s->shots;
    float threshold=GncProp(w,1396,10,1,5580,5636),step=(std::max)(1.f,GncProp(w,1452,10,1,5692,5748));
    s->stage=s->shots<threshold?0:(std::min)(3,1+(int)((s->shots-threshold)/step));
    if(s->stage)GncCoordinate(*s);
}
static void __fastcall GncSecondary(void* w,void* edx)
{
    auto s=GncState(w);if(!s||s->tier<3||!GncActive(*s))return;auto bytes=(unsigned char*)w;
    if(F<int>(bytes,0x174)||F<float>(bytes,0x134)>0||F<float>(bytes,0x13c)>0)return;
    int before=F<int>(bytes,0x168);g_gncSecondary(w,edx);if(F<int>(bytes,0x168)>=before)return;
    GncRelease(*s);s->immune=Now()+SfProp(w,2732,1);
    GncStorm a;a.owner=s->owner;a.weapon=s->weapon;a.at=Eye(a.owner.edict);a.aim=J1Aim(a.owner.edict);
    a.start=a.last=Now();a.travelEnd=Now()+SfProp(w,2956,1.5f);a.next=Now()+SfProp(w,3348,.7f);
    // The original special attack's animation is shootB (5); its server
    // callback already provides the firing sound and recovery timers.
    if(g_sendWeaponAnim)g_sendWeaponAnim(w,nullptr,5,0);
    a.wave=GncFx(GncGround(a.at,a.owner.edict,7*SF_METER),"models/ef_satellitemg_explosion.mdl",1,SfProp(w,2956,1.5f));
    g_gncStorms.push_back(a);
}
static void GncStormStep(GncStorm& a,float now)
{
    void* w=a.weapon.priv;float end=(std::min)(now,a.travelEnd);
    if(end>a.last){
        V3 from=a.at,to=from+a.aim*(SfProp(w,2844,700)*(end-a.last));float radius=SfProp(w,2900,5)*SF_METER;
        // The satellite sweep passes through targets, but never hurts through
        // a solid wall. Record each victim so the first wave hits it once.
        TraceResult tr={};Trace(from,to,a.owner.edict,1,tr);to=Vec(tr.vecEndPos);
        auto strike=[&](void* e){
            bool direct=SfObstacle(e,a.owner.edict)&&tr.pHit==e;
            if(!SfDamageTarget(e,a.owner.edict)||(!direct&&(HgDistance(SfDamagePoint(e,to,a.owner.edict),from,to)>radius||!FvSight(from,e,a.owner.edict))))return;
            for(const auto& id:a.hit)if(FvValid(id)&&id.edict==e)return;
            a.hit.push_back(FvId(e));V3 at=GncGround(Center(e),a.owner.edict,7*SF_METER);
            GncFx(at,"models/ef_satellitemg_explosion.mdl",1,2.05f);
            if(!a.sounded){GncSound(at,true);a.sounded=true;}
            GncHit(e,a.owner.edict,GncDamage(w,false,1),SfProp(w,3012,1.5f),SfProp(w,3068,100),SfProp(w,3124,1),w);
        };
        if(SfObstacle(tr.pHit,a.owner.edict))strike(tr.pHit);
        ForEntitiesNear((from+to)*.5f,Len(to-from)*.5f+radius+128,strike);
        a.at=to;a.last=end;PhMove(a.wave,GncGround(a.at,a.owner.edict,7*SF_METER));
        if(tr.flFraction<1)a.travelEnd=end;
    }
    int maximum=(std::max)(0,(int)SfProp(w,3516,5));
    if(a.attacks<maximum&&now>=a.next){
        V3 eye=Eye(a.owner.edict),aim=J1Aim(a.owner.edict);float radius=GncProp(w,3684,15,2,6812,6868)*SF_METER;
        float angle=GncProp(w,3572,120,2,6700,6756),vertical=SfProp(w,3628,120);
        std::vector<void*> targets;ForEntitiesNear(eye,radius+128,[&](void* e){
            if(!SfDamageTarget(e,a.owner.edict)||!TmInSwing(eye,aim,SfDamagePoint(e,eye,a.owner.edict),radius,angle)||!FvSight(eye,e,a.owner.edict))return;
            V3 d=SfDamagePoint(e,eye,a.owner.edict)-eye;float z=fabsf(PitchOf(d)-PitchOf(aim));if(z<=vertical*.5f)targets.push_back(e);
        });
        std::sort(targets.begin(),targets.end(),[&](void* x,void* y){if(SfActor(x)!=SfActor(y))return SfActor(x);return Len(Center(x)-eye)<Len(Center(y)-eye);});
        int count=(std::min)((int)targets.size(),(std::max)(0,(int)SfProp(w,3740,5)));
        for(int i=0;i<count;++i){void* e=targets[i];V3 at=GncGround(Center(e),a.owner.edict,7*SF_METER);
            GncFx(at,"models/ef_satellitemg_explosion2.mdl",1,2.05f);
            GncHit(e,a.owner.edict,GncDamage(w,false,2),GncProp(w,3964,1.5f,2,6924,7036),GncProp(w,4020,100,2,6980,7092),SfProp(w,4076,1),w);
        }
        if(count)GncSound(GncGround(Center(targets[0]),a.owner.edict,7*SF_METER),true);
        ++a.attacks;float lo=SfProp(w,3404,.3f),hi=(std::max)(lo,SfProp(w,3460,1));
        a.next=now+lo+(hi-lo)*((rand()%1001)/1000.f);
    }
}
// Legend armor is already implemented by CLegendBuffModule::107da6c0
// and CShieldEnergyModule. Preserve its native barrier/HUD/cooldown behavior.
static float GncBeforeDamage(void* victim,float damage)
{
    if(damage<=0)return damage;
    for(auto& s:g_gncUsers)if(s.owner.priv==victim&&GncOwns(s.owner,s.weapon)&&Now()<s.immune)return 0;
    return damage;
}
static float SafeGncBeforeDamage(void* victim,float damage)
{__try{return GncBeforeDamage(victim,damage);}__except(EXCEPTION_EXECUTE_HANDLER){return damage;}}
static void GncFrame()
{
    if(!g_gncPrimary)return;float now=Now();
    for(int i=1;i<=32;++i){void* owner=SfEdictOf(i),*w=nullptr;if(owner&&!*(int*)owner&&PrivateOf(owner)&&Alive(owner))SfActiveClass(owner,&w);if(GncTier(w)>=0)GncState(w);}
    for(size_t i=0;i<g_gncUsers.size();){auto& s=g_gncUsers[i];
        if(!GncOwns(s.owner,s.weapon)){FvKillFx(s.marker);g_gncUsers.erase(g_gncUsers.begin()+i);continue;}
        bool active=GncActive(s);void* w=s.weapon.priv;float dt=(std::max)(0.f,now-s.last);s.last=now;
        if(!active)GncResetRun(s);
        else if(s.shots){auto v=Vars(s.owner.edict);
            bool firing=(F<int>(v,SF_EV_BUTTON)&1)&&F<int>((unsigned char*)w,0x160)>0&&!F<int>((unsigned char*)w,0x174);
            if(!firing||now-s.lastShot>(std::max)(.25f,SfProp(w,280,.11f)*2.5f))GncRelease(s);
            else if(s.stage)GncCoordinate(s);
        }
        if(s.tier>=3){int& gauge=F<int>((unsigned char*)w,0x168);int cap=(int)GncProp(w,2508,90,2,6588,6644);
            gauge=(std::max)(0,(std::min)(cap,gauge));
            if(gauge==cap)s.charge=0;
            else if(active){float step=(std::max)(.01f,SfProp(w,2620,1));s.charge+=dt;
                int ticks=(int)(s.charge/step);if(ticks){gauge=(std::min)(cap,gauge+ticks*(int)SfProp(w,2564,3));s.charge-=ticks*step;}}
        }
        ++i;
    }
    for(size_t i=0;i<g_gncStorms.size();){auto& a=g_gncStorms[i];bool valid=GncOwns(a.owner,a.weapon);
        if(valid)GncStormStep(a,now);
        if(!valid||(now>=a.travelEnd&&a.attacks>=(int)SfProp(a.weapon.priv,3516,5))){FvKillFx(a.wave);g_gncStorms.erase(g_gncStorms.begin()+i);}else ++i;
    }
    for(size_t i=0;i<g_gncVisuals.size();){auto& v=g_gncVisuals[i];
        if(!FvValid(v.effect)||now-v.start>=2.05f){g_gncVisuals.erase(g_gncVisuals.begin()+i);continue;}
        auto pev=Vars(v.effect.edict);F<float>(pev,SF_EV_FRAME)=(std::min)(255.f,(now-v.start)*30*256/60);++i;
    }
}
static void FixGenocider(DWORD delta)
{
    if(g_gncPrimary)return;int count=0;
    for(DWORD address:GNC_TABLES){auto vt=(void**)(address+delta);
        if(!Readable(vt,169*4)||vt[167]!=(void*)(0x10f29550+delta))continue;
        DWORD old;if(!VirtualProtect(vt+167,8,PAGE_READWRITE,&old))continue;
        g_gncPrimary=(WeaponFn)vt[167];vt[167]=(void*)GncPrimary;
        if(vt[168]==(void*)(0x10f2a1c0+delta)){g_gncSecondary=(WeaponFn)vt[168];vt[168]=(void*)GncSecondary;}
        VirtualProtect(vt+167,8,old,&old);++count;
    }
    Log("Genocider I-VI: original primary preserved; coordinate release, charged storm, tier/modification properties restored; native Legend armor retained on %d tables",count);
}
static DWORD g_gnccDelta=0;static std::map<DWORD,WeaponFn> g_gnccPost;
static void* GncAuthority()
{
    if(g_gnccPost.empty())return nullptr;
    auto local=*(CqcEntityFn*)(0x3a83a68+g_gnccDelta);auto p=local?local():nullptr;
    int index=p&&Readable(p,4)?F<int>(p,0):0;if(index<1||index>32)return nullptr;
    void* owner=SfEdictOf(index),*w=nullptr;if(!owner||*(int*)owner||!PrivateOf(owner)||!Alive(owner))return nullptr;
    SfActiveClass(owner,&w);return GncTier(w)>=0?w:nullptr;
}
static float GncMagazineFill(void* weapon);
static int GncSkin(void* w)
{
    if(GncTier(w)<0)return 3;
    // The gun's display represents primary magazine ammo, including each
    // tier's native capacity. Secondary energy remains a separate HUD value.
    auto capacity=(int(__fastcall*)(void*,void*))(*(void***)w)[185];
    int maximum=capacity?(std::max)(1,capacity(w,nullptr)):1;
    int clip=(std::max)(0,(std::min)(maximum,F<int>((unsigned char*)w,0x160)));
    // The native sphere is on the v02 skin reference. Its four original
    // textures remove successive bands while retaining the curved open shell.
    // Keep the approved integer selection EXACTLY for firing. During reload,
    // animate that same texture selection before the real ammo transfer.
    float fill=GncMagazineFill(w);
    if(F<int>((unsigned char*)w,0x174))
        clip=(std::max)(0,(std::min)(maximum,(int)(fill*maximum+.0001f)));
    int segments=(int)(((long long)clip*3+maximum-1)/maximum);
    return 3-segments;
}
struct GncMagazineVisual
{
    FvIdentity weapon;bool reloading=false;float start=0,from=0,to=0;
};
static GncMagazineVisual g_gncMagazines[33];
static float GncMagazineFill(void* weapon)
{
    auto w=(unsigned char*)weapon;
    auto& g_gncMagazine=g_gncMagazines[SfIndex(TmOwner(w))];
    auto capacity=(int(__fastcall*)(void*,void*))(*(void***)w)[185];
    int maximum=capacity?(std::max)(1,capacity(w,nullptr)):1;
    int clip=(std::max)(0,(std::min)(maximum,F<int>(w,0x160)));
    float fill=clip/(float)maximum;
    if(!FvValid(g_gncMagazine.weapon)||g_gncMagazine.weapon.priv!=weapon)
        g_gncMagazine={TmWeaponId(weapon),false,0,0,0};
    bool reload=F<int>(w,0x174)!=0;
    if(reload&&!g_gncMagazine.reloading){
        g_gncMagazine.start=Now();g_gncMagazine.from=fill;
        int ammo=F<int>(w,0x158),reserve=maximum;
        auto owner=(unsigned char*)PrivateOf(TmOwner(w));
        if(ammo>=0&&ammo<64&&Readable(owner,0x1034+4*(ammo+1)))
            reserve=(std::max)(0,F<int>(owner,0x1034+4*ammo));
        g_gncMagazine.to=(std::min)(maximum,clip+reserve)/(float)maximum;
    }
    g_gncMagazine.reloading=reload;
    if(reload){
        // Reference reload: the reservoir refills while the weapon is raised,
        // before the native reload transfers rounds at the end of its timer.
        float duration=(std::max)(.1f,SfProp(w,336,2.5f));
        float phase=((Now()-g_gncMagazine.start)/duration-.28f)/.42f;
        phase=(std::max)(0.f,(std::min)(1.f,phase));
        fill=g_gncMagazine.from+(g_gncMagazine.to-g_gncMagazine.from)*phase;
    }
    return fill;
}
static void GncSelectSkin(unsigned char* header,unsigned char* entity)
{
    if(!header||!entity||!Readable(header,244)||memcmp(header,"IDST",4)||
       !strstr((const char*)header+8,"v_satellitemg")||!Readable(entity,0x348))return;
    void* w=GncAuthority();auto net=WeaponNet(NetGnc);if(!w&&!net)return;auto view=*(CqcEntityFn*)(0x3a83a6c+g_gnccDelta);
    if(!view||view()!=entity)return;
    int skin=w?GncSkin(w):net->data[0];F<unsigned short>(entity,0x310)=(unsigned short)skin;
    if(!w)return;
    static int lastSkin=-1,lastReload=-1;
    int reload=F<int>((unsigned char*)w,0x174);
    if(skin!=lastSkin||reload!=lastReload){
        Log("Genocider revision9 reservoir: tier %d, primary %d, reload %d, native skin %d",
            GncTier(w)+1,F<int>((unsigned char*)w,0x160),reload,skin);
        lastSkin=skin;lastReload=reload;
    }
}
static void __fastcall GncClientPost(void* w,void* edx)
{
    auto original=g_gnccPost.find(*(DWORD*)w);if(original==g_gnccPost.end())return;
    void* server=GncAuthority();if(server)F<int>((unsigned char*)w,0x168)=F<int>((unsigned char*)server,0x168);
    auto net=WeaponNet(NetGnc,w);if(!server&&net)F<int>((unsigned char*)w,0x168)=net->data[1];
    original->second(w,edx);
    if(!server&&net){F<int>((unsigned char*)w,0x168)=net->data[1];auto view=*(CqcEntityFn*)(0x3a83a6c+g_gnccDelta);auto entity=view?view():nullptr;if(entity&&Readable(entity,0x348))F<unsigned short>(entity,0x310)=(unsigned short)net->data[0];}
    if(server){F<int>((unsigned char*)w,0x168)=F<int>((unsigned char*)server,0x168);
        auto view=*(CqcEntityFn*)(0x3a83a6c+g_gnccDelta);auto entity=view?view():nullptr;
        if(entity&&Readable(entity,0x348))F<unsigned short>(entity,0x310)=(unsigned short)GncSkin(server);
    }
}
static void FixGenociderClient(HMODULE client)
{
    DWORD delta=(DWORD)client-0x1900000;if(!g_gnccPost.empty()&&g_gnccDelta==delta)return;
    FixConquerorStudio();int count=0;
    for(DWORD address:{0x302aaf0UL,0x302af28UL,0x302b290UL,0x302b61cUL,0x302b9a8UL,0x302bd10UL,
        0x302c08cUL,0x302c3e0UL,0x302c748UL,0x302cab0UL,0x302ce3cUL,0x302d1c8UL}){
        auto vt=(void**)(address+delta);
        if(!Readable(vt,169*4)||vt[167]!=(void*)(0x221f0a0+delta)||
           (vt[111]!=(void*)(0x221fb20+delta)&&vt[111]!=(void*)(0x25cfe00+delta)))continue;
        DWORD old;if(!VirtualProtect(vt+111,4,PAGE_READWRITE,&old))continue;
        g_gnccDelta=delta;g_gnccPost[address+delta]=(WeaponFn)vt[111];vt[111]=(void*)GncClientPost;
        VirtualProtect(vt+111,4,old,&old);++count;
    }
    Log("Genocider: revision9: original firing skins retained; native sphere skins refill during reload; authoritative secondary gauge on %d client tables",count);
}
