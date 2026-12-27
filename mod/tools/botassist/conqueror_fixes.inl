// USAS-12 Conqueror: the shotgun and RMB animation/cost/cooldown survive.
// Restore the omitted special-ammo recharge, whirlwind and flying hatchet.
static WeaponFn g_cqSecondary=nullptr,g_cqPostFrame=nullptr;
struct CqPlayer {FvIdentity owner,weapon,ring;float refill=0,chargeInterval=0,start=0,until=0,pulse=0;int specialAmmo=-1;};
struct CqAxe {FvIdentity owner,weapon,effect;V3 at,velocity;float start,last,until;};
static CqPlayer g_cq[33];
static std::vector<CqAxe> g_cqAxes;
static bool CqWeapon(void* w)
{
    if(!w || !Readable(w,12))return false;
    DWORD vt=*(DWORD*)w;return vt==0x11932190+g_mpDelta || vt==0x11931d6c+g_mpDelta;
}
static bool CqOwns(const FvIdentity& owner,const FvIdentity& weapon)
{
    return FvValid(owner)&&FvValid(weapon)&&Alive(owner.edict)&&CqWeapon(weapon.priv)&&TmOwner(weapon.priv)==owner.edict;
}
static float CqRechargeInterval(void* w)
{
    // Keep the four-second interval verified in Deathmatch (4: Bot Deathmatch).
    if(GameMode()==1||GameMode()==4)return 4.f;
    float interval=PhMode(w,1004,4,4,4);
    return std::isfinite(interval)&&interval>0.f?interval:4.f;
}
static void CqSyncChargeAmmo(CqPlayer& s,void* w)
{
    if(!FvValid(s.weapon)||s.weapon.priv!=w)return;
    int& ammo=F<int>((unsigned char*)w,0x168);
    if(s.specialAmmo<0)s.specialAmmo=(std::max)(0,ammo);
    ammo=s.specialAmmo;
}
static void CqRememberAmmo(CqPlayer& s,void* w)
{
    if(FvValid(s.weapon)&&s.weapon.priv==w)s.specialAmmo=(std::max)(0,F<int>((unsigned char*)w,0x168));
}
static CqPlayer* CqState(void* w)
{
    void* owner=TmOwner(w);int i=owner?SfIndex(owner):0;
    if(!CqWeapon(w)||i<1||i>32||!Alive(owner))return nullptr;
    CqPlayer& s=g_cq[i];
    if(!CqOwns(s.owner,s.weapon)||s.weapon.priv!=w){
        FvKillFx(s.ring);s=CqPlayer();s.owner=FvId(owner);s.weapon=TmWeaponId(w);
        s.specialAmmo=(std::max)(0,F<int>((unsigned char*)w,0x168));
        s.chargeInterval=CqRechargeInterval(w);
        s.refill=Now()+s.chargeInterval;
    }
    return &s;
}
// The native game may clear +0x168 during weapon updates in PvP.
// Publish the owned counter that is also used for spending and recharge.
static int CqAmmo(void* w)
{
    void* owner=TmOwner(w);int i=owner?SfIndex(owner):0;
    if(i>=1&&i<=32&&g_cq[i].weapon.priv==w&&CqOwns(g_cq[i].owner,g_cq[i].weapon)&&g_cq[i].specialAmmo>=0)
        return g_cq[i].specialAmmo;
    return F<int>((unsigned char*)w,0x168);
}
// Tick the same authoritative clock from both inventory updates and the
// native equipped-weapon callback. A deadline can only award ammo once.
static void CqRecharge(CqPlayer& s,bool active)
{
    void* w=s.weapon.priv;
    CqSyncChargeAmmo(s,w);
    int& ammo=F<int>((unsigned char*)w,0x168);
    int cap=(int)SfProp(w,1172,12);
    if(cap<=0)cap=12;
    float interval=CqRechargeInterval(w),now=Now();
    if(interval!=s.chargeInterval || s.refill>now+interval*2) {
        s.chargeInterval=interval;
        s.refill=now+interval;
    }
    ammo=(std::max)(0,(std::min)(cap,ammo));
    if(ammo>=cap)s.refill=now+interval;
    else if(now>=s.refill){
        int count=(int)((now-s.refill)/interval)+1;
        ammo=(std::min)(cap,ammo+count);
        s.refill+=count*interval;
        if(active)SfSound(s.owner.edict,"weapons/y24s2usas12_ready.wav");
    }
    CqRememberAmmo(s,w);
}
static void CqAnimate(const FvIdentity& fx,float start,float period)
{
    if(!FvValid(fx))return;unsigned char* v=Vars(fx.edict);
    F<float>(v,SF_EV_FRAME)=fmodf((Now()-start)*256/(std::max)(.01f,period),256.0f);
    F<float>(v,SF_EV_FRAMERATE)=0;F<float>(v,SF_EV_ANIMTIME)=Now();
}
static void CqDamage(void* owner,void* enemy,float damage,float duration,float speed, void* weapon)
{
    if(!SfDamageTarget(enemy,owner))return;
    DhBlood(enemy,owner,damage);FvDeal(enemy,owner,damage,false,weapon);
    if(Alive(enemy))FvSlowEnemy(enemy,duration,speed);
}
static void CqImpact(CqAxe& a,TraceResult& tr)
{
    void* w=a.weapon.priv;V3 at=Vec(tr.vecEndPos);
    void* direct=tr.pHit;
    if(direct&&SfDamageTarget(direct,a.owner.edict))
        CqDamage(a.owner.edict,direct,PhMode(w,1788,30,500,1000),SfProp(w,2180,.5f),SfProp(w,2236,100),w);
    float radius=SfProp(w,1956,2.5f)*SF_METER;
    // Offset out of the touched surface so it cannot hide the blast's LOS.
    float speed=Len(a.velocity);V3 direction=speed>.001f?a.velocity*(1/speed):V3{1,0,0};
    V3 blast=at-direction;
    ForEntitiesNear(blast,radius,[&](void* enemy){
        if(!SfDamageTarget(enemy,a.owner.edict)||!RvInRadius(enemy,blast,radius)||!FvSight(blast,enemy,a.owner.edict))return;
        CqDamage(a.owner.edict,enemy,PhMode(w,2012,10,2500,2000),SfProp(w,2180,.5f),SfProp(w,2236,100),w);
    });
    FvIdentity burst=PhFx(at,"sprites/ef_y24s2usas12_hatchet_hit.spr",.6f,SfProp(w,2572,10)*.1f,18);
    SfSound(FvValid(burst)?burst.edict:a.owner.edict,"weapons/y24s2usas12-2_exp.wav");
    // The thrown axe remains visible briefly on the hit surface.
    FvIdentity stuck=SyEffect(at-direction*SfProp(w,2460,10),"models/y24s2usas12_hatchet.mdl",SfProp(w,2516,1.5f));
    if(FvValid(stuck)){F<V3>(Vars(stuck.edict),EV_ANGLES)={PitchOf(direction),YawOf(direction),0};}
    FvKillFx(a.effect);
}
static bool CqCanSpend(void* weapon)
{
    unsigned char* w=(unsigned char*)weapon;
    return F<int>(w,0x168)>=(std::max)(1,(int)SfProp(w,1228,1))&&
        F<float>(w,0x134)<=0&&F<float>(w,0x13c)<=0&&!F<int>(w,0x174);
}
static void __fastcall CqSecondary(void* weapon,void*)
{
    CqPlayer* s=CqState(weapon);if(!s||s->until>Now())return;
    CqSyncChargeAmmo(*s,weapon);if(!CqCanSpend(weapon))return;
    unsigned char* w=(unsigned char*)weapon;
    F<int>(w,0x168)-=(std::max)(1,(int)SfProp(w,1228,1));
    CqRememberAmmo(*s,weapon);
    float now=Now(),duration=(std::max)(.01f,SfProp(w,1676,4));
    s->start=now;s->until=now+duration;s->pulse=now;
    FvKillFx(s->ring);s->ring=SyEffect(Origin(s->owner.edict),"models/y24s2usas12_hatchet_slash.mdl",duration);
    SfSound(s->owner.edict,"weapons/y24s2usas12_axe_whirlwind.wav");
    if(g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,0,0);
    float cycle=SfProp(w,1452,.25f);ImTimer(w,0x134,cycle);ImTimer(w,0x13c,cycle);
}
static void CqThrow(void* weapon,void* edx)
{
    CqPlayer* s=CqState(weapon);if(!s)return;
    CqSyncChargeAmmo(*s,weapon);if(!CqCanSpend(weapon))return;
    unsigned char* w=(unsigned char*)weapon;int before=F<int>(w,0x168);
    g_cqSecondary(weapon,edx); // native throw animation 5, SP cost and .5s timers
    if(F<int>(w,0x168)>=before){
        // The server owns the accepted special shot even if the native mode
        // has no special-ammo entry. Preserve its recovery and consume the cost.
        F<int>(w,0x168)=before-(std::max)(1,(int)SfProp(w,1228,1));
        float cycle=(std::max)(.01f,SfProp(w,1732,.5f));
        ImTimer(w,0x134,cycle);ImTimer(w,0x13c,cycle);ImTimer(w,0x144,(std::max)(cycle,SfProp(w,836,.5f)));
    }
    F<int>(w,0x168)=before-(std::max)(1,(int)SfProp(w,1228,1));
    CqRememberAmmo(*s,weapon);
    // Client suppresses special-attack prediction. Send the accepted throw
    // to the owner as well, instead of skipping the predicting local player.
    if(g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,5,0);
    float now=Now();
    if(g_cqAxes.size()>=512)return;
    V3 eye=Eye(s->owner.edict),aim=J1Aim(s->owner.edict);
    TraceResult tr={};Trace(eye,eye+aim*20,s->owner.edict,0,tr);
    bool water=F<int>(Vars(s->owner.edict),0x1f0 /* waterlevel */)>=2;
    float speed=SfProp(w,water?2348:2292,water?1500:2000);
    CqAxe a={s->owner,s->weapon,SyEffect(Vec(tr.vecEndPos),"models/y24s2usas12_hatchet.mdl",SfProp(w,2404,5)),
        Vec(tr.vecEndPos),aim*speed,now,now,now+SfProp(w,2404,5)};
    SfSound(s->owner.edict,"weapons/y24s2usas12-2.wav");
    if(tr.flFraction<1||tr.fStartSolid||tr.fAllSolid)CqImpact(a,tr);else g_cqAxes.push_back(a);
}
static void __fastcall CqPostFrame(void* weapon,void* edx)
{
    CqPlayer* s=CqState(weapon);if(!s){g_cqPostFrame(weapon,edx);return;}
    CqRecharge(*s,true);
    int& buttons=F<int>(Vars(s->owner.edict),SF_EV_BUTTON);
    int combo=buttons&(SF_IN_ATTACK2|1);
    if(combo&SF_IN_ATTACK2){
        // Summon once per whirlwind, then use LMB as the throw trigger.
        if(s->until<=Now())CqSecondary(weapon,edx);
        if(combo&1)CqThrow(weapon,edx);
        buttons&=~(SF_IN_ATTACK2|1);
    }else combo=0;
    __try{g_cqPostFrame(weapon,edx);}
    __finally{buttons|=combo;CqSyncChargeAmmo(*s,weapon);}
}
static void CqFrame()
{
    if(!g_cqSecondary)return;float now=Now();
    for(int i=1;i<=32;++i){
        void* owner=SfPlayerAt(i),*active=nullptr;
        bool here=owner&&!*(int*)owner&&PrivateOf(owner); // (somebody who is coming in or has just left has nothing to look at)
        if(here&&Alive(owner))SfActiveClass(owner,&active);
        void* owned=!here?nullptr:CqWeapon(active)?active:SfOwnedWeapon(owner,CqWeapon);
        if(owned)CqState(owned);
        CqPlayer& s=g_cq[i];
        if(!CqOwns(s.owner,s.weapon)){
            FvKillFx(s.ring);s=CqPlayer();continue;
        }
        void* w=s.weapon.priv;CqRecharge(s,active==w);
        if(active!=w||now>=s.until){FvKillFx(s.ring);s.ring=FvIdentity();s.until=0;continue;}
        PhMove(s.ring,Origin(owner));CqAnimate(s.ring,s.start,SfProp(w,1676,4));
        if(now<s.pulse)continue;
        s.pulse=now+(std::max)(.01f,SfProp(w,1452,.25f));
        V3 at=Origin(owner);float radius=SfProp(w,1508,7)*SF_METER;
        ForEntitiesNear(at,radius,[&](void* enemy){
            if(SfDamageTarget(enemy,owner)&&RvInRadius(enemy,at,radius)&&FvSight(at,enemy,owner))
                CqDamage(owner,enemy,PhMode(w,1284,10,250,200),SfProp(w,1564,1),SfProp(w,1620,150),w);
        });
    }
    for(size_t i=0;i<g_cqAxes.size();){
        CqAxe& a=g_cqAxes[i];
        if(!CqOwns(a.owner,a.weapon)||now>=a.until){FvKillFx(a.effect);g_cqAxes.erase(g_cqAxes.begin()+i);continue;}
        float dt=(std::max)(0.0f,now-a.last);a.last=now;
        TraceResult tr={};Trace(a.at,a.at+a.velocity*dt,a.owner.edict,0,tr);
        if(tr.flFraction<1||tr.fStartSolid||tr.fAllSolid){CqImpact(a,tr);g_cqAxes.erase(g_cqAxes.begin()+i);continue;}
        a.at=Vec(tr.vecEndPos);PhMove(a.effect,a.at);CqAnimate(a.effect,a.start,1);
        if(FvValid(a.effect))F<V3>(Vars(a.effect.edict),EV_ANGLES)={PitchOf(a.velocity),YawOf(a.velocity),0};
        ++i;
    }
}
static void CqPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_cqSecondary)return;
    for(const char* n:{"models/y24s2usas12_hatchet.mdl","models/y24s2usas12_hatchet_slash.mdl","sprites/ef_y24s2usas12_hatchet_hit.spr"})model(n);
    for(const char* n:{"weapons/y24s2usas12-2.wav","weapons/y24s2usas12-2_exp.wav","weapons/y24s2usas12_axe_whirlwind.wav","weapons/y24s2usas12_ready.wav"})sound(n);
    for(auto& s:g_cq)s=CqPlayer();g_cqAxes.clear();
}
static void FixConqueror(DWORD delta)
{
    if(g_cqSecondary)return;int installed=0;
    for(DWORD a:{0x11932190UL,0x11931d6cUL}){
        void** vt=(void**)(a+delta);
        if(!Readable(vt,179*4)||vt[111]!=(void*)(0x11528830+delta)||vt[167]!=(void*)(0x112d9dc0+delta)||vt[168]!=(void*)(0x112d9e60+delta)||vt[178]!=(void*)(0x112d9e20+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,58*4,PAGE_READWRITE,&old))continue;
        g_cqSecondary=(WeaponFn)vt[168];g_cqPostFrame=(WeaponFn)vt[111];
        vt[168]=(void*)CqSecondary;vt[111]=(void*)CqPostFrame;
        VirtualProtect(vt+111,58*4,old,&old);++installed;
    }
    Log("USAS-12 Conqueror revision 4: authoritative special animations; RMB summons and RMB+LMB throws on %d tables",installed);
}

