// Wind Walker (accelerator). Native attacks retain costs/timers, but omit
// their projectile, storm hits, events and automatic Wind Boost progression.
static WeaponFn g_wwPrimary=nullptr,g_wwSecondary=nullptr,g_wwPostFrame=nullptr;
struct WwPlayer {FvIdentity owner,weapon;float energy=0,nextDrain=0,oldSpeed=0,setSpeed=0;bool boosted=false;};
struct WwShot {FvIdentity owner,weapon,effect,target;V3 at,velocity;float start,last,until;bool boosted=false,visual=false;};
static WwPlayer g_ww[33];
static std::vector<WwShot> g_wwShots;
static bool WwWeapon(void* w)
{
    if(!w||!Readable(w,12))return false;DWORD vt=*(DWORD*)w;
    return vt==0x11813358+g_mpDelta||vt==0x11813010+g_mpDelta;
}
static bool WwOwns(const FvIdentity& owner,const FvIdentity& weapon)
{
    return FvValid(owner)&&FvValid(weapon)&&Alive(owner.edict)&&WwWeapon(weapon.priv)&&TmOwner(weapon.priv)==owner.edict;
}
static void WwRestoreSpeed(WwPlayer& s)
{
    if(FvValid(s.owner)&&s.setSpeed>0){
        float& speed=F<float>(Vars(s.owner.edict),EV_MAXSPEED);
        if(fabsf(speed-s.setSpeed)<.01f)speed=s.oldSpeed;
    }
    s.oldSpeed=s.setSpeed=0;
}
static void WwForget(WwPlayer& s){WwRestoreSpeed(s);s=WwPlayer();}
static WwPlayer* WwState(void* w)
{
    if(!WwWeapon(w))return nullptr;void* owner=TmOwner(w);int i=owner?SfIndex(owner):0;
    if(!i||!Alive(owner))return nullptr;WwPlayer& s=g_ww[i];
    if(!WwOwns(s.owner,s.weapon)||s.owner.edict!=owner||s.weapon.priv!=w){
        WwForget(s);s.owner=FvId(owner);s.weapon=TmWeaponId(w);
        F<int>((unsigned char*)w,0x1c0)=0;
    }
    return &s;
}
static void WwTick(WwPlayer& s)
{
    void* w=s.weapon.priv;float now=Now();
    if(s.boosted&&now>=s.nextDrain){
        float interval=(std::max)(.01f,SfProp(w,3192,.1f));
        int ticks=1+(int)((now-s.nextDrain)/interval);s.nextDrain+=ticks*interval;
        s.energy=(std::max)(0.0f,s.energy-ticks*SfProp(w,3136,2));
        if(s.energy<=0){s.boosted=false;WwRestoreSpeed(s);}
    }
    F<int>((unsigned char*)w,0x1c0)=s.boosted?1:0;
}
static void WwCharge(WwPlayer& s,int spent)
{
    if(s.boosted||spent<=0)return;void* w=s.weapon.priv;
    float cap=(std::max)(1.0f,SfProp(w,3024,100));
    s.energy=(std::min)(cap,s.energy+spent*SfProp(w,3080,5));
    if(s.energy>=cap){
        s.boosted=true;s.nextDrain=Now()+(std::max)(.01f,SfProp(w,3192,.1f));
        F<int>((unsigned char*)w,0x1c0)=1;
        // Boost freezes the remaining magazine; it does not reload it.
    }
}
static void WwEvent(void* w,void* owner,bool secondary,bool boosted,bool last)
{
    PlaybackEventFn fn=*(PlaybackEventFn*)(MP_PLAYBACK_EVENT+g_mpDelta);
    unsigned short ev=F<unsigned short>((unsigned char*)w,0x218);float zero[3]={};
    if(fn&&ev)fn(0,owner,ev,0,zero,zero,0,0,secondary?1:0,0,last?1:0,boosted?1:0);
}
static void WwDamage(void* w,void* owner,void* enemy,bool secondary,bool boosted)
{
    if(!SfDamageTarget(enemy,owner))return;
    float damage=secondary?PhMode(w,boosted?1960:1792,boosted?51:34,boosted?1414:1136,boosted?3130:2232):PhMode(w,boosted?224:56,31,640,1564);
    unsigned char* v=Vars(enemy);int flags=F<int>(v,EV_FLAGS);V3 vel=F<V3>(v,EV_VELOCITY),aim=J1Aim(owner);
    int kind=(flags&0x4000)?3:(flags&SF_FL_ONGROUND)?0:(vel.x*aim.x+vel.y*aim.y>0)?2:1;
    int kb=(secondary?(boosted?2744:2464):(boosted?840:560))+56*kind;
    const float normalPri[]={500,450,400,300},boostPri[]={850,700,600,500};
    const float normalSec[]={500,450,400,350},boostSec[]={2000,1700,1500,1050};
    float force=SfProp(w,kb,secondary?(boosted?boostSec[kind]:normalSec[kind]):(boosted?boostPri[kind]:normalPri[kind]));
    SfKnock(enemy,Origin(owner),force,0);
    unsigned char* p=(unsigned char*)PrivateOf(enemy);
    if((flags&FL_CLIENT)&&p&&Readable(p,0xc90))F<float>(p,0xc8c)=SfProp(w,secondary?(boosted?2968:2688):(boosted?1064:784),boosted?.8f:secondary?.3f:.4f);
    DhBlood(enemy,owner,damage);FvDeal(enemy,owner,damage,false,w);
}
static FvIdentity WwTarget(V3 at,V3 aim,void* owner,void* w)
{
    FvIdentity best;float nearest=8192,cosine=cosf(SfProp(w,3416,6)/RAD);
    ForEntitiesNear(at,nearest,[&](void* enemy){
        if(!SfEnemy(enemy,owner))return;V3 d=Center(enemy)-at;float distance=Len(d);
        if(distance>.001f&&distance<nearest&&(d.x*aim.x+d.y*aim.y+d.z*aim.z)/distance>=cosine&&FvSight(at,enemy,owner)){
            nearest=distance;best=FvId(enemy);
        }
    });return best;
}
static void WwImpact(WwShot& shot,TraceResult& tr)
{
    V3 at=Vec(tr.vecEndPos),d=shot.velocity;float length=Len(d);if(length>.001f)at=at-d*(1/length);
    void* w=shot.weapon.priv;float radius=SfProp(w,504,2)*SF_METER;
    if(!shot.visual)ForEntitiesNear(at,radius,[&](void* enemy){
        if(SfDamageTarget(enemy,shot.owner.edict)&&RvInRadius(enemy,at,radius)&&FvSight(at,enemy,shot.owner.edict))
            WwDamage(w,shot.owner.edict,enemy,false,shot.boosted);
    });
    if(!shot.visual)PhFx(at,"sprites/ef_accelerator_explo.spr",12.0f/30,.5f,12);
    if(shot.visual)PhMove(shot.effect,at);else FvKillFx(shot.effect);
}
static V3 WwMuzzle(void* owner,V3 aim)
{
    float yaw=YawOf(aim)/RAD;V3 right={-sinf(yaw),cosf(yaw),0};
    V3 up={-aim.z*cosf(yaw),-aim.z*sinf(yaw),sqrtf(aim.x*aim.x+aim.y*aim.y)};
    return Eye(owner)+aim*48-right*7-up*6;
}
static void WwLaunch(WwPlayer& s,bool boosted)
{
    void* w=s.weapon.priv;V3 eye=Eye(s.owner.edict),aim=J1Aim(s.owner.edict),at=WwMuzzle(s.owner.edict,aim);
    TraceResult tr={};Trace(eye,at,s.owner.edict,0,tr);at=Vec(tr.vecEndPos);
    float duration=(std::max)(.01f,SfProp(w,448,5));
    FvIdentity effect=SyEffect(at,"models/ef_accelerator.mdl",duration);
    if(FvValid(effect))F<V3>(Vars(effect.edict),EV_ANGLES)={PitchOf(aim),YawOf(aim),0};
    WwShot shot={s.owner,s.weapon,effect,boosted?WwTarget(eye,aim,s.owner.edict,w):FvIdentity(),at,
        aim*(std::max)(1.0f,SfProp(w,392,1800)),Now(),Now(),Now()+duration,boosted,false};
    if(tr.flFraction<1||tr.fStartSolid||tr.fAllSolid)WwImpact(shot,tr);else g_wwShots.push_back(shot);
}
static void WwStorm(WwPlayer& s,bool boosted)
{
    void* w=s.weapon.priv;void* owner=s.owner.edict;V3 eye=Eye(owner),aim=J1Aim(owner);
    float radius=SfProp(w,2352,6)*SF_METER,angle=boosted?360:SfProp(w,2408,120);
    ForEntitiesNear(Origin(owner),radius,[&](void* enemy){
        if(SfDamageTarget(enemy,owner)&&RvInRadius(enemy,Origin(owner),radius)&&
           (boosted||TmInSwing(eye,aim,Center(enemy),radius,angle))&&FvSight(eye,enemy,owner))WwDamage(w,owner,enemy,true,boosted);
    });
    // The 120-degree damage cone is not the visual dispersion angle.
    // The reference shows a compact cloud of short-lived, fast shurikens.
    // The authored model supplies both trails and the rotating shuriken.
    float yaw=YawOf(aim)/RAD;V3 right={-sinf(yaw),cosf(yaw),0};
    V3 up={-aim.z*cosf(yaw),-aim.z*sinf(yaw),sqrtf(aim.x*aim.x+aim.y*aim.y)};
    int count=boosted?16:6;float spread=tanf(15.0f/RAD);
    float speed=(std::max)(1.0f,SfProp(w,392,1800)),life=radius/speed;
    V3 muzzle=WwMuzzle(owner,aim);TraceResult spawn={};Trace(eye,muzzle,owner,0,spawn);muzzle=Vec(spawn.vecEndPos);
    float xs[6],ys[6],minX=1,maxX=-1,minY=1,maxY=-1;
    for(int i=0;i<6;++i){
        float a=i*2.39996323f+fmodf(Now()*7,6.2831853f),r=sqrtf((i+.5f)/6);
        xs[i]=cosf(a)*r;ys[i]=sinf(a)*r;
        minX=(std::min)(minX,xs[i]);maxX=(std::max)(maxX,xs[i]);minY=(std::min)(minY,ys[i]);maxY=(std::max)(maxY,ys[i]);
    }
    for(int i=0;i<count;++i){
        V3 d;
        if(boosted){
            float a=yaw+6.2831853f*i/count,p=(i%2?1:-1)*.25f;
            d={cosf(p)*cosf(a),cosf(p)*sinf(a),sinf(p)};
        }else{
            float x=2*(xs[i]-minX)/(std::max)(.001f,maxX-minX)-1;
            float y=2*(ys[i]-minY)/(std::max)(.001f,maxY-minY)-1;
            d=aim+right*(x*spread)+up*(y*spread);d=d*(1/(std::max)(.001f,Len(d)));
        }
        // Keep a server-linked entity visible across remote snapshot intervals.
        FvIdentity fx=SyEffect(muzzle,"models/ef_accelerator.mdl",life+.12f);
        PhMove(fx,muzzle);
        if(FvValid(fx))F<V3>(Vars(fx.edict),EV_ANGLES)={PitchOf(d),YawOf(d),0};
        g_wwShots.push_back({s.owner,s.weapon,fx,FvIdentity(),muzzle,d*speed,Now(),Now(),Now()+life,boosted,true});
    }
}
static void __fastcall WwPrimary(void* weapon,void* edx)
{
    WwPlayer* s=WwState(weapon);if(s)WwTick(*s);
    unsigned char* w=(unsigned char*)weapon;int before=F<int>(w,0x160);bool boosted=s&&s->boosted;
    if(boosted&&before<=0)F<int>(w,0x160)=1;
    int available=F<int>(w,0x160);g_wwPrimary(weapon,edx);int spent=available-F<int>(w,0x160);
    if(boosted)F<int>(w,0x160)=before;
    if(!s||spent<=0)return;
    if(boosted)F<int>(w,0x160)=before;
    WwEvent(w,s->owner.edict,false,boosted,F<int>(w,0x160)==0);WwLaunch(*s,boosted);WwCharge(*s,spent);
}
static void __fastcall WwSecondary(void* weapon,void* edx)
{
    WwPlayer* s=WwState(weapon);if(s)WwTick(*s);
    unsigned char* w=(unsigned char*)weapon;int before=F<int>(w,0x160);bool boosted=s&&s->boosted;
    if(boosted&&before<=0)F<int>(w,0x160)=4;
    int available=F<int>(w,0x160);g_wwSecondary(weapon,edx);int spent=available-F<int>(w,0x160);
    if(boosted)F<int>(w,0x160)=before;
    if(!s||spent<=0)return;
    if(boosted)F<int>(w,0x160)=before;
    WwEvent(w,s->owner.edict,true,boosted,F<int>(w,0x160)==0);WwStorm(*s,boosted);WwCharge(*s,spent);
}
static void __fastcall WwPostFrame(void* weapon,void* edx)
{
    WwPlayer* s=WwState(weapon);if(s)WwTick(*s);
    if(!s||!s->boosted){g_wwPostFrame(weapon,edx);return;}
    unsigned char* w=(unsigned char*)weapon;int clip=F<int>(w,0x160);
    int& buttons=F<int>(Vars(s->owner.edict),SF_EV_BUTTON);int reload=buttons&8192;
    buttons&=~8192;if(clip<=0)F<int>(w,0x160)=4;
    __try{g_wwPostFrame(weapon,edx);}
    __finally{F<int>(w,0x160)=clip;buttons|=reload;}
}
static void WwFrame()
{
    if(!g_wwPrimary)return;float now=Now();
    for(auto& s:g_ww){
        if(!s.weapon.priv)continue;if(!WwOwns(s.owner,s.weapon)){WwForget(s);continue;}
        WwTick(s);void* active=nullptr;SfActiveClass(s.owner.edict,&active);
        if(active!=s.weapon.priv||!s.boosted){WwRestoreSpeed(s);continue;}
        float& speed=F<float>(Vars(s.owner.edict),EV_MAXSPEED);
        if(!s.setSpeed){s.oldSpeed=speed;s.setSpeed=PhMode(s.weapon.priv,3248,255,330,330);}
        // Respect an independent slow or freeze applied by another weapon/mode.
        if(speed>0&&(fabsf(speed-s.oldSpeed)<.01f||fabsf(speed-s.setSpeed)<.01f))speed=s.setSpeed;
    }
    for(size_t i=0;i<g_wwShots.size();){
        WwShot& shot=g_wwShots[i];bool remove=!WwOwns(shot.owner,shot.weapon)||now>=shot.until;
        if(!remove){
            float dt=(std::max)(0.0f,now-shot.last);shot.last=now;
            if(shot.boosted&&!shot.visual){
                if(!FvValid(shot.target)||!SfEnemy(shot.target.edict,shot.owner.edict)||!FvSight(shot.at,shot.target.edict,shot.owner.edict))shot.target=WwTarget(shot.at,shot.velocity*(1/(std::max)(.001f,Len(shot.velocity))),shot.owner.edict,shot.weapon.priv);
                if(FvValid(shot.target)){V3 d=Center(shot.target.edict)-shot.at;float length=Len(d);if(length>.001f)shot.velocity=d*(Len(shot.velocity)/length);}
            }
            TraceResult tr={};Trace(shot.at,shot.at+shot.velocity*dt,shot.owner.edict,0,tr);
            if(tr.flFraction<1||tr.fStartSolid||tr.fAllSolid){WwImpact(shot,tr);remove=true;}
            else{
                shot.at=Vec(tr.vecEndPos);PhMove(shot.effect,shot.at);
                if(FvValid(shot.effect)){
                    F<V3>(Vars(shot.effect.edict),EV_ANGLES)={PitchOf(shot.velocity),YawOf(shot.velocity),0};
                    {F<float>(Vars(shot.effect.edict),SF_EV_FRAME)=fmodf((now-shot.start)*30*256/25,256.0f);F<float>(Vars(shot.effect.edict),SF_EV_FRAMERATE)=0;}
                }
            }
        }
        if(remove){
            // The visual-only storm already has a short timed server lifetime.
            // Keep the final linked position available to the next network frame.
            if(!shot.visual)FvKillFx(shot.effect);g_wwShots.erase(g_wwShots.begin()+i);
        }else ++i;
    }
}
static void WwPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_wwPrimary)return;
    for(const char* m:{"models/w_accelerator.mdl","models/ef_accelerator.mdl","sprites/ef_accelerator_explo.spr"})model(m);
    for(const char* s:{"weapons/accelerator_a-1.wav","weapons/accelerator_a-2.wav","weapons/accelerator_b-1.wav","weapons/accelerator_b-2.wav","weapons/accelerator_idle.wav"})sound(s);
    for(auto& s:g_ww)s=WwPlayer();g_wwShots.clear();
}
static void FixWindWalker(DWORD delta)
{
    if(g_wwPrimary)return;int installed=0;
    for(DWORD a:{0x11813358UL,0x11813010UL}){
        void** vt=(void**)(a+delta);
        if(!Readable(vt,170*4)||vt[111]!=(void*)(0x10b6e160+delta)||vt[167]!=(void*)(0x10b6d900+delta)||vt[168]!=(void*)(0x10b6df80+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,58*4,PAGE_READWRITE,&old))continue;
        g_wwPrimary=(WeaponFn)vt[167];g_wwSecondary=(WeaponFn)vt[168];g_wwPostFrame=(WeaponFn)vt[111];
        vt[111]=(void*)WwPostFrame;vt[167]=(void*)WwPrimary;vt[168]=(void*)WwSecondary;
        VirtualProtect(vt+111,58*4,old,&old);++installed;
    }
    Log("Wind Walker revision 4: compact fast cloud, authored projectile/trail animation and no-refill boost on %d tables",installed);
}
// Keep native green scope/body/sound and gauge rendering in step with the server.
static WeaponFn g_wwClientThink=nullptr,g_wwClientPost=nullptr;
static DWORD g_wwClientDelta=0;
static void* WwClientSync(void* weapon)
{
    unsigned char* (*local)()=*(unsigned char*(**)())(0x3a83a68+g_wwClientDelta);
    unsigned char* e=local?local():nullptr;int i=e?F<int>(e,0):0;if(i<1||i>32)return nullptr;
    WwPlayer& s=g_ww[i];void* active=nullptr;
    if(!WwOwns(s.owner,s.weapon)){if(auto net=WeaponNet(NetWw,weapon)){
        auto w=(unsigned char*)weapon;F<int>(w,0x160)=net->data[0];F<int>(w,0x1c0)=net->data[1];*(float*)(0x3e30c50+g_wwClientDelta)=net->data[2]/10000.f;return weapon;
    }return nullptr;}SfActiveClass(s.owner.edict,&active);if(active!=s.weapon.priv)return nullptr;
    unsigned char* w=(unsigned char*)weapon;F<int>(w,0x160)=F<int>((unsigned char*)active,0x160);F<int>(w,0x1c0)=s.boosted?1:0;
    float cap=(std::max)(1.0f,SfProp(active,3024,100));
    *(float*)(0x3e30c50+g_wwClientDelta)=s.energy/cap;
    return active;
}
static void __fastcall WwClientThink(void* w,void* edx){WwClientSync(w);g_wwClientThink(w,edx);}
static void __fastcall WwClientPost(void* w,void* edx)
{
    void* server=WwClientSync(w);unsigned char* weapon=(unsigned char*)w;
    unsigned char* player=F<unsigned char*>(weapon,0xd0);
    unsigned char* pev=player?F<unsigned char*>(player,8):nullptr;
    bool boosted=server&&F<int>(weapon,0x1c0)==1;int reload=boosted&&pev?F<int>(pev,SF_EV_BUTTON)&8192:0;
    if(boosted){if(F<int>(weapon,0x160)<=0)F<int>(weapon,0x160)=4;if(pev)F<int>(pev,SF_EV_BUTTON)&=~8192;}
    __try{g_wwClientPost(w,edx);}
    __finally{if(pev)F<int>(pev,SF_EV_BUTTON)|=reload;WwClientSync(w);}
}
typedef bool(__cdecl* WwInfiniteFn)(int);
static WwInfiniteFn g_wwInfinite=nullptr;
static bool __cdecl WwInfinite(int index)
{
    if(index>=1&&index<=32){
        WwPlayer& s=g_ww[index];void* active=nullptr;
        if(s.boosted&&WwOwns(s.owner,s.weapon)){
            SfActiveClass(s.owner.edict,&active);if(active==s.weapon.priv)return true;
        }
    }
    if(auto net=WeaponNet(NetWw)){auto local=*(unsigned char*(__cdecl**)())(0x3a83a68+g_wwClientDelta);auto p=local?local():nullptr;if(p&&F<int>(p,0)==index&&net->data[1])return true;}
    return g_wwInfinite?g_wwInfinite(index):false;
}
static void FixWindWalkerClient(HMODULE client)
{
    DWORD delta=(DWORD)client-0x1900000;
    if(!g_wwInfinite){
        unsigned char* fn=(unsigned char*)(0x2a52d20+delta);
        const unsigned char expected[]={0x55,0x8b,0xec,0x8b,0x4d,0x08};
        if(Readable(fn,6)&&!memcmp(fn,expected,6))g_wwInfinite=(WwInfiniteFn)DetourCdecl(fn,6,(void*)WwInfinite);
        Log("Wind Walker revision 2: native infinity ammo renderer %s",g_wwInfinite?"installed":"unavailable");
    }
    if(g_wwClientThink&&delta==g_wwClientDelta)return;int installed=0;
    for(DWORD a:{0x2fcff08UL,0x2fcfbc0UL}){
        void** vt=(void**)(a+delta);
        if(!Readable(vt,148*4)||vt[111]!=(void*)(0x1f21650+delta)||vt[147]!=(void*)(0x1f21690+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,37*4,PAGE_READWRITE,&old))continue;
        g_wwClientDelta=delta;g_wwClientThink=(WeaponFn)vt[147];g_wwClientPost=(WeaponFn)vt[111];
        vt[111]=(void*)WwClientPost;vt[147]=(void*)WwClientThink;VirtualProtect(vt+111,37*4,old,&old);++installed;
    }
    Log("Wind Walker: native boost scope/body, energy gauge and predicted ammo synchronized on %d tables",installed);
}
