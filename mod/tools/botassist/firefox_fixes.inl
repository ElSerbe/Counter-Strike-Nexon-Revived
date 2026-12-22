// Fire Fox: native primary omits FireBullets3/event, secondary omits the
// bomb factory; retain native ammo consumption, recoil, reload and timers.
static WeaponFn g_ffPrimary=nullptr,g_ffSecondary=nullptr;
struct FfUser {FvIdentity owner,weapon;float recharge=0,passive=0;};
struct FfBurn {FvIdentity owner,weapon,target;float at;};
struct FfBomb {FvIdentity owner,weapon,effect,target;V3 at,velocity;float last,until,tick=0,anim=0;int sequence=-1;bool stopped=false;};
struct FfVisual {FvIdentity effect,target;float start,life;int frames;bool loop;};
static std::vector<FfVisual> g_ffVisuals;
static std::vector<FfUser> g_ffUsers;static std::vector<FfBurn> g_ffBurns;static std::vector<FfBomb> g_ffBombs;
static bool FfWeapon(void* w){if(!w||!Readable(w,12))return false;DWORD v=*(DWORD*)w;return v==0x1181ee30+g_mpDelta||v==0x1181f178+g_mpDelta;}
static bool FfOwns(const FvIdentity& owner,const FvIdentity& weapon)
{return FvValid(owner)&&FvValid(weapon)&&Alive(owner.edict)&&FfWeapon(weapon.priv)&&TmOwner(weapon.priv)==owner.edict;}
static bool FfActive(const FvIdentity& owner,const FvIdentity& weapon)
{void* w=nullptr;if(!FfOwns(owner,weapon))return false;SfActiveClass(owner.edict,&w);return w==weapon.priv;}
static bool FfSpecialMode(){return CoopMode()||ZombieMode(GameMode())||GameMode()==MODE_TRAINING;}
static float FfMode(void* w,int off,float p,float z,float s){return CoopMode()?SfProp(w,off+112,s):(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?SfProp(w,off+56,z):SfProp(w,off,p);}
static FfUser* FfState(void* w)
{
    if(!FfWeapon(w))return nullptr;void* o=TmOwner(w);if(!o||!Alive(o))return nullptr;
    for(auto& u:g_ffUsers)if(FfOwns(u.owner,u.weapon)&&u.weapon.priv==w)return &u;
    FfUser u;u.owner=FvId(o);u.weapon=TmWeaponId(w);u.recharge=Now()+FfMode(w,1344,10,4,4);u.passive=Now();
    F<int>((unsigned char*)w,0x168)=(std::max)(0,(std::min)((int)SfProp(w,1288,5),F<int>((unsigned char*)w,0x168)));
    g_ffUsers.push_back(u);return &g_ffUsers.back();
}
static void FfPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_ffPrimary)return;
    model("sprites/ef_bisonfox_fire.spr");model("sprites/ef_bisonfox_explo.spr");
    model("models/ef_bisonfox_missile.mdl");model("models/ef_bisonfox_hitfx.mdl");
    for(const char* a:{"weapons/bisonfox-1.wav","weapons/bisonfox-2.wav","weapons/bisonfox_fx.wav","weapons/bisonfox_fx_follow.wav","weapons/bisonfox_fx_exp1.wav","weapons/bisonfox_fx_exp2.wav","weapons/bisonfox_fx_damage.wav"})sound(a);
    g_ffUsers.clear();g_ffBurns.clear();g_ffBombs.clear();g_ffVisuals.clear();
}
static FvIdentity FfEffect(V3 at,const char* name,float life,float scale,void* target=nullptr)
{
    size_t n=g_sfFx.size();SfFxSpawn(at,name,nullptr,life);if(n==g_sfFx.size())return {};
    auto e=g_sfFx.back().edict;auto v=Vars(e);F<int>(v,SF_EV_RENDERMODE)=5;F<float>(v,SF_EV_RENDERAMT)=255;
    F<float>(v,SF_EV_SCALE)=scale;
    auto id=FvId(e);
    // Studio models use normalized 0..255 frames, managed by FfBombVisual.
    // Keep their animation out of the sprite-frame updater.
    if(!strstr(name,".mdl")){bool fire=strstr(name,"_fire.spr")!=nullptr;
        g_ffVisuals.push_back({id,FvId(target),Now(),life,fire?15:30,false});}
    return id;
}
static void FfBombVisual(FfBomb& b)
{
    if(!FvValid(b.effect))return;
    bool attached=FvValid(b.target);int sequence=!attached&&b.stopped?1:0;
    if(b.sequence!=sequence){b.sequence=sequence;b.anim=Now();}
    V3 at=attached?BpFeet(b.target.edict):b.at;
    PhMove(b.effect,at);auto pev=Vars(b.effect.edict);
    F<int>(pev,SF_EV_SEQUENCE)=sequence;
    // Both original missile loops have 31 frames; hitfx has 46, at 30fps.
    // The last frame duplicates the first: native studio frame space is 256.
    float span=attached?45.f:30.f;
    F<float>(pev,SF_EV_FRAME)=fmodf((Now()-b.anim)*30*256/span,256.f);
    F<float>(pev,SF_EV_FRAMERATE)=0;F<float>(pev,SF_EV_ANIMTIME)=Now();
    V3 angles={};
    if(!attached&&!b.stopped&&Len(b.velocity)>.001f)
        angles={-PitchOf(b.velocity),YawOf(b.velocity),0};
    // Hover and hitfx are upright world-space animations. Their bones already
    // animate the moving flame and gold arcs, with no extra projectile or beam.
    F<V3>(pev,EV_ANGLES)=angles;
}
static void FfAttach(FfBomb& b,void* target)
{
    b.target=FvId(target);b.at=Center(target);
    b.until=(std::min)(b.until,Now()+SfProp(b.weapon.priv,1848,1.1f));
    b.tick=Now()+SfProp(b.weapon.priv,2072,.5f);
    FvKillFx(b.effect);
    b.effect=FfEffect(BpFeet(target),"models/ef_bisonfox_hitfx.mdl",(std::max)(.01f,b.until-Now()),1);
    b.sequence=-1;FfBombVisual(b);
    SfSound(target,"weapons/bisonfox_fx_follow.wav");
}
static V3 FfAim(void* owner,void* w)
{
    V3 aim=J1Aim(owner),forward=aim;if(!(ZombieMode(GameMode())||GameMode()==MODE_TRAINING))return aim;
    V3 eye=Eye(owner);float range=SfProp(w,784,15)*SF_METER,best=cosf(SfProp(w,728,7)/RAD);
    ForEntitiesNear(eye,range,[&](void* e){if(!SfEnemy(e,owner)||!FvSight(eye,e,owner))return;
        V3 d=Center(e)-eye;float n=Len(d);if(n<.001f)return;d=d*(1/n);float dot=d.x*forward.x+d.y*forward.y+d.z*forward.z;
        if(dot>best){best=dot;aim=d;}});return aim;
}
static void __fastcall FfPrimary(void* w,void* edx)
{
    auto u=FfState(w);if(!u)return;void* owner=u->owner.edict;int before=F<int>((unsigned char*)w,0x160);
    g_ffPrimary(w,edx);if(F<int>((unsigned char*)w,0x160)>=before)return;
    unsigned char* player=F<unsigned char*>((unsigned char*)w,WPN_PLAYER);if(!player)return;
    V3 at=Eye(owner),aim=FfAim(owner,w);float out[3]={};
    bool grounded=(F<int>(Vars(owner),EV_FLAGS)&SF_FL_ONGROUND)!=0;
    float spread=SfProp(w,grounded?672:616,grounded?.04f:.2f)*F<float>((unsigned char*)w,0x198);
    ((FireBullets3Fn)(MP_FIREBULLETS3+g_mpDelta))(player,nullptr,out,at.x,at.y,at.z,aim.x,aim.y,aim.z,spread,8192,1,1,
        (int)FfMode(w,56,26,347,930),SfProp(w,224,.88f),Vars(owner),0,F<int>(player,PL_SHARED_RAND),0,0);
    auto event=*(PlaybackEventFn*)(MP_PLAYBACK_EVENT+g_mpDelta);unsigned short ev=F<unsigned short>((unsigned char*)w,0x218);
    // Player events decode pitch with a -3 multiplier. Reliable delivery
    // preserves the assisted direction and explicit firing origin.
    V3 angles={-PitchOf(aim)/3.0f,YawOf(aim),0},origin=Origin(owner);
    // client 0257b430: bparam2=0 primary; fparam1/2 are spread, not mode.
    if(event&&ev)event(2,owner,ev,0,(float*)&origin,(float*)&angles,out[0],out[1],0,0,0,0);
}
static void __fastcall FfSecondary(void* w,void* edx)
{
    auto u=FfState(w);if(!u)return;int before=F<int>((unsigned char*)w,0x168);void* owner=u->owner.edict;
    g_ffSecondary(w,edx);if(F<int>((unsigned char*)w,0x168)>=before)return;
    V3 aim=J1Aim(owner),at=Eye(owner)+aim*20;TraceResult tr={};Trace(Eye(owner),at,owner,1,tr);if(tr.flFraction<1)at=Eye(owner);
    float life=SfProp(w,1792,6);FfBomb b;b.owner=u->owner;b.weapon=u->weapon;b.at=at;b.velocity=aim*SfProp(w,1512,1500);
    b.last=Now();b.until=Now()+life;b.effect=FfEffect(at,"models/ef_bisonfox_missile.mdl",life,1);
    FfBombVisual(b);SfSound(FvValid(b.effect)?b.effect.edict:owner,"weapons/bisonfox_fx.wav");g_ffBombs.push_back(b);
}
static bool FfCylinder(void* e,V3 at,float radius,float height)
{V3 d=Center(e)-at;return d.x*d.x+d.y*d.y<=radius*radius&&fabsf(d.z)<=height;}
static void FfDamage(void* e,void* owner,float damage, void* weapon)
{if(damage>0){DhBlood(e,owner,damage);FvDeal(e,owner,damage,false,weapon);}}
static void FfPassive(FfUser& u)
{
    void* w=u.weapon.priv;V3 at=Origin(u.owner.edict);float radius=SfProp(w,952,10)*SF_METER,height=SfProp(w,1008,4)*SF_METER;
    std::vector<void*> targets;ForEntitiesNear(at,radius+height,[&](void* e){if(SfDamageTarget(e,u.owner.edict)&&FfCylinder(e,at,radius,height)&&FvSight(Eye(u.owner.edict),e,u.owner.edict))targets.push_back(e);});
    std::sort(targets.begin(),targets.end(),[&](void* a,void* b){if(SfActor(a)!=SfActor(b))return SfActor(a);return Len(Center(a)-at)<Len(Center(b)-at);});
    int count=(std::min)((int)targets.size(),(int)SfProp(w,1064,3));
    for(int i=0;i<count;++i){auto e=targets[i];g_ffBurns.push_back({u.owner,u.weapon,FvId(e),Now()+SfProp(w,896,1)});
        FfEffect(Center(e),"sprites/ef_bisonfox_fire.spr",SfProp(w,840,.7f),.35f,e);}
}
static void FfExplode(FfBomb& b)
{
    void* w=b.weapon.priv;float radius=SfProp(w,2128,5)*SF_METER,height=SfProp(w,2184,4)*SF_METER;
    ForEntitiesNear(b.at,radius+height,[&](void* e){if(SfDamageTarget(e,b.owner.edict)&&FfCylinder(e,b.at,radius,height)&&FvSight(b.at,e,b.owner.edict))FfDamage(e,b.owner.edict,FfMode(w,1904,2,500,500),w);});
    // 30 authored frames at 30fps, including the bright flash and fox outline.
    FfEffect(b.at,"sprites/ef_bisonfox_explo.spr",1,1.5f);
    SfSound(FvValid(b.effect)?b.effect.edict:b.owner.edict,b.target.edict?"weapons/bisonfox_fx_exp2.wav":"weapons/bisonfox_fx_exp1.wav");
    FvKillFx(b.effect);
}
static void FfBombStep(FfBomb& b,float dt)
{
    void* owner=b.owner.edict;void* w=b.weapon.priv;
    if(FvValid(b.target)&&SfEnemy(b.target.edict,owner))
    {
        b.at=Center(b.target.edict);
        if(Now()>=b.tick&&Now()<b.until){FfDamage(b.target.edict,owner,FfMode(w,1904,2,500,500),w);SfSound(b.target.edict,"weapons/bisonfox_fx_damage.wav");b.tick=Now()+(std::max)(.01f,SfProp(w,2072,.5f));}
        return;
    }
    if(b.target.edict){b.until=Now();return;}
    void* target=nullptr;float best=SfProp(w,b.stopped?1736:1680,5)*SF_METER;
    if(FfSpecialMode())ForEntitiesNear(b.at,best,[&](void* e){if(!SfEnemy(e,owner)||!FvSight(b.at,e,owner))return;float d=Len(Center(e)-b.at);if(d<best){best=d;target=e;}});
    if(target){V3 d=Center(target)-b.at;float n=Len(d);if(n<24){FfAttach(b,target);return;}
        V3 wanted=d*(1/(std::max)(n,.001f));float speed=Len(b.velocity);
        V3 current=speed>.01f?b.velocity*(1/speed):wanted;
        float turn=(std::min)(1.f,8*dt);V3 heading=current*(1-turn)+wanted*turn;
        float length=Len(heading);if(length<.001f)heading=wanted;else heading=heading*(1/length);
        b.velocity=heading*SfProp(w,1568,400);b.stopped=false;}
    V3 end=b.at+b.velocity*dt;TraceResult tr={};Trace(b.at,end,owner,0,tr);
    if(tr.flFraction<1||tr.fStartSolid||tr.fAllSolid)
    {
        b.at=Vec(tr.vecEndPos);if(tr.pHit&&SfEnemy(tr.pHit,owner)){FfAttach(b,tr.pHit);}
        else {b.velocity={};b.stopped=true;}
    }else b.at=end;
}
static void FfFrame()
{
    if(!g_ffPrimary)return;float now=Now();
    for(int i=1;i<=32;++i){void* owner=SfEdictOf(i),*w=nullptr;if(owner&&!*(int*)owner&&PrivateOf(owner)&&Alive(owner))SfActiveClass(owner,&w);if(FfWeapon(w))FfState(w);}
    for(size_t i=0;i<g_ffUsers.size();)
    {
        auto& u=g_ffUsers[i];if(!FfOwns(u.owner,u.weapon)){g_ffUsers.erase(g_ffUsers.begin()+i);continue;}void* w=u.weapon.priv;
        float interval=(std::max)(.01f,FfMode(w,1344,10,4,4));
        if(!FfActive(u.owner,u.weapon)){u.recharge=now+interval;u.passive=now;++i;continue;}
        if(F<int>((unsigned char*)w,0x168)>=(int)SfProp(w,1288,5))u.recharge=now+interval;
        else if(now>=u.recharge){int count=1+(int)((now-u.recharge)/interval);int& ammo=F<int>((unsigned char*)w,0x168);ammo=(std::min)((int)SfProp(w,1288,5),ammo+count);u.recharge=now+interval;}
        if(FfSpecialMode()&&now>=u.passive){FfPassive(u);u.passive=now+(std::max)(.01f,SfProp(w,840,.7f));}++i;
    }
    for(size_t i=0;i<g_ffBurns.size();){auto b=g_ffBurns[i];if(!FfActive(b.owner,b.weapon)||!FvValid(b.target)||!SfDamageTarget(b.target.edict,b.owner.edict)){g_ffBurns.erase(g_ffBurns.begin()+i);continue;}
        if(now<b.at){++i;continue;}FfDamage(b.target.edict,b.owner.edict,FfMode(b.weapon.priv,1120,0,200,200),b.weapon.priv);g_ffBurns.erase(g_ffBurns.begin()+i);}
    for(size_t i=0;i<g_ffBombs.size();)
    {
        auto& b=g_ffBombs[i];bool remove=!FfOwns(b.owner,b.weapon);
        if(!remove){float remaining=(std::min)(.25f,(std::max)(0.f,(std::min)(now,b.until)-b.last));while(remaining>0){float dt=(std::min)(.02f,remaining);FfBombStep(b,dt);remaining-=dt;}b.last=now;
            if(now>=b.until){FfExplode(b);remove=true;}else FfBombVisual(b);}
        if(remove){FvKillFx(b.effect);g_ffBombs.erase(g_ffBombs.begin()+i);}else ++i;
    }
    for(size_t i=0;i<g_ffVisuals.size();)
    {
        auto& v=g_ffVisuals[i];float elapsed=now-v.start;
        if(!FvValid(v.effect)||elapsed>=v.life){g_ffVisuals.erase(g_ffVisuals.begin()+i);continue;}
        if(FvValid(v.target)&&Alive(v.target.edict))PhMove(v.effect,Center(v.target.edict));
        auto pev=Vars(v.effect.edict);F<float>(pev,SF_EV_FRAME)=v.loop?fmodf(elapsed*30,(float)v.frames):(std::min)((float)v.frames-1,elapsed/v.life*v.frames);
        F<float>(pev,SF_EV_FRAMERATE)=0;F<float>(pev,SF_EV_ANIMTIME)=now;++i;
    }
}
static void FixFireFox(DWORD delta)
{
    if(g_ffPrimary)return;int installed=0;
    for(DWORD a:{0x1181ee30UL,0x1181f178UL}){void** vt=(void**)(a+delta);if(!Readable(vt,170*4)||vt[167]!=(void*)(0x10bb9a40+delta)||vt[168]!=(void*)(0x10bb9f10+delta))continue;
        DWORD old;if(!VirtualProtect(vt+167,8,PAGE_READWRITE,&old))continue;g_ffPrimary=(WeaponFn)vt[167];g_ffSecondary=(WeaponFn)vt[168];vt[167]=(void*)FfPrimary;vt[168]=(void*)FfSecondary;VirtualProtect(vt+167,8,old,&old);++installed;}
    Log("Fire Fox revision 4: original missile flight/hover loops and attached hitfx model; custom orbit/beam trails removed on %d tables",installed);
}

