// Naberius (soulreaper). Preserve native primary/reload; rebuild the missing
// server modes with SOULREAPER_prop values and the original client events.
static WeaponFn g_nbPrimary=nullptr,g_nbPostFrame=nullptr;
static constexpr float NB_DAMAGE_MULTIPLIER = 1.5f;
struct NbPlayer {
    FvIdentity owner,weapon,armorFx;float armorFxStart=0,last=0,held=0,recharge=0,nextOrb=0,nextSpecial=0;
    float helixStart=0,nextHelix=0,nextConsume=0,cooldown=0,visualUntil=0,exitAt=0,returnAt=0;
    int energy=0,shots=0;bool active=false,armed=false,helix=false,armor=false,armorBlast=false,armorGlow=false;
};
struct NbProjectile {FvIdentity owner,weapon,effect;V3 at,direction;float last,until;};
struct NbHit {FvIdentity owner,weapon;float time;};
struct NbMark {FvIdentity victim;std::vector<NbHit> hits;};
struct NbReward {FvIdentity owner,weapon;bool kill;};
static NbPlayer g_nb[33];static std::vector<NbProjectile> g_nbProjectiles;
static std::vector<NbMark> g_nbMarks;static std::vector<NbReward> g_nbRewards;
static FvIdentity g_nbCreditOwner,g_nbCreditWeapon;
static bool NbWeapon(void* w){if(!w || !Readable(w,12))return false;DWORD v=*(DWORD*)w;return v==0x118a3e3c+g_mpDelta || v==0x118a3a30+g_mpDelta || v==0x118a4a08+g_mpDelta || v==0x118a4674+g_mpDelta;}
static bool NbArcane(void* w){DWORD v=*(DWORD*)w;return v==0x118a4a08+g_mpDelta || v==0x118a4674+g_mpDelta;}
static const char* NbAsset(void* w,const char* base,const char* arcane){return NbArcane(w)?arcane:base;}
static void NbSyncSkin(void* w,int skin){unsigned char* v=F<unsigned char*>((unsigned char*)w,8);if(v&&Readable(v,292))F<int>(v,288)=skin;}
static bool NbOwns(const FvIdentity& o,const FvIdentity& w){return FvValid(o)&&FvValid(w)&&Alive(o.edict)&&NbWeapon(w.priv)&&TmOwner(w.priv)==o.edict;}
// client 028f1660 switches on bparam2: 0 idle, 2 B energy/sound,
// 3 original helix laser/rings (radius/distance in engine units), 4 activation,
// 5 orbit-energy update, 6 clear orbs, 7 soul-harvest, 8 charge-ready effect.
static bool NbEvent(const NbPlayer& s,int code,float a=0,float b=0,int flag=0,int value=0){
    PlaybackEventFn fn=*(PlaybackEventFn*)(MP_PLAYBACK_EVENT+g_mpDelta);
    unsigned short ev=F<unsigned short>((unsigned char*)s.weapon.priv,WPN_EVENT);if(!fn || !ev)return false;
    unsigned char* v=Vars(s.owner.edict);float angles[3]={-F<float>(v,EV_VANGLE)/3,F<float>(v,EV_VANGLE+4),F<float>(v,EV_VANGLE+8)};
    fn(0,s.owner.edict,ev,0,(float*)(v+EV_ORIGIN),angles,a,b,code==7?value:0,0,flag,code);return true;
}
// MPToCL2 case 37: player short, enabled byte, armor-type short.
// Types 3/4 select the original Naberius/Arcane looping screen overlays.
static bool NbArmorGlow(const NbPlayer& s,bool enabled){
    int message=*(int*)(0x121d298c+g_mpDelta);
    if(!message||!FvValid(s.owner)||!FvValid(s.weapon)||!g_MessageBegin||!g_WriteByte||!g_WriteShort||!g_MessageEnd)return false;
    g_MessageBegin(1,message,nullptr,s.owner.edict);g_WriteByte(37);g_WriteShort(SfIndex(s.owner.edict));g_WriteByte(enabled?1:0);g_WriteShort(NbArcane(s.weapon.priv)?4:3);g_MessageEnd();return true;
}
static void NbForget(NbPlayer& s){
    if(s.armorGlow)NbArmorGlow(s,false);
    if(FvValid(s.owner)&&FvValid(s.weapon)&&NbWeapon(s.weapon.priv)){
        if(s.armed)NbEvent(s,6);if(s.helix||s.exitAt>0)NbEvent(s,0);F<int>((unsigned char*)s.weapon.priv,448)=0;NbSyncSkin(s.weapon.priv,0);
    }
    FvKillFx(s.armorFx);s=NbPlayer();
}
static NbPlayer* NbState(void* w){
    if(!NbWeapon(w))return nullptr;void* o=TmOwner(w);int i=o?SfIndex(o):0;if(i<1 || i>32 || !Alive(o))return nullptr;
    NbPlayer& s=g_nb[i];if(!NbOwns(s.owner,s.weapon)||s.owner.edict!=o||s.weapon.priv!=w){NbForget(s);s.owner=FvId(o);s.weapon=TmWeaponId(w);s.last=Now();}
    return &s;
}
static int& NbGauge(NbPlayer& s){return F<int>((unsigned char*)s.weapon.priv,0x168);}
static void NbCharge(NbPlayer& s,int gain){NbGauge(s)=(std::max)(0,(std::min)((int)SfProp(s.weapon.priv,2408,100),NbGauge(s)+gain));}
static void NbEnergy(NbPlayer& s,int energy,bool harvest=false){
    s.energy=(std::max)(0,(std::min)((int)SfProp(s.weapon.priv,1288,60),energy));
    if(s.energy>=SfProp(s.weapon.priv,1400,20))s.armed=true;
    if(s.armed)NbEvent(s,harvest?7:5,(float)s.energy,0,0,s.energy);
}
static void NbAnimation(NbPlayer& s,int seq){
    g_sendWeaponAnim(s.weapon.priv,nullptr,seq,0);
    // Generic PostFrame must not replace the special/return animation with
    // WeaponIdle while input is masked for the server-owned mode.
    if(seq!=0)ImTimer(s.weapon.priv,0x144,seq==9?20.0f/30:1.03f);
}
// Releasing the combo ends damage immediately. Let shootC finish, then
// play changeCA in full before returning to the A-mode skin and input.
static void NbFinishExit(NbPlayer& s){
    if(s.exitAt<=0)return;
    if(!s.active){F<int>((unsigned char*)s.weapon.priv,448)=0;NbSyncSkin(s.weapon.priv,0);NbEvent(s,0);s.exitAt=s.returnAt=0;return;}
    if(s.returnAt<=0 && Now()>=s.exitAt){F<int>((unsigned char*)s.weapon.priv,448)=0;NbSyncSkin(s.weapon.priv,2);NbEvent(s,0);NbAnimation(s,9);s.returnAt=Now()+20.0f/30;}
    if(s.returnAt>0 && Now()>=s.returnAt){F<int>((unsigned char*)s.weapon.priv,448)=0;NbSyncSkin(s.weapon.priv,0);NbEvent(s,0);NbAnimation(s,0);s.exitAt=s.returnAt=0;s.nextSpecial=Now()+SfProp(s.weapon.priv,1120,.2f);}
}
static void NbEndHelix(NbPlayer& s){
    if(s.helix){s.helix=false;s.exitAt=(std::max)(Now(),s.visualUntil);s.returnAt=0;}
    NbFinishExit(s);
}
static void NbDeal(void* enemy,NbPlayer& s,float damage){
    FvIdentity oldOwner=g_nbCreditOwner,oldWeapon=g_nbCreditWeapon;g_nbCreditOwner=s.owner;g_nbCreditWeapon=s.weapon;
    damage*=NB_DAMAGE_MULTIPLIER;
    __try{DhBlood(enemy,s.owner.edict,damage);FvDeal(enemy,s.owner.edict,damage,false,s.weapon.priv);}
    __finally{g_nbCreditOwner=oldOwner;g_nbCreditWeapon=oldWeapon;}
}
static void NbPulse(NbPlayer& s,V3 at,float radius,float damage,float side,float up,bool heal=false,bool orb=false){
    ForEntitiesNear(at,radius,[&](void* e){if(!SfDamageTarget(e,s.owner.edict)||!RvInRadius(e,at,radius)||!FvSight(at,e,s.owner.edict))return;
        const bool horizontal=orb&&SfActor(e)&&!SfBoss(e);
        float vertical=horizontal?F<float>(Vars(e),EV_VELOCITY+8):0.f;
        FvIdentity target=FvId(e);
        NbDeal(e,s,damage);
        if(FvValid(target)&&Alive(e)){
            if(horizontal){
                // Preserve the orb's authored impulse magnitude, but direct
                // it horizontally and retain the enemy's existing vertical speed.
                SfKnock(e,at,sqrtf(side*side+up*up),0);
                F<float>(Vars(e),EV_VELOCITY+8)=vertical;
            }else SfKnock(e,at,side,up);
        }
        if(heal){unsigned char* v=Vars(s.owner.edict);float cap=ElMode(s.weapon.priv,6160,0,1200,2000);float amount=ElMode(s.weapon.priv,5992,0,300,200);if(cap>0 && F<float>(v,EV_HEALTH)<cap)F<float>(v,EV_HEALTH)=(std::min)(cap,F<float>(v,EV_HEALTH)+amount);}
    });
}
static void NbHelixShot(NbPlayer& s){
    void* w=s.weapon.priv;V3 at=Eye(s.owner.edict),d=FvBeamAim(s.owner.edict);float range=SfProp(w,4088,51)*SF_METER,radius=SfProp(w,4144,4)*SF_METER;
    TraceResult wall={};Trace(at,at+d*range,s.owner.edict,1,wall);range=Len(Vec(wall.vecEndPos)-at);
    // Native event supplies the original muzzle attachment, sound and rings.
    NbEvent(s,3,radius,range);NbAnimation(s,7);s.visualUntil=Now()+1.0f;
    ForEntitiesNear(at,range+radius,[&](void* e){if(!SfDamageTarget(e,s.owner.edict))return;V3 delta=Center(e)-at;float along=delta.x*d.x+delta.y*d.y+delta.z*d.z;
        if(along<0 || along>range || Len(delta-d*along)>radius || !FvSight(at,e,s.owner.edict))return;
        NbDeal(e,s,ElMode(w,4200,32,11263,30400));if(Alive(e))FvSlowEnemy(e,SfProp(w,4368,2),SfProp(w,4424,50),SfProp(w,4480,2));
    });
}
static void NbStartHelix(NbPlayer& s){
    void* w=s.weapon.priv;if(s.exitAt>0||NbGauge(s)<SfProp(w,3248,30)||Now()<s.nextSpecial||F<int>((unsigned char*)w,0x174))return;
    NbCharge(s,-(int)SfProp(w,3304,20));s.helix=true;s.helixStart=Now();s.nextHelix=Now();s.nextConsume=Now()+SfProp(w,3192,.054f);
    F<int>((unsigned char*)w,448)=1;NbSyncSkin(w,1);s.visualUntil=Now()+1.0f;NbAnimation(s,5);NbEvent(s,0,0,0,1);NbEvent(s,4);
    NbPulse(s,Origin(s.owner.edict),SfProp(w,3472,6)*SF_METER,ElMode(w,3528,10,1200,2400),ElMode(w,3696,0,1700,200),ElMode(w,3752,0,100,100));
}
static void NbLaunch(NbPlayer& s,V3 direction){
    float l=Len(direction);if(l<.001f)return;direction=direction*(1/l);V3 at=Eye(s.owner.edict)+direction*16;
    FvIdentity fx=PhFx(at,NbAsset(s.weapon.priv,"sprites/ef_soulreaper_sphere.spr","sprites/ef_soulreaperex_sphere.spr"),5,.12f,45,true);
    g_nbProjectiles.push_back({s.owner,s.weapon,fx,at,direction,Now(),Now()+5});NbEnergy(s,s.energy-(int)SfProp(s.weapon.priv,1400,20));
    s.nextOrb=Now()+SfProp(s.weapon.priv,1512,.85f);NbEvent(s,2,(float)s.energy,0,1);
}
static void NbSecondary(NbPlayer& s){
    void* w=s.weapon.priv;if(Now()<s.nextSpecial || Now()<s.nextOrb || F<int>((unsigned char*)w,0x174))return;
    if(s.energy>=SfProp(w,1400,20)){NbLaunch(s,FvBeamAim(s.owner.edict));NbAnimation(s,4);}
}
static void __fastcall NbPrimary(void* w,void* edx){
    NbPlayer* s=NbState(w);if(!s){g_nbPrimary(w,edx);return;}if(s->helix || s->exitAt>0 || Now()<s->nextSpecial)return;
    int before=F<int>((unsigned char*)w,0x160);g_nbPrimary(w,edx);if(F<int>((unsigned char*)w,0x160)>=before)return;
    // RMB prevents the local client from predicting the A shot. Always send
    // its successful native animation with skipLocal=0, including this fallback.
    NbAnimation(*s,1);NbEnergy(*s,s->energy+(int)SfProp(w,1344,2));++s->shots;
    // The native bullet exists; its fan damage only reads properties and
    // never applies them. Add this separate close-range cone once per shot.
    V3 at=Eye(s->owner.edict),d=FvBeamAim(s->owner.edict);float range=SfProp(w,840,9)*SF_METER;
    float cosine=cosf(SfProp(w,896,120)*.5f/RAD);
    ForEntitiesNear(at,range,[&](void* e){if(!SfDamageTarget(e,s->owner.edict))return;V3 v=Center(e)-at;float l=Len(v);if(l>.001f && (v.x*d.x+v.y*d.y+v.z*d.z)/l>=cosine && FvSight(at,e,s->owner.edict))NbDeal(e,*s,ElMode(w,952,6,240,1024));});
}
static void __fastcall NbPostFrame(void* w,void* edx){
    NbPlayer* s=NbState(w);if(!s){g_nbPostFrame(w,edx);return;}s->active=true;
    NbFinishExit(*s);int& buttons=F<int>(Vars(s->owner.edict),SF_EV_BUTTON);bool both=(buttons&0x801)==0x801;
    if(s->helix){if(!both || NbGauge(*s)<=0)NbEndHelix(*s);}
    else if(s->exitAt<=0){if(both)NbStartHelix(*s);else if(buttons&SF_IN_ATTACK2)NbSecondary(*s);}
    // Masking server buttons does not stop the owner's predicted firing.
    // Replicate attack cooldowns through shootC/changeCA so held LMB cannot
    // replay its muzzle event and sound while primary damage is blocked.
    if(s->helix||s->exitAt>0){
        float delay=s->helix?.15f:(std::max)(.05f,(s->returnAt>0?s->returnAt:s->exitAt+20.0f/30)-Now()+.05f);
        ImTimer(w,0x134,delay);ImTimer(w,0x13c,delay);
    }
    int mask=(s->helix||s->exitAt>0)?0x2801:SF_IN_ATTACK2,saved=buttons&mask;buttons&=~mask;
    __try{g_nbPostFrame(w,edx);}__finally{buttons=(buttons&~mask)|saved;}
}
static bool NbSource(void* attacker,FvIdentity& owner,FvIdentity& weapon){
    if(!attacker || !Alive(attacker))return false;if(g_nbCreditOwner.edict==attacker && NbOwns(g_nbCreditOwner,g_nbCreditWeapon)){owner=g_nbCreditOwner;weapon=g_nbCreditWeapon;return true;}
    void* w=nullptr;SfActiveClass(attacker,&w);if(!NbWeapon(w))return false;owner=FvId(attacker);weapon=TmWeaponId(w);return NbOwns(owner,weapon);
}
static float NbBeforeDamage(void* victimPriv,void* attackerPev,float damage){
    if(!g_nbPrimary||damage<=0||!victimPriv||!attackerPev)return -1;unsigned char* v=F<unsigned char*>((unsigned char*)victimPriv,8);if(!v||!Readable(v,EV_CONTAINING_ENTITY+4))return -1;
    void* victim=F<void*>(v,EV_CONTAINING_ENTITY),*attacker=F<void*>((unsigned char*)attackerPev,EV_CONTAINING_ENTITY);if(!victim||!Alive(victim)||!SfEnemy(victim,attacker))return -1;
    bool known=false;for(const auto& m:g_nbMarks)if(m.victim.priv==victimPriv){known=true;break;}FvIdentity o,w;if(!known&&!NbSource(attacker,o,w))return -1;
    if(!known){if(g_nbMarks.size()>=512)g_nbMarks.erase(g_nbMarks.begin());g_nbMarks.push_back({FvId(victim),{}});}return F<float>(v,EV_HEALTH);
}
static void NbAfterDamage(void* victimPriv,void* attackerPev,float before){
    if(before<=0 || !attackerPev)return;for(size_t i=0;i<g_nbMarks.size();++i){NbMark& m=g_nbMarks[i];if(m.victim.priv!=victimPriv)continue;
        float after=FvValid(m.victim)?F<float>(Vars(m.victim.edict),EV_HEALTH):0;if(after>=before)return;void* attacker=F<void*>((unsigned char*)attackerPev,EV_CONTAINING_ENTITY);FvIdentity o,w;
        if(NbSource(attacker,o,w)){bool found=false;for(auto& h:m.hits)if(h.owner.edict==o.edict){h={o,w,Now()};found=true;break;}if(!found)m.hits.push_back({o,w,Now()});}
        if(after>0)return;for(const auto& h:m.hits)if(Now()-h.time<=10 && NbOwns(h.owner,h.weapon))g_nbRewards.push_back({h.owner,h.weapon,h.owner.edict==attacker});g_nbMarks.erase(g_nbMarks.begin()+i);return;
    }
}
static float SafeNbBeforeDamage(void* v,void* a,float d){__try{return NbBeforeDamage(v,a,d);}__except(EXCEPTION_EXECUTE_HANDLER){return -1;}}
static void SafeNbAfterDamage(void* v,void* a,float d){__try{NbAfterDamage(v,a,d);}__except(EXCEPTION_EXECUTE_HANDLER){}}
static bool NbArmorBlocks(void* victimPriv,void* attackerPev,float damage){
    if(!g_nbPrimary||damage<=0||!victimPriv||!attackerPev)return false;unsigned char* v=F<unsigned char*>((unsigned char*)victimPriv,8);if(!v||!(F<int>(v,EV_FLAGS)&FL_CLIENT))return false;
    void* e=F<void*>(v,EV_CONTAINING_ENTITY);int i=e?SfIndex(e):0;if(i<1||i>32)return false;NbPlayer& s=g_nb[i];if(!NbOwns(s.owner,s.weapon)||s.owner.edict!=e)return false;
    if(!s.armor||!Readable(attackerPev,EV_CONTAINING_ENTITY+4))return false;
    void* attacker=F<void*>((unsigned char*)attackerPev,EV_CONTAINING_ENTITY);if(!attacker||!SfEnemy(attacker,e))return false;
    int flags=F<int>((unsigned char*)attackerPev,EV_FLAGS);
    bool zombie=CoopMode()?(flags&FL_MONSTER)!=0:((ZombieMode(GameMode())||GameMode()==MODE_TRAINING)&&(flags&FL_CLIENT)&&TeamOf(attacker)==1&&TeamOf(e)==2);
    if(!zombie)return false;
    s.armor=false;s.held=0;s.shots=0;s.cooldown=Now()+ElMode(s.weapon.priv,5040,99999,80,60);s.armorBlast=true;
    FvKillFx(s.armorFx);s.armorFx={};if(s.armorGlow&&NbArmorGlow(s,false))s.armorGlow=false;return true;
}
static bool SafeNbArmorBlocks(void* v,void* a,float d){__try{return NbArmorBlocks(v,a,d);}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
static void NbFrame(){
    if(!g_nbPrimary)return;float now=Now();
    std::vector<NbReward> rewards;rewards.swap(g_nbRewards);for(const auto& r:rewards)if(NbOwns(r.owner,r.weapon)){NbPlayer* s=NbState(r.weapon.priv);if(s){int gain=(int)ElMode(r.weapon.priv,r.kill?2632:2800,r.kill?4:2,r.kill?4:2,1);NbCharge(*s,gain);NbEnergy(*s,s->energy+gain,true);}}
    for(size_t i=0;i<g_nbMarks.size();){auto& m=g_nbMarks[i];for(size_t j=0;j<m.hits.size();)if(now-m.hits[j].time>10||!NbOwns(m.hits[j].owner,m.hits[j].weapon))m.hits.erase(m.hits.begin()+j);else ++j;
        if(!FvValid(m.victim)||m.hits.empty())g_nbMarks.erase(g_nbMarks.begin()+i);else ++i;}
    for(int i=1;i<=32;++i){void* o=SfPlayerAt(i);void* w=nullptr;if(o&&Alive(o))SfActiveClass(o,&w);if(NbWeapon(w))NbState(w);
        NbPlayer& s=g_nb[i];if(!NbOwns(s.owner,s.weapon)){NbForget(s);continue;}bool active=w==s.weapon.priv;s.active=active;float dt=(std::max)(0.0f,now-s.last);s.last=now;w=s.weapon.priv;
        if(active)s.held+=dt;else NbEndHelix(s);
        s.recharge+=dt;float cycle=(std::max)(.01f,ElMode(w,2968,.67f,.67f,.67f));int n=(int)(s.recharge/cycle);if(n>0){s.recharge-=n*cycle;if(!s.helix)NbCharge(s,n*(int)ElMode(w,2464,2,2,2));}
        NbFinishExit(s);NbSyncSkin(w,s.returnAt>0?2:(s.helix||s.exitAt>0)?1:0);
        if(s.helix){float cycle=(std::max)(.01f,SfProp(w,3192,.054f));if(now>=s.nextConsume){int n=1+(int)((now-s.nextConsume)/cycle);NbCharge(s,-n);s.nextConsume+=n*cycle;}
            if(NbGauge(s)<=0)NbEndHelix(s);else if(now>=s.nextHelix){NbHelixShot(s);s.nextHelix=now+SfProp(w,3416,1.15f);}}
        if(!s.armor&&now>=s.cooldown&&s.held>=ElMode(w,4872,99999,80,60)&&s.shots>=ElMode(w,4704,99999,20,20))s.armor=true;
        if(s.armorBlast){s.armorBlast=false;NbPulse(s,Origin(s.owner.edict),SfProp(w,5432,7)*SF_METER,ElMode(w,5264,0,5200,16000),ElMode(w,5488,0,1700,500),ElMode(w,5656,0,150,100),true);
            s.armorFxStart=now;NbEvent(s,8);}
        if(s.armorGlow!=s.armor&&NbArmorGlow(s,s.armor))s.armorGlow=s.armor;
        bool aura=s.armor;V3 floor;
        if(aura && TmFloor(Origin(s.owner.edict),s.owner.edict,floor)){
            if(!FvValid(s.armorFx)){s.armorFx=PhFx(floor,NbAsset(w,"models/ef_soulreaper_skill.mdl","models/ef_soulreaperex_skill.mdl"),.3f,1);s.armorFxStart=now;}
            if(FvValid(s.armorFx)){PhMove(s.armorFx,floor);
                for(auto& fx:g_sfFx)if(fx.edict==s.armorFx.edict){fx.until=now+.3f;break;}
                unsigned char* v=Vars(s.armorFx.edict);F<float>(v,SF_EV_FRAME)=fmodf((now-s.armorFxStart)*30*256/39,256.0f);F<float>(v,SF_EV_FRAMERATE)=0;F<float>(v,SF_EV_ANIMTIME)=now;
            }
        }else if(FvValid(s.armorFx)){FvKillFx(s.armorFx);s.armorFx={};}
        if(s.armed&&s.energy>=SfProp(w,1400,20)&&now>=s.nextOrb&&!s.helix){void* target=nullptr;float range=SfProp(w,1456,5)*SF_METER,best=range;V3 eye=Eye(s.owner.edict);
            ForEntitiesNear(eye,range,[&](void* e){float distance=Len(Center(e)-eye);if(distance<range&&SfDamageTarget(e,s.owner.edict)&&FvSight(eye,e,s.owner.edict)&&SfPreferDamageTarget(e,target,distance,best)){best=distance;target=e;}});if(target)NbLaunch(s,Center(target)-eye);}
    }
    for(size_t i=0;i<g_nbProjectiles.size();){auto& p=g_nbProjectiles[i];bool remove=!NbOwns(p.owner,p.weapon);if(!remove){float dt=(std::max)(0.0f,(std::min)(now,p.until)-p.last);V3 end=p.at+p.direction*(SfProp(p.weapon.priv,1624,1900)*dt);TraceResult tr={};Trace(p.at,end,p.owner.edict,0,tr);p.at=Vec(tr.vecEndPos);p.last=now;PhMove(p.effect,p.at);
        if(tr.flFraction<1||tr.fStartSolid||tr.fAllSolid){NbPlayer* s=NbState(p.weapon.priv);if(s){NbPulse(*s,p.at,SfProp(p.weapon.priv,1680,3.5f)*SF_METER,ElMode(p.weapon.priv,1736,22,5800,14000),ElMode(p.weapon.priv,1904,0,1500,200),ElMode(p.weapon.priv,1960,0,100,100),false,true);PhFx(p.at,NbAsset(p.weapon.priv,"sprites/ef_soulreaper_Bmode.spr","sprites/ef_soulreaperex_Bmode.spr"),32.0f/30,1,32);SfSound(p.owner.edict,"weapons/soulreaper-2_exp.wav");}remove=true;}else if(now>=p.until)remove=true;}
        if(remove){FvKillFx(p.effect);g_nbProjectiles.erase(g_nbProjectiles.begin()+i);}else ++i;}
}
static void NbPrecache(PrecacheFn model,PrecacheFn sound){if(!g_nbPrimary)return;
    for(const char* m:{"sprites/ef_soulreaper_sphere.spr","sprites/ef_soulreaper_Bmode.spr","models/ef_soulreaper_skill.mdl","sprites/ef_soulreaperex_sphere.spr","sprites/ef_soulreaperex_Bmode.spr","models/ef_soulreaperex_skill.mdl"})model(m);
    sound("weapons/soulreaper-2_exp.wav");for(auto& s:g_nb)s=NbPlayer();g_nbProjectiles.clear();g_nbMarks.clear();g_nbRewards.clear();g_nbCreditOwner={};g_nbCreditWeapon={};
}
// Both variants jump into the same native primary firing routine. This
// property read supplies the bullet damage before normal engine modifiers.
static float __fastcall NbPrimaryDamageProp(void* value,void* edx,int index)
{
    return NB_DAMAGE_MULTIPLIER*((SfPropGetFn)(SF_PROP_GET+g_mpDelta))(value,edx,index);
}
static void NbFixPrimaryDamage(DWORD delta)
{
    auto site=(unsigned char*)(0x10f71b37+delta);
    if(!Readable(site,5)||site[0]!=0xe8||
       (DWORD)(site+5)+*(DWORD*)(site+1)!=SF_PROP_GET+delta)return;
    DWORD protection;
    if(!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&protection))return;
    *(DWORD*)(site+1)=(DWORD)NbPrimaryDamageProp-(DWORD)(site+5);
    FlushInstructionCache(GetCurrentProcess(),site,5);
    VirtualProtect(site,5,protection,&protection);
}
static void FixNaberius(DWORD delta){if(g_nbPrimary)return;int installed=0;
    for(DWORD address:{0x118a3e3cUL,0x118a3a30UL,0x118a4a08UL,0x118a4674UL}){void** vt=(void**)(address+delta);if(!Readable(vt,0x2a4)||vt[0x29c/4]!=(void*)((address==0x118a4a08UL||address==0x118a4674UL?0x10f73430:0x10f6ba10)+delta)||vt[0x1bc/4]!=(void*)(0x10b6e160+delta)||vt[0x2a0/4]!=(void*)(0x10657440+delta))continue;
        DWORD old;if(!VirtualProtect(vt+0x1bc/4,0xe4,PAGE_READWRITE,&old))continue;if(!g_nbPrimary)g_nbPrimary=(WeaponFn)vt[0x29c/4];g_nbPostFrame=(WeaponFn)vt[0x1bc/4];vt[0x29c/4]=(void*)NbPrimary;vt[0x1bc/4]=(void*)NbPostFrame;VirtualProtect(vt+0x1bc/4,0xe4,old,&old);++installed;}
    if(installed)NbFixPrimaryDamage(delta);
    Log("Naberius / Arcane Naberius: primary fan, soul energy/orbs, original helix events and one-hit soul armor restored on %d tables",installed);
}
