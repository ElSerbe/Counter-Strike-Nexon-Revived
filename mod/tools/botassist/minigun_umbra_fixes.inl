// M134 Minigun Umbra. The weapon references three shadow entity classes that
// are absent from this mp.dll. Preserve its primary/spin/reload and SP cost;
// restore bounded effect soldiers, firing and rockets without player bots.
static WeaponFn g_umSecondary=nullptr;
struct UmUser {FvIdentity owner,weapon;float last=0,remainder=0;};
struct UmContribution {FvIdentity owner,weapon;float time;};
struct UmMark {FvIdentity victim;V3 at;float time;std::vector<UmContribution> hits;};
struct UmDeath {FvIdentity owner,weapon;V3 at;int kind;};
struct UmShadow {FvIdentity owner,weapon,body,gun;V3 at,direction,aimAt;int kind,sequence=-1;float start,until,enabled,shootUntil,nextShot,animUntil=0,animStart=0;bool fired=false;};
struct UmRocket {FvIdentity owner,weapon,effect;V3 at,direction;float last,until;};
static UmUser g_um[33];
static std::vector<UmMark> g_umMarks;
static std::vector<UmDeath> g_umDeaths;
static std::vector<UmShadow> g_umShadows;
static std::vector<UmRocket> g_umRockets;
static FvIdentity g_umCreditOwner,g_umCreditWeapon;
static bool UmWeapon(void* w)
{
    if(!w || !Readable(w,12))return false;DWORD vt=*(DWORD*)w;
    return vt==0x11834aa4+g_mpDelta || vt==0x11834738+g_mpDelta;
}
static bool UmOwns(const FvIdentity& owner,const FvIdentity& weapon)
{
    return FvValid(owner) && FvValid(weapon) && Alive(owner.edict) && UmWeapon(weapon.priv) && TmOwner(weapon.priv)==owner.edict;
}
static void UmPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_umSecondary)return;
    for(const char* m:{"models/player/spetsnaz/spetsnaz.mdl","models/p_mp5.mdl","models/p_chainmg.mdl","models/p_at4.mdl","models/rpgrocket.mdl","sprites/zerogxplode.spr","sprites/ef_chainsr_shadowshoot2.spr","sprites/ef_chainsr_skill.spr","sprites/ef_chainsr_skill2.spr","sprites/ef_chainsr_shadowshoot1.spr","sprites/steam1.spr"})model(m);
    for(const char* s:{"weapons/chainmg-1.wav","weapons/mp5-1.wav","weapons/at4-1.wav","weapons/explode3.wav"})sound(s);
    for(auto& s:g_um)s=UmUser();g_umMarks.clear();g_umDeaths.clear();g_umShadows.clear();g_umRockets.clear();g_umCreditOwner={};g_umCreditWeapon={};
}
static bool UmSource(void* attacker,FvIdentity& owner,FvIdentity& weapon)
{
    if(!attacker || !Alive(attacker))return false;
    if(g_umCreditOwner.edict==attacker && UmOwns(g_umCreditOwner,g_umCreditWeapon)){owner=g_umCreditOwner;weapon=g_umCreditWeapon;return true;}
    void* w=nullptr;SfActiveClass(attacker,&w);if(!UmWeapon(w))return false;
    owner=FvId(attacker);weapon=TmWeaponId(w);return UmOwns(owner,weapon);
}
static UmMark* UmMarkFor(void* priv)
{
    for(auto& m:g_umMarks)if(m.victim.priv==priv)return &m;return nullptr;
}
static float UmBeforeDamage(void* victimPriv,void* attackerPev,float damage)
{
    if(!g_umSecondary || !victimPriv || !attackerPev || damage<=0)return -1;
    unsigned char* v=F<unsigned char*>((unsigned char*)victimPriv,8);if(!v || !Readable(v,EV_CONTAINING_ENTITY+4))return -1;
    void* victim=F<void*>(v,EV_CONTAINING_ENTITY),*attacker=F<void*>((unsigned char*)attackerPev,EV_CONTAINING_ENTITY);
    if(!victim || !SfEnemy(victim,attacker) || !Alive(victim))return -1;
    UmMark* mark=UmMarkFor(victimPriv);FvIdentity owner,weapon;
    if(!mark && !UmSource(attacker,owner,weapon))return -1;
    if(!mark){if(g_umMarks.size()>=512)g_umMarks.erase(g_umMarks.begin());g_umMarks.push_back({FvId(victim),Center(victim),Now(),{}});mark=&g_umMarks.back();}
    if(!FvValid(mark->victim) || mark->victim.edict!=victim)*mark={FvId(victim),Center(victim),Now(),{}};
    mark->at=Center(victim);mark->time=Now();return F<float>(v,EV_HEALTH);
}
static void UmAfterDamage(void* victimPriv,void* attackerPev,float before)
{
    if(before<=0 || !attackerPev)return;UmMark* m=UmMarkFor(victimPriv);if(!m)return;
    float after=FvValid(m->victim)?F<float>(Vars(m->victim.edict),EV_HEALTH):0;if(after>=before)return;
    void* attacker=F<void*>((unsigned char*)attackerPev,EV_CONTAINING_ENTITY);FvIdentity owner,weapon;
    if(UmSource(attacker,owner,weapon)){
        bool found=false;for(auto& h:m->hits)if(h.owner.edict==owner.edict){h={owner,weapon,Now()};found=true;break;}
        if(!found)m->hits.push_back({owner,weapon,Now()});
    }
    if(after>0)return;
    // Queue until StartFrame: shadow damage can chain into another kill, but
    // cannot recursively create or mutate soldiers during the damage callback.
    for(const auto& h:m->hits)if(Now()-h.time<=10 && UmOwns(h.owner,h.weapon))g_umDeaths.push_back({h.owner,h.weapon,m->at,h.owner.edict==attacker?1:0});
    for(size_t i=0;i<g_umMarks.size();++i)if(g_umMarks[i].victim.priv==victimPriv){g_umMarks.erase(g_umMarks.begin()+i);break;}
}
static float SafeUmBeforeDamage(void* victim,void* attacker,float damage)
{
    __try{return UmBeforeDamage(victim,attacker,damage);}__except(EXCEPTION_EXECUTE_HANDLER){return -1;}
}
static void SafeUmAfterDamage(void* victim,void* attacker,float before)
{
    __try{UmAfterDamage(victim,attacker,before);}__except(EXCEPTION_EXECUTE_HANDLER){}
}
static void UmDeal(void* enemy,const FvIdentity& owner,const FvIdentity& weapon,float damage)
{
    FvIdentity previousOwner=g_umCreditOwner,previousWeapon=g_umCreditWeapon;g_umCreditOwner=owner;g_umCreditWeapon=weapon;
    __try{DhBlood(enemy,owner.edict,damage);FvDeal(enemy,owner.edict,damage,false,FvValid(weapon)?weapon.priv:nullptr);}
    __finally{g_umCreditOwner=previousOwner;g_umCreditWeapon=previousWeapon;}
}
static void UmSequence(UmShadow& s,int sequence)
{
    if(s.sequence==sequence && Now()<s.animUntil)return;s.sequence=sequence;s.animStart=Now();
    // Spetsnaz1.seq appends the AT4 animations after the 111 base sequences.
    float duration=sequence==178?11.0f/30:sequence==40?4.0f/15:sequence==91?10.0f/120:.1f;
    s.animUntil=Now()+duration;
    if(!FvValid(s.body))return;unsigned char* v=Vars(s.body.edict);
    F<int>(v,SF_EV_SEQUENCE)=sequence;F<float>(v,SF_EV_FRAME)=0;F<float>(v,SF_EV_ANIMTIME)=Now();// The server supplies normalized Studio frames below. Disable a second,
    // client-side clock so recoil and the bone-attached weapon use one phase.
    F<float>(v,SF_EV_FRAMERATE)=0;
}
static void UmAnimate(UmShadow& s)
{
    if(s.kind==2 && s.fired && s.sequence==178 && Now()>=s.animUntil)UmSequence(s,177);
    else if(s.kind!=2 && Now()>=s.shootUntil)UmSequence(s,s.kind==0?39:90);
    float duration=(std::max)(.001f,s.animUntil-s.animStart);
    float phase=(std::max)(0.0f,(Now()-s.animStart)/duration);
    // info_target does not run CBaseAnimating::StudioFrameAdvance. Send the
    // current frame every server frame rather than leaving it at frame zero.
    bool looping=s.sequence!=178 && s.sequence!=40;
    phase=looping?phase-floorf(phase):(std::min)(phase,.999f);
    unsigned char* v=Vars(s.body.edict);
    F<float>(v,SF_EV_FRAME)=phase*256;F<float>(v,SF_EV_ANIMTIME)=Now();
}
static void UmRemove(const UmShadow& s){FvKillFx(s.gun);FvKillFx(s.body);}
static bool UmSpawn(const FvIdentity& owner,const FvIdentity& weapon,V3 desired,int kind,V3 direction,V3 aimAt)
{
    if(!UmOwns(owner,weapon))return false;void* w=weapon.priv;
    if(kind!=2){int count=0;for(const auto& s:g_umShadows)if(s.owner.edict==owner.edict && s.kind!=2 && UmOwns(s.owner,s.weapon) && Now()<s.until)++count;
        if(count>=(std::max)(1,(int)SfProp(w,1456,3)))return false;}
    V3 at;if(!TmFloor(desired,owner.edict,at))return false;
    UmShadow s={};s.owner=owner;s.weapon=weapon;s.at=at;s.direction=direction;s.aimAt=aimAt;s.kind=kind;s.start=Now();s.until=Now()+SfProp(w,1792,3);
    int base=kind==0?2576:3024;s.enabled=Now()+SfProp(w,kind==2?3472:base+168,kind==2?0:1);
    s.shootUntil=Now()+SfProp(w,base+224,2.4f);s.nextShot=s.enabled;
    s.body=PhFx(at,"models/player/spetsnaz/spetsnaz.mdl",s.until-Now(),1);
    if(!FvValid(s.body))return false;
    s.gun=PhFx(at,kind==0?"models/p_mp5.mdl":kind==1?"models/p_chainmg.mdl":"models/p_at4.mdl",s.until-Now(),1);
    if(!FvValid(s.gun)){FvKillFx(s.body);return false;}
    unsigned char* gun=Vars(s.gun.edict);F<int>(gun,LSG_EV_MOVETYPE)=SF_MOVETYPE_FOLLOW;F<void*>(gun,SF_EV_AIMENT)=s.body.edict;
    for(const auto& id:{s.body,s.gun}){
        unsigned char* v=Vars(id.edict);F<float>(v,SF_EV_RENDERAMT)=SfProp(w,1960,10);
        F<float>(v,EV_ANGLES+4)=atan2f(direction.y,direction.x)*RAD;
    }
    // Neutral aim blending; zero selects the extreme pitch/yaw pose.
    Vars(s.body.edict)[336]=127;Vars(s.body.edict)[337]=127;
    UmSequence(s,kind==0?39:kind==1?90:177);
    // Shared shadow summon artwork: an expanding white smoke ring below the
    // soldier and a short golden column above it. Values are CHAINMG properties.
    PhFx(at+V3{0,0,SfProp(w,2408,30)},"sprites/ef_chainsr_skill.spr",32.0f/30,SfProp(w,2352,.8f),32);
    PhFx(at+V3{0,0,SfProp(w,2520,130)},"sprites/ef_chainsr_skill2.spr",15.0f/30,SfProp(w,2464,1.5f),15);
    g_umShadows.push_back(s);return true;
}
static void UmSummonAT4(void* weapon)
{
    void* owner=TmOwner(weapon);if(!owner || !Alive(owner))return;V3 eye=Eye(owner),aim=J1Aim(owner);TraceResult target={};Trace(eye,eye+aim*8192,owner,0,target);
    V3 aimAt=Vec(target.vecEndPos),forward=aim;forward.z=0;float l=Len(forward);forward=l>.001f?forward*(1/l):V3{1,0,0};
    float angle=SfProp(weapon,3528,45)/RAD,dist=SfProp(weapon,3584,3)*SF_METER;
    for(float sign:{-1.0f,1.0f}){
        V3 direction={forward.x*cosf(angle)-sign*forward.y*sinf(angle),forward.y*cosf(angle)+sign*forward.x*sinf(angle),0};
        V3 wanted=Origin(owner)+direction*dist;TraceResult path={};Trace(eye,wanted+V3{0,0,36},owner,1,path);
        if(path.fStartSolid || path.fAllSolid)continue;
        if(path.flFraction<1)wanted=Vec(path.vecEndPos)-direction*20;
        UmSpawn(FvId(owner),TmWeaponId(weapon),wanted,2,aim,aimAt);
    }
}
static void __fastcall UmSecondary(void* weapon,void* edx)
{
    if(!UmWeapon(weapon))return;unsigned char* w=(unsigned char*)weapon;float cost=SfProp(w,1064,50);int before=F<int>(w,0x168);
    if(before<cost || F<int>(w,0x174) || F<float>(w,0x13c)>0)return;
    g_umSecondary(weapon,edx);if(F<int>(w,0x168)<before)UmSummonAT4(weapon);
}
static void* UmTarget(const UmShadow& s)
{
    float range=SfProp(s.weapon.priv,1400,20)*SF_METER,best=range;void* target=nullptr;V3 eye=s.at+V3{0,0,48};
    ForEntitiesNear(eye,range,[&](void* enemy){float d=Len(Center(enemy)-eye);if(d<range&&SfDamageTarget(enemy,s.owner.edict)&&FvSight(eye,enemy,s.owner.edict)&&SfPreferDamageTarget(enemy,target,d,best)){best=d;target=enemy;}});
    return target;
}
static void UmLaunchRocket(UmShadow& s)
{
    V3 at=s.at+V3{0,0,48},d=s.aimAt-at;float l=Len(d);if(l<1)d=s.direction;else d=d*(1/l);
    float life=6;FvIdentity fx=VdEffect(at,"models/rpgrocket.mdl",life,1,d,false);
    g_umRockets.push_back({s.owner,s.weapon,fx,at,d,Now(),Now()+life});
    F<float>(Vars(s.body.edict),EV_ANGLES+4)=atan2f(d.y,d.x)*RAD;
    SfSound(s.body.edict,"weapons/at4-1.wav");UmSequence(s,178);
    // A restored rocket has no native client firing event. Supply its visible
    // discharge as well as the soldier's recoil, once per rocket. Positions
    // match the standing AT4 muzzle (35.48,-11.54,52.61) and rear of the tube.
    V3 forward={d.x,d.y,0};float flat=Len(forward);forward=flat>.001f?forward*(1/flat):V3{1,0,0};
    V3 right={-forward.y,forward.x,0};
    V3 muzzle=s.at+forward*35.48f-right*11.54f+V3{0,0,52.61f};
    PhFx(muzzle,"sprites/ef_chainsr_shadowshoot1.spr",22.0f/30,.18f,22);
    PhFx(s.at-forward*20-right*11.54f+V3{0,0,52.61f},"sprites/steam1.spr",16.0f/30,.35f,16);
}
static void UmExplosion(const UmRocket& r,void* direct)
{
    void* w=r.weapon.priv;float damage=ElMode(w,3696,20,6800,9300),radius=SfProp(w,3640,5)*SF_METER;
    FvIdentity fx=PhFx(r.at,"sprites/zerogxplode.spr",.5f,2,15);SfSound(FvValid(fx)?fx.edict:r.owner.edict,"weapons/explode3.wav");
    if(direct && SfDamageTarget(direct,r.owner.edict))UmDeal(direct,r.owner,r.weapon,ElMode(w,3864,20,2000,9300));
    ForEntitiesNear(r.at,radius,[&](void* enemy){
        if(!SfDamageTarget(enemy,r.owner.edict) || !RvInRadius(enemy,r.at,radius) || !FvSight(r.at,enemy,r.owner.edict))return;
        UmDeal(enemy,r.owner,r.weapon,damage);
        if(Alive(enemy))FvSlowEnemy(enemy,SfProp(w,4032,1.25f),SfProp(w,4088,70),SfProp(w,4144,100)*.01f);
    });
}
static void UmFrame()
{
    if(!g_umSecondary)return;float now=Now();
    for(int i=1;i<=32;++i){void* owner=SfPlayerAt(i);void* w=nullptr;if(!owner || !Alive(owner)){g_um[i]=UmUser();continue;}
        w=SfOwnedWeapon(owner,UmWeapon);if(!UmWeapon(w)){g_um[i]=UmUser();continue;}UmUser& u=g_um[i];
        if(!FvValid(u.owner) || !FvValid(u.weapon) || u.owner.edict!=owner || u.weapon.priv!=w){u=UmUser();u.owner=FvId(owner);u.weapon=TmWeaponId(w);u.last=now;}
        float interval=(std::max)(.01f,ElMode(w,1120,.28f,.28f,.28f));u.remainder+=(std::max)(0.0f,now-u.last);u.last=now;
        int gain=(int)(u.remainder/interval);if(gain>0){u.remainder-=gain*interval;int& sp=F<int>((unsigned char*)w,0x168);sp=(std::min)((int)SfProp(w,1008,100),sp+gain);}
    }
    std::vector<UmDeath> pending;pending.swap(g_umDeaths);
    for(const auto& death:pending)if(UmOwns(death.owner,death.weapon)){
        V3 direction=J1Aim(death.owner.edict);V3 at=death.at+direction*SfProp(death.weapon.priv,2128,50);UmSpawn(death.owner,death.weapon,at,death.kind,direction,{});
    }
    for(size_t i=0;i<g_umMarks.size();)if(!FvValid(g_umMarks[i].victim) || now-g_umMarks[i].time>10)g_umMarks.erase(g_umMarks.begin()+i);else ++i;
    for(size_t i=0;i<g_umShadows.size();){
        UmShadow& s=g_umShadows[i];if(!UmOwns(s.owner,s.weapon) || now>=s.until || !FvValid(s.body) || !FvValid(s.gun)){UmRemove(s);g_umShadows.erase(g_umShadows.begin()+i);continue;}
        void* w=s.weapon.priv;float fadeIn=(std::max)(.01f,SfProp(w,1848,.5f)),fadeOut=(std::max)(.01f,SfProp(w,1904,2));
        float alpha=SfProp(w,2016,160);if(now<s.start+fadeIn)alpha=SfProp(w,1960,10)+(alpha-SfProp(w,1960,10))*(now-s.start)/fadeIn;
        else if(now>s.until-fadeOut)alpha=SfProp(w,2072,10)+(alpha-SfProp(w,2072,10))*(s.until-now)/fadeOut;
        F<float>(Vars(s.body.edict),SF_EV_RENDERAMT)=alpha;F<float>(Vars(s.gun.edict),SF_EV_RENDERAMT)=alpha;
        if(now>=s.enabled && now>=s.nextShot){
            if(s.kind==2){if(!s.fired){s.fired=true;UmLaunchRocket(s);}}
            else if(now<s.shootUntil){
                void* target=UmTarget(s);int base=s.kind==0?2576:3024;
                s.nextShot=now+(std::max)(.01f,SfProp(w,base+280,.06f));
                if(target){V3 from=s.at+V3{0,0,48},d=Center(target)-from;float l=Len(d);d=l>.001f?d*(1/l):s.direction;
                    F<float>(Vars(s.body.edict),EV_ANGLES+4)=atan2f(d.y,d.x)*RAD;UmSequence(s,s.kind==0?40:91);
                    TraceResult tr={};Trace(from,Center(target)+d,s.owner.edict,0,tr);
                    if(tr.pHit && SfDamageTarget(tr.pHit,s.owner.edict)){
                        UmDeal(tr.pHit,s.owner,s.weapon,ElMode(w,base,s.kind==0?2:3,s.kind==0?190:200,s.kind==0?410:430));
                        if(Alive(tr.pHit))FvSlowEnemy(tr.pHit,SfProp(w,base+336,.1f),SfProp(w,base+392,150));
                    }
                    PhFx(from+d*18,"sprites/ef_chainsr_shadowshoot2.spr",4.0f/30,.12f,4);
                    SfSound(s.body.edict,s.kind==0?"weapons/mp5-1.wav":"weapons/chainmg-1.wav");
                }
            }
        }
        UmAnimate(s);++i;
    }
    for(size_t i=0;i<g_umRockets.size();){
        UmRocket& r=g_umRockets[i];bool remove=!UmOwns(r.owner,r.weapon);
        if(!remove){float dt=(std::max)(0.0f,(std::min)(now,r.until)-r.last);V3 end=r.at+r.direction*(SfProp(r.weapon.priv,4200,2000)*dt);
            TraceResult tr={};Trace(r.at,end,r.owner.edict,0,tr);r.at=Vec(tr.vecEndPos);r.last=now;PhMove(r.effect,r.at);
            if(tr.flFraction<1 || tr.fStartSolid || tr.fAllSolid){UmExplosion(r,tr.pHit);remove=true;}else if(now>=r.until)remove=true;
        }
        if(remove){FvKillFx(r.effect);g_umRockets.erase(g_umRockets.begin()+i);}else ++i;
    }
}
static void FixMinigunUmbra(DWORD delta)
{
    if(g_umSecondary)return;int installed=0;
    for(DWORD address:{0x11834aa4UL,0x11834738UL}){void** vt=(void**)(address+delta);
        if(!Readable(vt,0x2a4) || vt[0x2a0/4]!=(void*)(0x10c273e0+delta) || vt[0x29c/4]!=(void*)(0x10c27180+delta))continue;
        DWORD old;if(!VirtualProtect(vt+0x2a0/4,4,PAGE_READWRITE,&old))continue;
        g_umSecondary=(WeaponFn)vt[0x2a0/4];vt[0x2a0/4]=(void*)UmSecondary;VirtualProtect(vt+0x2a0/4,4,old,&old);++installed;
    }
    Log("M134 Minigun Umbra: timed SP recharge, confirmed kill/assist shadow soldiers and paired AT4 rocket summons restored on %d tables",installed);
}