// The ready tail is the viewmodel's tailfx bodygroup (base 1); the sphere's
// fire is a separate native client attachment. Keep both tied to real clip2.
static DWORD g_ffcDelta=0;
static WeaponFn g_ffcThink=nullptr,g_ffcPostFrame=nullptr,g_ffcStartSphere=nullptr,g_ffcDeploySphere=nullptr,g_ffcStopSphere=nullptr;
static CqcEntityFn g_ffcLocalPlayer=nullptr,g_ffcViewModel=nullptr;
static void* FfcAuthority()
{
    auto local=g_ffcLocalPlayer?g_ffcLocalPlayer():nullptr;
    int index=local&&Readable(local,4)?F<int>(local,0):0;
    if(index<1||index>32)return nullptr;
    void* owner=SfEdictOf(index),*weapon=nullptr;
    if(!owner||*(int*)owner||!PrivateOf(owner)||!Alive(owner))return nullptr;
    SfActiveClass(owner,&weapon);return FfWeapon(weapon)?weapon:nullptr;
}
static int FfcAmmo(void* clientWeapon)
{
    void* server=FfcAuthority();
    if(server)F<int>((unsigned char*)clientWeapon,0x168)=F<int>((unsigned char*)server,0x168);
    else if(auto net=WeaponNet(NetFf,clientWeapon))F<int>((unsigned char*)clientWeapon,0x168)=net->data[0];
    return F<int>((unsigned char*)clientWeapon,0x168);
}
static void __fastcall FfcStartSphere(void* weapon,void* edx)
{
    if(FfcAmmo(weapon)>0)g_ffcStartSphere(weapon,edx);
}
static void __fastcall FfcDeploySphere(void* weapon,void* edx)
{
    if(FfcAmmo(weapon)>0)g_ffcDeploySphere(weapon,edx);
}
static void FfcReadySphere(void* weapon,void* edx)
{
    bool active=F<unsigned char>((unsigned char*)weapon,0x21a)!=0;
    if(FfcAmmo(weapon)<=0){if(active)g_ffcStopSphere(weapon,edx);return;}
    void* server=FfcAuthority();
    auto net=WeaponNet(NetFf,weapon);
    if((server?!F<int>((unsigned char*)server,0x174):net&&!net->data[1])&&!active&&!F<int>((unsigned char*)weapon,0x174))
        g_ffcStartSphere(weapon,edx);
}
static void __fastcall FfcThink(void* weapon,void* edx)
{
    bool empty=FfcAmmo(weapon)<=0;
    // 01f9aac0 removes this weapon's original sphere attachment and clears
    // +0x21a. Gated creation prevents recreating it on every empty frame.
    if(empty&&F<unsigned char>((unsigned char*)weapon,0x21a))g_ffcStopSphere(weapon,edx);
    g_ffcThink(weapon,edx);
    FfcReadySphere(weapon,edx);
}
static void __fastcall FfcPostFrame(void* weapon,void* edx)
{
    g_ffcPostFrame(weapon,edx);
    // Native ItemPostFrame can bypass idle Think while LMB remains held.
    // Refresh after its reload/fire decisions, without replaying animations.
    FfcReadySphere(weapon,edx);
}
static bool FfSelectModel(unsigned char* header,unsigned char* entity,int part,CqcStudioFn draw)
{
    if(!header||!Readable(header,244)||memcmp(header,"IDST",4)||
       !strstr((const char*)header+8,"v_bisonfox")||!entity||!Readable(entity,0x348)||
       !g_ffcViewModel||entity!=g_ffcViewModel())return false;
    int count=F<int>(header,0xcc),offset=F<int>(header,0xd0);
    if(part<0||part>=count||offset<244)return false;
    auto bp=header+offset+part*76;
    if(!Readable(bp,76)||strcmp((const char*)bp,"tailfx")||F<int>(bp,64)!=2||F<int>(bp,68)!=1)return false;
    void* server=FfcAuthority();auto net=WeaponNet(NetFf);if(!server&&!net)return false;
    bool visible=server?F<int>((unsigned char*)server,0x168)>0&&!F<int>((unsigned char*)server,0x174):net->data[0]>0&&!net->data[1];
    int original=F<int>(entity,0x344);
    F<int>(entity,0x344)=(original&~1)|(visible?1:0);
    __try{draw(part);}__finally{F<int>(entity,0x344)=original;}
    return true;
}
static void FixFireFoxClientModels(HMODULE client)
{
    DWORD delta=(DWORD)client-0x1900000;
    if(g_ffcThink&&g_ffcDelta==delta)return;
    const unsigned char prologue[]={0x55,0x8b,0xec,0x51,0x53,0x56};
    auto start=(unsigned char*)(0x1f9ab00+delta),deploy=(unsigned char*)(0x1f97720+delta);
    if((!g_ffcStartSphere&&(!Readable(start,6)||memcmp(start,prologue,6)))||
       (!g_ffcDeploySphere&&(!Readable(deploy,6)||memcmp(deploy,prologue,6)))){
        Log("Fire Fox ready effects: unexpected native sphere code; client hook skipped");return;
    }
    if(!g_ffcStartSphere)g_ffcStartSphere=(WeaponFn)DetourCdecl(start,6,(void*)FfcStartSphere);
    if(!g_ffcDeploySphere)g_ffcDeploySphere=(WeaponFn)DetourCdecl(deploy,6,(void*)FfcDeploySphere);
    if(!g_ffcStartSphere||!g_ffcDeploySphere)return;
    g_ffcDelta=delta;g_ffcStopSphere=(WeaponFn)(0x1f9aac0+delta);
    g_ffcLocalPlayer=*(CqcEntityFn*)(0x3a83a68+delta);g_ffcViewModel=*(CqcEntityFn*)(0x3a83a6c+delta);
    FixConquerorStudio();int installed=0;
    for(DWORD a:{0x2fe130cUL,0x2fe170cUL}){
        void** vt=(void**)(a+delta);
        if(!Readable(vt,148*4)||vt[147]!=(void*)(0x1f97780+delta)||vt[111]!=(void*)(0x1f976f0+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,37*4,PAGE_READWRITE,&old))continue;
        g_ffcThink=(WeaponFn)vt[147];g_ffcPostFrame=(WeaponFn)vt[111];
        vt[147]=(void*)FfcThink;vt[111]=(void*)FfcPostFrame;
        VirtualProtect(vt+111,37*4,old,&old);++installed;
    }
    Log("Fire Fox ready effects revision 6: active-frame glow refresh through held fire/reload; zero-charge and reload visibility preserved on %d client tables",installed);
}