// The authored viewmodel has hands (base 1) and light_on (base 2).
// Keep the original ready-sound logic; drive the missing glow bodygroup.
static DWORD g_cqcDelta=0;
static WeaponFn g_cqcThink=nullptr,g_cqcPostFrame=nullptr;
typedef void(__cdecl* CqcStudioFn)(int bodypart);
static bool BpSelectModel(unsigned char* header,unsigned char* entity,int part,CqcStudioFn draw);
static bool AcSelectModel(unsigned char* header,unsigned char* entity,int part,CqcStudioFn draw);
static bool FfSelectModel(unsigned char* header,unsigned char* entity,int part,CqcStudioFn draw);
static bool WaSelectArm(unsigned char* header,unsigned char* entity,int part,CqcStudioFn draw); // woman_arm.inl
static void FgSelectSkin(unsigned char* header,unsigned char* entity);
static void SboSelectSkin(unsigned char* header,unsigned char* entity);
static void PmSelectSkin(unsigned char* header,unsigned char* entity);
static void GncSelectSkin(unsigned char* header,unsigned char* entity);
static void WpSelectSkin(unsigned char* header,unsigned char* entity);
static void AsuSelectSkin(unsigned char* header,unsigned char* entity);
static void InkSelectSkin(unsigned char* header,unsigned char* entity);
static bool SboSelectModel(unsigned char* header,unsigned char* entity,int part,CqcStudioFn setup);
static CqcStudioFn g_cqcStudio=nullptr;
static DWORD g_cqcStudioDelta=0;
typedef unsigned char*(__cdecl* CqcEntityFn)();
static CqcEntityFn g_cqcLocalPlayer=nullptr,g_cqcViewModel=nullptr;
static void* CqcAuthority()
{
    unsigned char* local=g_cqcLocalPlayer?g_cqcLocalPlayer():nullptr;
    int i=local&&Readable(local,4)?F<int>(local,0):0;
    if(i<1||i>32)return nullptr;
    CqPlayer& s=g_cq[i];if(!CqOwns(s.owner,s.weapon))return nullptr;
    void* active=nullptr;SfActiveClass(s.owner.edict,&active);
    return active==s.weapon.priv?active:nullptr;
}
static void* CqcSyncAmmo(void* weapon)
{
    void* server=CqcAuthority();
    auto net=server?nullptr:WeaponNet(NetCq,weapon);
    if(server||net){
        int ammo=server?CqAmmo(server):net->data[0];
        F<int>((unsigned char*)weapon,0x168)=ammo;
        int needed=server?(int)SfProp(server,1228,1):net->data[1];
        F<unsigned char>((unsigned char*)weapon,0x220)=ammo>=(std::max)(1,needed);
        // The native client accessor (025d04c0) reloads +168 from this
        // HUD entry during Think; synchronizing only the weapon lost the charge.
        int id=F<int>((unsigned char*)weapon,0xe4);
        if(id>0&&id<0x2e7){auto cache=(unsigned char*)(0x39f1348+g_cqcDelta+id*0x30c+0xa4);if(Readable(cache,4))F<int>(cache,0)=ammo;}
    }
    return server;
}
static int CqcBody(int body,int ammo,int needed)
{
    return (body&~2)|(ammo>=(std::max)(1,needed)?2:0);
}
static bool CqcLightPart(unsigned char* header,int part)
{
    if(!header||!Readable(header,244)||memcmp(header,"IDST",4)||
       !strstr((const char*)header+8,"v_y24s2usas12"))return false;
    int count=F<int>(header,0xcc),offset=F<int>(header,0xd0);
    if(part<0||part>=count||offset<244)return false;
    unsigned char* bp=header+offset+part*76;
    return Readable(bp,76)&&!strcmp((const char*)bp,"light_on")&&F<int>(bp,64)==2&&F<int>(bp,68)==2;
}
static void CqcSelectLight(unsigned char* header,unsigned char* entity,int part,CqcStudioFn draw)
{
    if(!entity||!Readable(entity,0x348)||!CqcLightPart(header,part)){draw(part);return;}
    void* server=CqcAuthority();
    int ammo=server?CqAmmo(server):0;
    int needed=server?(int)SfProp(server,1228,1):1;
    if(!server)if(auto net=WeaponNet(NetCq)){ammo=net->data[0];needed=net->data[1];}
    int original=F<int>(entity,0x344);
    F<int>(entity,0x344)=CqcBody(original,ammo,needed);
    // R_StudioSetupModel reads the current entity and commits the selected
    // submodel to engine rendering globals. Restore entity state afterwards.
    draw(part);
    static int reports=0;
    if(reports<4){Log("Conqueror light_on draw: charge %d, body %d -> %d",ammo,original,F<int>(entity,0x344));++reports;}
    F<int>(entity,0x344)=original;
}
static void __cdecl CqcStudioModel(int part)
{
    unsigned char* header=*(unsigned char**)(0x3d791bc+g_cqcStudioDelta);
    unsigned char* entity=*(unsigned char**)(0x4ba4a98+g_cqcStudioDelta);
    FgSelectSkin(header,entity);
    SboSelectSkin(header,entity);
    PmSelectSkin(header,entity);
    GncSelectSkin(header,entity);
    WpSelectSkin(header,entity);
    AsuSelectSkin(header,entity);
    InkSelectSkin(header,entity);
    GbSelectSkin(header,entity);
    if(WaSelectArm(header,entity,part,g_cqcStudio))return;
    if(SboSelectModel(header,entity,part,g_cqcStudio))return;
    if(AcSelectModel(header,entity,part,g_cqcStudio))return;
    if(BpSelectModel(header,entity,part,g_cqcStudio))return;
    if(FfSelectModel(header,entity,part,g_cqcStudio))return;
    CqcSelectLight(header,entity,part,g_cqcStudio);
}
static void FixConquerorStudio()
{
    if(g_cqcStudio)return;HMODULE hw=GetModuleHandleA("hw.dll");if(!hw)return;
    DWORD delta=(DWORD)hw-0x1d00000;
    unsigned char* fn=(unsigned char*)(0x2463c30+delta);
    const unsigned char expected[]={0x55,0x8b,0xec,0x8b,0x45,0x08};
    if(!Readable(fn,6)||memcmp(fn,expected,6)){Log("Conqueror glow: unexpected model selector; hook skipped");return;}
    g_cqcStudioDelta=delta;
    g_cqcStudio=(CqcStudioFn)DetourCdecl(fn,6,(void*)CqcStudioModel);
    Log("Conqueror glow revision 4: authored light_on submodel selected at render time (%s)",g_cqcStudio?"installed":"failed");
}
static void CqcGlow(void* weapon,int needed)
{
    unsigned char* w=(unsigned char*)weapon;
    unsigned char* pev=w&&Readable(w,0x16c)?F<unsigned char*>(w,8):nullptr;
    if(pev&&Readable(pev,0x128))F<int>(pev,0x124)=CqcBody(F<int>(pev,0x124),F<int>(w,0x168),needed);
    // CSNZ entity delta table: sequence +0x2c, body +0x70.
    // Native viewmodel sequence is +0x300, hence curstate.body is +0x344.
    // Weapon pev->body alone never updates this displayed entity.
    if(!CqcAuthority()&&!WeaponNet(NetCq,weapon))return;
    unsigned char* vm=g_cqcViewModel?g_cqcViewModel():nullptr;
    if(vm&&Readable(vm,0x348))F<int>(vm,0x344)=CqcBody(F<int>(vm,0x344),F<int>(w,0x168),needed);
}
static void __fastcall CqcThink(void* weapon,void* edx)
{
    void* server=CqcSyncAmmo(weapon);
    g_cqcThink(weapon,edx);
    server=CqcSyncAmmo(weapon);
    // Native Think 0x24e78f0 sets this byte from ammo >= NeedSPAmmo.
    unsigned char* w=(unsigned char*)weapon;
    CqcGlow(weapon,server?(int)SfProp(server,1228,1):WeaponNet(NetCq,weapon)?WeaponNet(NetCq,weapon)->data[1]:F<unsigned char>(w,0x220)?1:0x7fffffff);
}
static void __fastcall CqcPostFrame(void* weapon,void* edx)
{
    unsigned char* w=(unsigned char*)weapon;void* server=CqcSyncAmmo(weapon);
    unsigned char* player=F<unsigned char*>(w,0xd0);
    unsigned char* pev=player?F<unsigned char*>(player,8):nullptr;
    if(!pev){g_cqcPostFrame(weapon,edx);return;}
    int& buttons=F<int>(pev,SF_EV_BUTTON);int saved=buttons&(SF_IN_ATTACK2|1);
    bool special=(saved&SF_IN_ATTACK2)!=0;
    if(special){
        buttons&=~(SF_IN_ATTACK2|1);
        // Preserve the server's throw recovery/idle deadline. At zero ammo
        // the native client's secondary-failure path must not fall into LMB.
        if(server)for(int off:{0x134,0x13c,0x144})F<float>(w,off)=F<float>((unsigned char*)server,off);
    }
    __try{g_cqcPostFrame(weapon,edx);}
    __finally{if(special)buttons|=saved;}
    server=CqcSyncAmmo(weapon);
    CqcGlow(weapon,server?(int)SfProp(server,1228,1):WeaponNet(NetCq,weapon)?WeaponNet(NetCq,weapon)->data[1]:F<unsigned char>(w,0x220)?1:0x7fffffff);
}
static void FixConquerorClientModels(HMODULE client)
{
    FixConquerorStudio();
    DWORD delta=(DWORD)client-0x1900000;
    if(g_cqcThink&&delta==g_cqcDelta)return;int installed=0;
    for(DWORD a:{0x309d500UL,0x309d0dcUL}){
        void** vt=(void**)(a+delta);
        if(!Readable(vt,148*4)||vt[147]!=(void*)(0x24e78f0+delta)||vt[111]!=(void*)(0x25cfe00+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,37*4,PAGE_READWRITE,&old))continue;
        g_cqcDelta=delta;g_cqcThink=(WeaponFn)vt[147];g_cqcPostFrame=(WeaponFn)vt[111];
        g_cqcLocalPlayer=*(CqcEntityFn*)(0x3a83a68+delta);g_cqcViewModel=*(CqcEntityFn*)(0x3a83a6c+delta);
        vt[147]=(void*)CqcThink;vt[111]=(void*)CqcPostFrame;
        VirtualProtect(vt+111,37*4,old,&old);++installed;
    }
    Log("USAS-12 Conqueror client revision 3: combo prediction blocked, local ammo synchronized, rendered viewmodel body +0x344 on %d tables",installed);
}
