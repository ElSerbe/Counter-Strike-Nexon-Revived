// M3 Azhi Dahaka (548). Native buckshot, reload and events survive. The EX
// cannon-launch vfunc is empty and its primary explicitly skips hit charging.
// Restore those paths and Dragon Blast using M3DRAGONEX_prop's own values.
static WeaponFn g_mdPrimary=nullptr,g_mdPostFrame=nullptr,g_mdIdle=nullptr;
static std::string g_mdMap;
struct MdMark { FvIdentity target,effect;float started;bool loop=false; };
struct MdPlayer {
    FvIdentity owner,weapon;
    std::vector<MdMark> marks;
    float started=0,nextScan=0;
    bool charging=false,held=false,captured=false,loop=false;
};
struct MdCannon {FvIdentity owner,entity;};
static MdPlayer g_md[33];
static std::vector<MdCannon> g_mdCannons;
static float MdDot(V3 a,V3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static bool MdWeapon(void* weapon)
{
    if(!weapon || !Readable(weapon,12))return false;
    DWORD vt=*(DWORD*)weapon;
    return vt==0x1187f470+g_mpDelta || vt==0x1187f004+g_mpDelta;
}
static float MdMode(void* weapon,int offset,float p,float z,float s)
{
    return CoopMode()?SfProp(weapon,offset+112,s):
        (ZombieMode(GameMode()) || GameMode()==MODE_TRAINING)?SfProp(weapon,offset+56,z):SfProp(weapon,offset,p);
}
static void MdPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_mdPrimary)return;
    for(const char* name:{"models/ef_m3dragonex.mdl","models/ef_m3dragonex_sign.mdl",
        "sprites/ef_m3dragonex_ball.spr","sprites/ef_m3dragonex_start.spr","sprites/ef_m3dragonex_loop.spr",
        "sprites/ef_m3dragonex_end.spr","sprites/ef_m3dragonex_exp01.spr","sprites/ef_m3dragonex_exp02.spr",
        "sprites/ef_m3dragonex_exp03.spr","sprites/ef_m3dragonex_shoot.spr"})model(name);
    for(const char* name:{"weapons/m3dragonex-2.wav","weapons/m3dragonex-3.wav","weapons/m3dragon_exp.wav",
        "weapons/m3dragonex_charge_attack.wav","weapons/m3dragonex_charge_idle.wav",
        "weapons/m3dragonex_charge_idle2.wav","weapons/m3dragonex_charge_fx_dragon.wav",
        "weapons/m3dragonex_dragon_fx.wav"})sound(name);
    g_mdMap=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME));
}
static FvIdentity MdSprite(V3 at,const char* model,float life,int frames,bool loop=false,float scale=.3f)
{
    if(g_mdMap!=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME)))return {};
    size_t before=g_sfFx.size();SfFxSpawn(at,model,nullptr,life);
    if(g_sfFx.size()==before)return {};
    SfFx& fx=g_sfFx.back();fx.start=Now();fx.fps=30;fx.frames=frames;fx.loop=loop;
    unsigned char* v=Vars(fx.edict);
    F<int>(v,SF_EV_RENDERMODE)=5;F<float>(v,SF_EV_RENDERAMT)=255;F<float>(v,SF_EV_SCALE)=scale;
    return FvId(fx.edict);
}
static void MdMove(const FvIdentity& effect,V3 at)
{
    if(FvValid(effect))((void(__cdecl*)(void*,const V3*))(0x11519ec0+g_mpDelta))(Vars(effect.edict),&at);
}
static V3 MdMarkPosition(void* target,void* owner)
{
    V3 at=Center(target),toward=Eye(owner)-at;float distance=Len(toward);
    // Lift the dragon-head plane and keep it in front of the victim's mesh.
    return at+V3{0,0,20}+(distance>1?toward*(20/distance):V3{});
}
static void MdClear(MdPlayer& s,bool fade=false)
{
    for(auto& m:s.marks){
        if(fade && FvValid(m.target) && FvValid(s.owner))MdSprite(MdMarkPosition(m.target.edict,s.owner.edict),"sprites/ef_m3dragonex_end.spr",1,30);
        FvKillFx(m.effect);
    }
    s.marks.clear();s.charging=false;s.loop=false;
    if(FvValid(s.weapon)){
        F<int>((unsigned char*)s.weapon.priv,0x230)=0;
        F<float>((unsigned char*)s.weapon.priv,0x234)=0;
    }
}
static MdPlayer* MdState(void* weapon)
{
    void* owner=TmOwner(weapon);int i=SfIndex(owner);if(!i || !Alive(owner))return nullptr;
    MdPlayer& s=g_md[i];
    if(!FvValid(s.owner) || !FvValid(s.weapon) || s.owner.edict!=owner || s.weapon.priv!=weapon){
        MdClear(s);s=MdPlayer();s.owner=FvId(owner);s.weapon=TmWeaponId(weapon);
    }
    return &s;
}
static bool MdMarkRange(V3 relative,V3 aim,float range,float degrees)
{
    float distance=Len(relative);
    return distance<=range && (distance<1 || MdDot(relative,aim)>=distance*cosf(degrees*.5f/RAD));
}
static bool MdBreathRange(V3 relative,V3 aim,float length,float closeRadius,float width,float height)
{
    float forward=MdDot(relative,aim);if(forward<0 || forward>length)return false;
    V3 right={-aim.y,aim.x,0};float horizontal=Len(right);
    right=horizontal>.001f?right*(1/horizontal):V3{0,1,0};
    V3 up={aim.y*right.z-aim.z*right.y,aim.z*right.x-aim.x*right.z,aim.x*right.y-aim.y*right.x};
    float t=forward/(std::max)(1.0f,length);
    float halfWidth=(std::max)(closeRadius,width*t),halfHeight=(std::max)(closeRadius,height*t);
    float x=MdDot(relative,right)/halfWidth,y=MdDot(relative,up)/halfHeight;
    return x*x+y*y<=1;
}
static void MdChargeHit(void* weapon)
{
    unsigned char* w=(unsigned char*)weapon;int cap=(int)SfProp(weapon,2464,2);
    if(F<int>(w,0x168)>=cap)return;
    unsigned char* pev=F<unsigned char*>(w,8);
    float& hits=F<float>(pev,380);hits+=1;
    if(hits>=MdMode(weapon,56,8,8,8)){
        hits=0;F<int>(w,0x168)=(std::min)(cap,F<int>(w,0x168)+1);F<int>(w,0x1c0)=1;
        SfSound(TmOwner(weapon),"weapons/m3dragonex_charge_fx_dragon.wav");
    }
}
static bool MdNativeHit(void* owner)
{
    unsigned char* player=(unsigned char*)PrivateOf(owner);
    DWORD begin=F<DWORD>(player,120),end=F<DWORD>(player,124);
    if(end<begin || end-begin>28*4096 || !Readable((void*)begin,end-begin))return false;
    for(DWORD at=begin;at<end;at+=28){
        unsigned char* priv=*(unsigned char**)at;
        if(!priv || !Readable(priv,12) || *(int*)(at+4)<=0)continue;
        unsigned char* pev=F<unsigned char*>(priv,8);
        if(pev && Readable(pev,EV_CONTAINING_ENTITY+4)){
            void* enemy=F<void*>(pev,EV_CONTAINING_ENTITY);int flags=F<int>(pev,EV_FLAGS);
            // A lethal pellet still counts as a hit after native damage ran.
            if(enemy!=owner && ((flags&FL_CLIENT)?TeamOf(enemy)!=TeamOf(owner):(flags&FL_MONSTER)!=0))return true;
        }
    }
    return false;
}
static void __fastcall MdPrimary(void* weapon,void* edx)
{
    MdPlayer* s=MdState(weapon);if(!s || s->charging)return;
    unsigned char* w=(unsigned char*)weapon;int clip=F<int>(w,0x160),special=F<int>(w,0x168);
    V3 eye=Eye(s->owner.edict),aim=J1Aim(s->owner.edict);
    g_mdPrimary(weapon,edx);
    F<int>(w,0x168)=(std::max)(special,F<int>(w,0x168));F<int>(w,0x1c0)=F<int>(w,0x168)>0;
    if(F<int>(w,0x160)>=clip)return;
    bool hit=MdNativeHit(s->owner.edict);
    float length=SfProp(weapon,1568,10)*SF_METER;
    float radius=SfProp(weapon,1512,1.8f)*SF_METER,width=SfProp(weapon,1624,4.5f)*SF_METER,height=SfProp(weapon,1680,2.5f)*SF_METER;
    ForEntitiesNear(eye,length+radius,[&](void* enemy){
        if(!SfDamageTarget(enemy,s->owner.edict) || !MdBreathRange(Center(enemy)-eye,aim,length,radius,width,height) ||
            !FvSight(eye,enemy,s->owner.edict))return;
        hit=true;float damage=MdMode(weapon,1736,5,900,900);
        FvDeal(enemy,s->owner.edict,damage,false,weapon);DhBlood(enemy,s->owner.edict,damage);
    });
    if(hit)MdChargeHit(weapon); // one successful attack, never one charge per pellet/victim
}
static bool MdLaunch(MdPlayer& s)
{
    if(g_mdMap!=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME)))return false;
    void* weapon=s.weapon.priv;void* owner=s.owner.edict;
    unsigned char* cannon=(unsigned char*)((void*(__cdecl*)(int))(0x10ae8610+g_mpDelta))(548);
    if(!cannon)return false;
    unsigned char* pev=F<unsigned char*>(cannon,8);
    V3 aim=J1Aim(owner),eye=Eye(owner),at=eye+aim*24;
    TraceResult tr={};Trace(eye,at,owner,1,tr);at=Vec(tr.vecEndPos);
    F<int>(cannon,108)=F<int>((unsigned char*)PrivateOf(owner),108);
    F<void*>(pev,EV_OWNER)=owner;F<void*>(cannon,824*4)=owner;
    F<float>(cannon,825*4)=MdMode(weapon,392,150,3600,10000);
    F<V3>(pev,EV_VELOCITY)=aim*SfProp(weapon,2576,2000);F<float>(pev,552)=SfProp(weapon,2576,2000);
    F<float>(cannon,827*4)=SfProp(weapon,2632,1.3f);F<float>(pev,528)=MdMode(weapon,560,100,700,1000);
    F<float>(cannon,828*4)=SfProp(weapon,2688,0);F<float>(cannon,829*4)=SfProp(weapon,2744,.5f);
    F<int>(cannon,830*4)=0;F<float>(cannon,831*4)=SfProp(weapon,2800,.1f);
    F<float>(cannon,832*4)=MdMode(weapon,728,6,2000,2800);F<float>(cannon,833*4)=SfProp(weapon,2856,4);
    F<float>(cannon,834*4)=SfProp(weapon,2912,200);F<float>(cannon,835*4)=SfProp(weapon,2968,0);
    F<float>(cannon,838*4)=Now();
    ((void(__cdecl*)(void*,const V3*))(0x11519ec0+g_mpDelta))(pev,&at);
    g_mdCannons.push_back({s.owner,FvId(F<void*>(pev,EV_CONTAINING_ENTITY))});
    SfSound(owner,"weapons/m3dragonex-3.wav");return true;
}
static void MdScan(MdPlayer& s)
{
    void* owner=s.owner.edict;void* weapon=s.weapon.priv;V3 eye=Eye(owner),aim=J1Aim(owner);
    float range=SfProp(weapon,2128,10)*SF_METER,degrees=SfProp(weapon,2184,180);
    ForEntitiesNear(eye,range,[&](void* enemy){
        if(s.marks.size()>=64 || !SfDamageTarget(enemy,owner) || !MdMarkRange(Center(enemy)-eye,aim,range,degrees) || !FvSight(eye,enemy,owner))return;
        for(auto& m:s.marks)if(FvValid(m.target) && m.target.edict==enemy)return;
        s.marks.push_back({FvId(enemy),MdSprite(MdMarkPosition(enemy,owner),"sprites/ef_m3dragonex_start.spr",1,30),Now()});
    });
}
static void MdRelease(MdPlayer& s)
{
    unsigned char* w=(unsigned char*)s.weapon.priv;void* owner=s.owner.edict;
    float held=Now()-s.started,delay=.1f;int animation=F<int>(w,0x168)>0?7:0;
    if(held<SfProp(w,2520,.2f) && F<int>(w,0x168)>0 && MdLaunch(s)){
        --F<int>(w,0x168);F<int>(w,0x1c0)=F<int>(w,0x168)>0;
        animation=13;delay=SfProp(w,1064,.475f);
    }else if(held>=SfProp(w,1904,.5f) && F<int>(w,0x160)>0){
        MdScan(s);--F<int>(w,0x160);animation=F<int>(w,0x168)>0?19:16;delay=SfProp(w,1064,.475f);
        SfSound(owner,"weapons/m3dragonex_charge_attack.wav");
        FvSlowEnemy(owner,SfProp(w,2352,1),SfProp(w,2408,50));
        for(auto& m:s.marks){
            if(!FvValid(m.target) || !SfDamageTarget(m.target.edict,owner) || !FvSight(Eye(owner),m.target.edict,owner))continue;
            V3 at=Center(m.target.edict);
            MdSprite(at,"sprites/ef_m3dragonex_exp01.spr",.7f,21,false,1);
            float damage=MdMode(w,1960,20,5000,5000);
            FvDeal(m.target.edict,owner,damage,false,w);DhBlood(m.target.edict,owner,damage);
            if(Alive(m.target.edict))FvSlowEnemy(m.target.edict,SfProp(w,2240,3),SfProp(w,2296,100));
        }
    }
    MdClear(s);
    if(g_sendWeaponAnim)g_sendWeaponAnim(w,nullptr,animation,0);
    ImTimer(w,0x134,delay);ImTimer(w,0x13c,delay);ImTimer(w,0x144,animation==13?1.5f:1.3f);
}
static void __fastcall MdSecondary(void* weapon,void*)
{
    MdPlayer* s=MdState(weapon);if(!s || s->charging)return;
    unsigned char* w=(unsigned char*)weapon;
    if(F<int>(w,0x174) || (F<int>(w,0x160)<=0 && F<int>(w,0x168)<=0) ||
        F<float>(w,0x13c)>((float(__cdecl*)())(0x10657cf0+g_mpDelta))())return;
    s->charging=true;s->started=Now();s->nextScan=Now()+SfProp(w,1904,.5f);s->loop=false;
    F<int>(w,0x230)=1;F<float>(w,0x234)=Now();
    if(g_sendWeaponAnim)g_sendWeaponAnim(w,nullptr,F<int>(w,0x168)>0?17:14,0);
    ImTimer(w,0x134,.05f);ImTimer(w,0x144,1);
}
static void __fastcall MdIdle(void* weapon,void* edx)
{
    MdPlayer* s=MdState(weapon);if(s && s->charging)return;
    // Our release path already spent exactly one round. The old Idle's
    // incomplete tap branch would spend it again without launching anything.
    F<int>((unsigned char*)weapon,0x230)=0;g_mdIdle(weapon,edx);
}
static void __fastcall MdPostFrame(void* weapon,void* edx)
{
    MdPlayer* s=MdState(weapon);
    if(s){s->held=(F<int>(Vars(s->owner.edict),SF_EV_BUTTON)&SF_IN_ATTACK2)!=0;s->captured=true;}
    g_mdPostFrame(weapon,edx);
}
static void MdFrame()
{
    if(!g_mdPrimary)return;
    for(int i=1;i<=32;++i){
        void* owner=SfPlayerAt(i);void* weapon=nullptr;
        if(owner && !*(int*)owner && PrivateOf(owner) && Alive(owner))SfActiveClass(owner,&weapon);
        if(!MdWeapon(weapon)){MdClear(g_md[i]);g_md[i]=MdPlayer();continue;}
        MdPlayer* state=MdState(weapon);if(!state)continue;MdPlayer& s=*state;
        bool held=s.captured?s.held:(F<int>(Vars(owner),SF_EV_BUTTON)&SF_IN_ATTACK2)!=0;
        if(held && !s.charging)MdSecondary(weapon,nullptr);
        if(!s.charging)continue;
        if(F<int>((unsigned char*)weapon,0x174)){MdClear(s,true);continue;}
        if(!held){MdRelease(s);continue;}
        ImTimer(weapon,0x134,.05f);ImTimer(weapon,0x144,1);
        if(!s.loop && Now()>=s.started+11.0f/30){
            s.loop=true;if(g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,F<int>((unsigned char*)weapon,0x168)>0?18:15,0);
        }
        if(Now()>=s.nextScan){MdScan(s);s.nextScan=Now()+.05f;}
        for(auto& m:s.marks){
            if(!FvValid(m.target) || !SfDamageTarget(m.target.edict,owner)){FvKillFx(m.effect);continue;}
            if(!m.loop && Now()>=m.started+1){
                FvKillFx(m.effect);m.effect=MdSprite(MdMarkPosition(m.target.edict,owner),"sprites/ef_m3dragonex_loop.spr",120,30,true);m.loop=true;
            }
            MdMove(m.effect,MdMarkPosition(m.target.edict,owner));
            if(FvValid(m.effect)){
                V3 direction=Center(m.target.edict)-Eye(owner);float distance=Len(direction);
                if(distance>1){
                    unsigned char* v=Vars(m.effect.edict);
                    F<float>(v,EV_ANGLES)=-asinf(direction.z/distance)*RAD;
                    F<float>(v,EV_ANGLES+4)=atan2f(direction.y,direction.x)*RAD;
                }
            }
        }
    }
    for(size_t k=0;k<g_mdCannons.size();){
        auto& c=g_mdCannons[k];
        if(!FvValid(c.entity) || !FvValid(c.owner)){
            if(!FvValid(c.owner))FvKillFx(c.entity);
            g_mdCannons.erase(g_mdCannons.begin()+k);
        }else ++k;
    }
}
static void FixM3DragonEx(DWORD delta)
{
    if(g_mdPrimary)return;int installed=0;
    for(DWORD address:{0x1187f470UL,0x1187f004UL}){
        void** vt=(void**)(address+delta);
        if(!Readable(vt,0x388) || vt[0x29c/4]!=(void*)(0x10ea5cb0+delta) ||
            vt[0x2a0/4]!=(void*)(0x10ea5d40+delta) || vt[0x2a8/4]!=(void*)(0x10ea5d90+delta) ||
            vt[0x354/4]!=(void*)(0x10662670+delta))continue;
        DWORD old;if(!VirtualProtect(vt+0x1bc/4,0xf0,PAGE_READWRITE,&old))continue;
        g_mdPrimary=(WeaponFn)vt[0x29c/4];g_mdIdle=(WeaponFn)vt[0x2a8/4];g_mdPostFrame=(WeaponFn)vt[0x1bc/4];
        vt[0x29c/4]=(void*)MdPrimary;vt[0x2a0/4]=(void*)MdSecondary;vt[0x2a8/4]=(void*)MdIdle;vt[0x1bc/4]=(void*)MdPostFrame;
        VirtualProtect(vt+0x1bc/4,0xf0,old,&old);++installed;
    }
    Log("M3 Azhi Dahaka: breath area, held Dragon Blast, two stored native dragon rounds installed on %d tables",installed);
}
