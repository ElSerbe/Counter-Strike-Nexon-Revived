// OICW Hellfire / shiftexpar. Secondary only updates timers; custom charge
// and entity logic are absent. Retain the native rifle, reload and events.
static WeaponFn g_hfPost=nullptr;
struct HfPlayer {
    FvIdentity owner,weapon,victim;
    V3 markAt;
    float recharge=0,markStart=0,last=0,next=0;
    int combo=0,buttons=0;
    bool ready=false,flying=false,marked=false,killed=false;
};
struct HfShot {FvIdentity owner,weapon,effect;V3 at,velocity;float last,until;};
static HfPlayer g_hf[33];
static std::vector<HfShot> g_hfShots;
static bool HfWeapon(void* w)
{
    if(!w||!Readable(w,12))return false;DWORD vt=*(DWORD*)w;
    return vt==0x118a28ac+g_mpDelta||vt==0x118a2564+g_mpDelta;
}
static bool HfOwns(const HfPlayer& s)
{
    return FvValid(s.owner)&&FvValid(s.weapon)&&Alive(s.owner.edict)&&HfWeapon(s.weapon.priv)&&TmOwner(s.weapon.priv)==s.owner.edict;
}
static bool HfActive(const HfPlayer& s)
{
    if(!HfOwns(s))return false;void* w=nullptr;SfActiveClass(s.owner.edict,&w);return w==s.weapon.priv;
}
static void HfEvent(HfPlayer& s,int kind,float duration=0,int target=0)
{
    if(!FvValid(s.owner))return;PlaybackEventFn fn=*(PlaybackEventFn*)(MP_PLAYBACK_EVENT+g_mpDelta);
    unsigned short ev=*(unsigned short*)(0x12058e0c+g_mpDelta);float zero[3]={};
    // client 028eff20 reads event_args_t +0x44: bparam2, NOT iparam2
    // (+0x3c). Zero selects native rifle fire. Misrouting a gauge update
    // there plays an unsolicited shot and never reaches the HUD code.
    // bparam2: 3=mark/right gauge, 4=remove, 6=recharge, 7=ready sound.
    // fparam1 (+0x30)=duration; iparam1 (+0x38)=marked entity index.
    if(fn&&ev)fn(2,s.owner.edict,ev,0,zero,zero,duration,0,target,0,0,kind);
}
static float HfRechargeTime(const HfPlayer& s)
{
    void* w=s.weapon.priv;int combo=(std::min)(s.combo,(int)SfProp(w,1176,5));
    return (std::max)(SfProp(w,1120,4),PhMode(w,952,9,9,9)-combo*SfProp(w,1232,1));
}
static void HfRecharge(HfPlayer& s)
{
    float duration=HfRechargeTime(s);s.ready=false;s.flying=false;s.marked=false;s.killed=false;
    s.victim=FvIdentity();s.recharge=Now()+duration;s.combo=0;
    HfEvent(s,6,duration);F<int>((unsigned char*)s.weapon.priv,0x168)=0;
}
static void HfRemoveMark(HfPlayer& s)
{
    if(s.marked&&FvValid(s.victim)&&g_IndexOfEdict)HfEvent(s,4,0,g_IndexOfEdict(s.victim.edict));
    s.marked=false;s.killed=false;s.victim=FvIdentity();
}
static HfPlayer* HfState(void* w)
{
    if(!HfWeapon(w))return nullptr;void* owner=TmOwner(w);int i=owner?SfIndex(owner):0;
    if(i<1||i>32||!Alive(owner))return nullptr;HfPlayer& s=g_hf[i];
    if(!HfOwns(s)||s.weapon.priv!=w){HfRemoveMark(s);s=HfPlayer();s.owner=FvId(owner);s.weapon=TmWeaponId(w);s.last=Now();HfRecharge(s);}
    return &s;
}
static bool HfCanMark(){return CoopMode()||ZombieMode(GameMode())||GameMode()==MODE_TRAINING;}
static void HfMark(HfPlayer& s,void* enemy)
{
    s.victim=FvId(enemy);s.markAt=Center(enemy);s.markStart=Now();s.marked=true;s.killed=false;++s.combo;
    HfEvent(s,3,SfProp(s.weapon.priv,2240,3.2f),g_IndexOfEdict?g_IndexOfEdict(enemy):0);
}
static void HfBurst(V3 at,void* owner)
{
    FvIdentity fx=PhFx(at,"sprites/ef_shiftexpar_exp.spr",.6f,1.3f,18);
    if(FvValid(fx))F<V3>(Vars(fx.edict),SF_EV_SCALE)={1.3f,1.3f,1.3f};
    SfSound(FvValid(fx)?fx.edict:owner,"weapons/shiftexpar_exp.wav");
}
static void HfBlast(HfPlayer& s,V3 at,bool chain,void* previous=nullptr)
{
    void* w=s.weapon.priv;float radius=SfProp(w,chain?1792:1456,chain?7:5)*SF_METER;
    int stage=(std::min)(5,(std::max)(0,(int)((Now()-s.markStart)/(std::max)(.01f,SfProp(w,2184,.5f)))));
    float damage=chain?PhMode(w,1848,10,3020,2500)+stage*PhMode(w,2016,6,2200,4500):PhMode(w,1512,40,14020,25000);
    HfBurst(at,s.owner.edict);
    std::vector<FvIdentity> survivors;
    ForEntitiesNear(at,radius,[&](void* enemy){
        if(!SfDamageTarget(enemy,s.owner.edict)||!RvInRadius(enemy,at,radius)||!FvSight(at,enemy,s.owner.edict))return;
        FvIdentity id=FvId(enemy);DhBlood(enemy,s.owner.edict,damage);FvDeal(enemy,s.owner.edict,damage,false,s.weapon.priv);
        if(FvValid(id)&&Alive(enemy)){
            if(!chain)FvSlowEnemy(enemy,SfProp(w,1680,1.2f),SfProp(w,1736,100));
            if(enemy!=previous)survivors.push_back(id);
        }
    });
    // Exactly one mark is transferred. The previous bearer cannot immediately
    // receive its own mark; two living enemies can pass it back and forth.
    void* target=nullptr;float nearest=1e30f;
    for(auto& id:survivors)if(FvValid(id)&&SfEnemy(id.edict,s.owner.edict)){float d=Len(Center(id.edict)-at);if(d<nearest){nearest=d;target=id.edict;}}
    if(target&&HfCanMark())HfMark(s,target);else HfRecharge(s);
}
static void HfDetonate(HfPlayer& s)
{
    if(!s.marked)return;V3 at=s.markAt;void* previous=FvValid(s.victim)?s.victim.edict:nullptr;
    HfRemoveMark(s);HfBlast(s,at,true,previous);
}
static void HfUpdate(HfPlayer& s)
{
    float now=Now();if(!HfOwns(s))return;
    if(s.marked){
        if(!FvValid(s.victim)||!SfEnemy(s.victim.edict,s.owner.edict)){
            if(s.killed&&FvValid(s.victim)){HfDetonate(s);}else{HfRemoveMark(s);HfRecharge(s);}
        }else{
            s.markAt=Center(s.victim.edict);
            if(now-s.markStart>=SfProp(s.weapon.priv,2240,3.2f))HfDetonate(s);
        }
    }else if(!s.flying&&!s.ready&&now>=s.recharge){s.ready=true;HfEvent(s,7);}
    F<int>((unsigned char*)s.weapon.priv,0x168)=s.ready?1:0;s.last=now;
}
static void __fastcall HfSecondary(void* weapon,void*)
{
    HfPlayer* s=HfState(weapon);if(!s||!HfActive(*s))return;HfUpdate(*s);
    unsigned char* w=(unsigned char*)weapon;
    if(Now()<s->next||F<int>(w,0x174)||F<float>(w,0x134)>0||F<float>(w,0x13c)>0)return;
    if(s->marked){
        if(Now()-s->markStart<SfProp(w,2184,.5f))return;
        HfDetonate(*s);if(g_sendWeaponAnim)g_sendWeaponAnim(w,nullptr,3,0);
    }else{
        if(!s->ready||s->flying)return;
        V3 eye=Eye(s->owner.edict),direction=J1Aim(s->owner.edict);TraceResult tr={};
        Trace(eye,eye+direction*16,s->owner.edict,0,tr);V3 at=Vec(tr.vecEndPos);
        FvIdentity fx=PhFx(at,"sprites/ef_shiftexpar_icon2.spr",5,.14f,90,true);
        if(!FvValid(fx))return;
        F<V3>(Vars(fx.edict),SF_EV_SCALE)={.14f,.14f,.14f};
        g_hfShots.push_back({s->owner,s->weapon,fx,at,direction*SfProp(w,1344,1300),Now(),Now()+5});
        s->ready=false;s->flying=true;s->combo=0;F<int>(w,0x168)=0;
        if(g_sendWeaponAnim)g_sendWeaponAnim(w,nullptr,2,0);HfEvent(*s,1);
    }
    float cycle=(std::max)(.15f,SfProp(w,1288,0));s->next=Now()+cycle;
    ImTimer(w,0x134,cycle);ImTimer(w,0x13c,cycle);ImTimer(w,0x144,1.03f);
}
static void __fastcall HfPost(void* w,void* edx)
{
    HfPlayer* s=HfState(w);if(s)HfUpdate(*s);g_hfPost(w,edx);
}
static void HfFrame()
{
    if(!g_hfPost)return;float now=Now();
    for(auto& s:g_hf){if(!s.owner.edict)continue;if(!HfOwns(s)){HfRemoveMark(s);s=HfPlayer();continue;}HfUpdate(s);}
    for(size_t i=0;i<g_hfShots.size();){HfShot& a=g_hfShots[i];int index=FvValid(a.owner)?SfIndex(a.owner.edict):0;
        HfPlayer* s=index?&g_hf[index]:nullptr;
        if(!s||!HfOwns(*s)||s->weapon.priv!=a.weapon.priv||!FvValid(a.weapon)||!FvValid(a.effect)||now>=a.until){
            FvKillFx(a.effect);if(s&&HfOwns(*s)&&s->weapon.priv==a.weapon.priv&&s->flying)HfRecharge(*s);
            g_hfShots.erase(g_hfShots.begin()+i);continue;
        }
        float remain=(std::max)(0.0f,now-a.last);bool impact=false;
        // Sweep short ballistic segments even after a long frame; never skip
        // collision or discard elapsed flight time during a server hitch.
        for(int k=0;k<256&&remain>0&&!impact;++k){float dt=(std::min)(remain,.015f);V3 next=a.at+a.velocity*dt;
            TraceResult tr={};Trace(a.at,next,a.owner.edict,0,tr);
            if(tr.flFraction<1||tr.fStartSolid||tr.fAllSolid){
                float speed=Len(a.velocity);V3 back=speed>.001f?a.velocity*(1/speed):V3{1,0,0};
                V3 at=Vec(tr.vecEndPos)-back*2;FvKillFx(a.effect);s->flying=false;HfBlast(*s,at,false);impact=true;
            }else{a.at=next;a.velocity.z-=800*SfProp(a.weapon.priv,1400,.5f)*dt;remain-=dt;}
        }
        a.last=now;if(impact){g_hfShots.erase(g_hfShots.begin()+i);continue;}PhMove(a.effect,a.at);++i;
    }
}
// Defer a bearer killed by the owner's attacks to HfFrame: a blast must not
// recursively modify weapon state while the engine is still in TakeDamage.
static void HfAfterDamage(void* victim,void* attacker)
{
    unsigned char* p=(unsigned char*)victim;unsigned char* v=p?F<unsigned char*>(p,8):nullptr;
    if(!v||F<float>(v,EV_HEALTH)>0)return;void* e=F<void*>(v,EV_CONTAINING_ENTITY);
    for(auto& s:g_hf)if(s.marked&&FvValid(s.victim)&&s.victim.edict==e&&HfOwns(s)){
        s.markAt=Center(e);s.killed=attacker==Vars(s.owner.edict);
    }
}
static void SafeHfAfterDamage(void* victim,void* attacker){__try{HfAfterDamage(victim,attacker);}__except(EXCEPTION_EXECUTE_HANDLER){}}
static void HfPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_hfPost)return;
    for(const char* a:{"sprites/ef_shiftexpar_exp.spr","sprites/ef_shiftexpar_icon.spr","sprites/ef_shiftexpar_icon2.spr"})model(a);
    for(const char* a:{"weapons/shiftexpar-2.wav","weapons/shiftexpar_fx.wav","weapons/shiftexpar_exp.wav","weapons/shiftexpar_fire.wav","weapons/shiftexpar_draw.wav","weapons/shiftexpar_clipin.wav","weapons/shiftexpar_clipout.wav"})sound(a);
    for(auto& s:g_hf)s=HfPlayer();g_hfShots.clear();
}
static void FixHellfire(DWORD delta)
{
    if(g_hfPost)return;int installed=0;
    for(DWORD a:{0x118a28acUL,0x118a2564UL}){void** vt=(void**)(a+delta);
        if(!Readable(vt,170*4)||vt[111]!=(void*)(0x10b6e160+delta)||vt[167]!=(void*)(0x10f617f0+delta)||vt[168]!=(void*)(0x10f62020+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,58*4,PAGE_READWRITE,&old))continue;
        g_hfPost=(WeaponFn)vt[111];vt[111]=(void*)HfPost;vt[168]=(void*)HfSecondary;VirtualProtect(vt+111,58*4,old,&old);++installed;
    }
    Log("OICW Hellfire revision 2: event selector corrected to bparam2; phantom rifle events removed and native gauges restored on %d tables",installed);
}
static WeaponFn g_hfcPost=nullptr;static DWORD g_hfcDelta=0;
static HfPlayer* HfClientState()
{
    CqcEntityFn local=*(CqcEntityFn*)(0x3a83a68+g_hfcDelta);unsigned char* e=local?local():nullptr;
    int i=e?F<int>(e,0):0;if(i<1||i>32)return nullptr;return HfActive(g_hf[i])?&g_hf[i]:nullptr;
}
static void __fastcall HfClientPost(void* weapon,void* edx)
{
    HfPlayer* s=HfClientState();unsigned char* w=(unsigned char*)weapon;
    unsigned char* player=F<unsigned char*>(w,0xd0),*v=player?F<unsigned char*>(player,8):nullptr;
    if(!s||!v){g_hfcPost(weapon,edx);return;}
    int saved=F<int>(v,SF_EV_BUTTON)&SF_IN_ATTACK2;F<int>(v,SF_EV_BUTTON)&=~SF_IN_ATTACK2;
    if(saved)for(int off:{0x134,0x13c,0x144})F<float>(w,off)=F<float>((unsigned char*)s->weapon.priv,off);
    // Native primary prediction remains responsive. The absent secondary must
    // not run its zero-cycle stub, or fall through into rifle fire on RMB+LMB.
    int primary=saved?(F<int>(v,SF_EV_BUTTON)&1):0;if(saved)F<int>(v,SF_EV_BUTTON)&=~1;
    __try{g_hfcPost(weapon,edx);}__finally{F<int>(v,SF_EV_BUTTON)|=saved|primary;}
    F<int>(w,0x168)=s->ready?1:0;
    if(saved)for(int off:{0x134,0x13c,0x144})F<float>(w,off)=F<float>((unsigned char*)s->weapon.priv,off);
}
static void FixHellfireClient(HMODULE client)
{
    DWORD delta=(DWORD)client-0x1900000;if(g_hfcPost&&g_hfcDelta==delta)return;int installed=0;
    for(DWORD a:{0x3031428UL,0x30310c4UL}){void** vt=(void**)(a+delta);
        if(!Readable(vt,169*4)||vt[111]!=(void*)(0x22429d0+delta)||vt[168]!=(void*)(0x2242920+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,4,PAGE_READWRITE,&old))continue;g_hfcDelta=delta;g_hfcPost=(WeaponFn)vt[111];vt[111]=(void*)HfClientPost;VirtualProtect(vt+111,4,old,&old);++installed;
    }
    Log("OICW Hellfire: authoritative secondary prediction on %d client tables",installed);
}
