// Brionac / Luminous / LE: targeted knife helpers 90 / 132 / 133.
// Their shared server attack callbacks are stubs. Preserve the original
// property initialization, deploy, assets and client idle effects.
static bool g_bpInstalled=false;
static const DWORD BP_OBJECTS[]={0x11c077c0,0x11faabf0,0x11fab060};
static const DWORD BP_TABLES[]={0x1185ea1c,0x1185f264,0x1185f2fc};
static void* g_bpTables[3][37];
static TmHelperFn g_bpOriginalFrame[3]={};
struct BpPlayer {FvIdentity owner,weapon,chargeFx;int variant=0,combo=0,buttons=0,phase=0,chargeAnim=0;float recharge=0,next=0,lastBasic=-100,chargeStart=0,pulse=0,invuln=0,loop=0,shield=0;bool readyFx=false;int animation=-1;unsigned serial=0,played=0;float animationUntil=0;};
struct BpAttack {FvIdentity owner,weapon;int variant,kind,stage;float at;};
struct BpCyclone {FvIdentity owner,weapon,effect;int variant;bool storm;V3 at,velocity;float start,last,until,next;std::vector<FvIdentity> hit;};
struct BpSpear {FvIdentity owner,weapon,effect,target;int variant;V3 at,velocity;float start,last,until;};
struct BpMark {FvIdentity owner,weapon,victim,effect;int variant,index;float next,until;};
static BpPlayer g_bp[33];
static std::vector<BpAttack> g_bpAttacks;
static std::vector<BpCyclone> g_bpCyclones;
static std::vector<BpSpear> g_bpSpears;
static std::vector<BpMark> g_bpMarks;
static int BpKnife(void* w){return ((int(__cdecl*)(void*))(0x110974b0+g_mpDelta))(w);}
static int BpVariant(void* helper){for(int i=0;i<3;++i)if(helper==(void*)(BP_OBJECTS[i]+g_mpDelta))return i;return -1;}
static float BpProp(int variant,int off,float fallback,int index=0)
{
    unsigned char* obj=(unsigned char*)(BP_OBJECTS[variant]+g_mpDelta);
    unsigned char* prop=F<unsigned char*>(obj,4);unsigned char* value=prop?prop+off:nullptr;
    if(!value||!Readable(value,0x24)||F<DWORD>(value,0x1c)==F<DWORD>(value,0x20))return fallback;
    float result=((SfPropGetFn)(SF_PROP_GET+g_mpDelta))(value,nullptr,index);return result==result?result:fallback;
}
static bool BpZombie(){return ZombieMode(GameMode())||GameMode()==MODE_TRAINING;}
static float BpMode(int v,int off,float p,float z,float s,int index=0){return CoopMode()?BpProp(v,off+112,s,index):BpZombie()?BpProp(v,off+56,z,index):BpProp(v,off,p,index);}
static const char* BpAsset(int v,int kind)
{
    static const char* paths[3][6]={
        {"models/ef_divinespear_cyclone.mdl","models/ef_divinespear_chrg.mdl","models/ef_divinespear.mdl","sprites/ef_divinespear_throw.spr","sprites/ef_divinespear_mark.spr","sprites/ef_divinespear_explo.spr"},
        {"models/ef_divinespearex_cyclone.mdl","models/ef_divinespearex_chrg.mdl","models/ef_divinespearex.mdl","sprites/ef_divinespearex_throw.spr","sprites/ef_divinespearex_mark.spr","sprites/ef_divinespearex_explo.spr"},
        {"models/ef_divinespearexle_cyclone.mdl","models/ef_divinespearexle_chrg.mdl","models/ef_divinespearexle.mdl","sprites/ef_divinespearexle_throw.spr","sprites/ef_divinespearexle_mark.spr","sprites/ef_divinespearexle_explo.spr"}};
    return paths[v][kind];
}
static FvIdentity BpEffect(V3 at,const char* model,float life,float scale=1)
{
    FvIdentity fx=SyEffect(at,model,life,scale);
    // CSO entvars.scale is a Vector at +154/+158/+15c, immediately
    // before rendermode +160. Setting just +154 stretches X only.
    if(FvValid(fx))F<V3>(Vars(fx.edict),SF_EV_SCALE)={scale,scale,scale};
    return fx;
}
static void BpChargeEvent(BpPlayer& s,int kind)
{
    if(!FvValid(s.owner))return;
    PlaybackEventFn fn=*(PlaybackEventFn*)(MP_PLAYBACK_EVENT+g_mpDelta);
    // All three native helper precaches store divinespeareffect at +20.
    unsigned short event=F<unsigned short>((unsigned char*)(BP_OBJECTS[s.variant]+g_mpDelta),20);
    if(!fn||!event)return;V3 at=Origin(s.owner.edict);const float origin[]={at.x,at.y,at.z},angles[]={0,0,0};
    fn(0,s.owner.edict,event,0,origin,angles,0,0,0,s.variant,0,kind);
}
static bool BpOwns(const FvIdentity& o,const FvIdentity& w,int v)
{
    return FvValid(o)&&FvValid(w)&&Alive(o.edict)&&TmOwner(w.priv)==o.edict&&BpKnife(w.priv)==(v?131+v:90);
}
static bool BpActive(const FvIdentity& o,const FvIdentity& w,int v){if(!BpOwns(o,w,v))return false;void* a=nullptr;SfActiveClass(o.edict,&a);return a==w.priv;}
static void BpCancel(BpPlayer& s){if(s.phase==3)BpChargeEvent(s,0);FvKillFx(s.chargeFx);s.chargeFx=FvIdentity();s.phase=0;s.readyFx=false;}
static BpPlayer* BpState(void* helper,void* weapon)
{
    int v=BpVariant(helper);if(v<0)return nullptr;void* owner=TmOwner(weapon);int i=owner?SfIndex(owner):0;if(!i||!Alive(owner))return nullptr;
    BpPlayer& s=g_bp[i];if(!BpOwns(s.owner,s.weapon,s.variant)||s.weapon.priv!=weapon||s.variant!=v){BpCancel(s);s=BpPlayer();s.owner=FvId(owner);s.weapon=TmWeaponId(weapon);s.variant=v;s.recharge=Now()+BpMode(v,280,.25f,.25f,.25f);s.next=Now()+(std::max)(0.0f,F<float>((unsigned char*)weapon,0x134));}
    return &s;
}
static void BpAnimate(BpPlayer& s,int sequence,float cycle)
{
    s.animation=sequence;s.animationUntil=Now()+cycle;++s.serial;
    if((sequence>=1&&sequence<=6)||sequence==9||sequence==11||sequence==12){auto player=s.owner.priv;if(player)((void(__fastcall*)(void*,void*,int))(*(void***)player)[139])(player,nullptr,5);}
    if(g_sendWeaponAnim)g_sendWeaponAnim(s.weapon.priv,nullptr,sequence,0);
    ImTimer(s.weapon.priv,0x134,cycle);ImTimer(s.weapon.priv,0x13c,cycle);ImTimer(s.weapon.priv,0x144,(std::max)(cycle,1.03f));
}
static void BpEnergy(BpPlayer& s)
{
    unsigned char* w=(unsigned char*)s.weapon.priv;int& energy=F<int>(w,0x160);int cap=(int)BpProp(s.variant,448,s.variant?115:100);float interval=(std::max)(.01f,BpMode(s.variant,280,.25f,.25f,.25f));
    energy=(std::max)(0,(std::min)(cap,energy));if(energy>=cap)s.recharge=Now()+interval;
    else if(Now()>=s.recharge){int n=1+(int)((Now()-s.recharge)/interval);energy=(std::min)(cap,energy+n);s.recharge+=n*interval;}
}
static void BpSlow(int v,void* enemy,float time,float speed){if(BpZombie())FvSlowEnemy(enemy,time,speed);}
static void BpKnock(int v,void* enemy,V3 at,float force,float up){if(BpZombie())SfKnock(enemy,at,force,up);}
static void BpDeal(void* enemy,void* owner,float damage,const FvIdentity& weapon){if(SfObstacle(enemy,owner)){SfHurt(enemy,owner,damage,2);return;}DhBlood(enemy,owner,damage);FvDeal(enemy,owner,damage,false,FvValid(weapon)?weapon.priv:nullptr);}
static void BpMarkEnemy(const BpAttack& a,void* enemy)
{
    if(!SfEnemy(enemy,a.owner.edict))return;
    for(auto& m:g_bpMarks)if(FvValid(m.victim)&&m.victim.edict==enemy&&m.owner.edict==a.owner.edict){FvKillFx(m.effect);m.until=0;}
    float duration=BpProp(a.variant,4592,5.1f);FvIdentity fx=PhFx(Center(enemy)+V3{0,0,38},BpAsset(a.variant,4),duration,.35f,30,true);
    g_bpMarks.push_back({a.owner,a.weapon,FvId(enemy),fx,a.variant,0,Now(),Now()+duration});
    BpSlow(a.variant,enemy,BpProp(a.variant,4704,1),BpProp(a.variant,4760,100));
}
static void BpMelee(const BpAttack& a)
{
    if(!BpActive(a.owner,a.weapon,a.variant))return;void* owner=a.owner.edict;bool slash=a.kind==1;V3 eye=Eye(owner),aim=J1Aim(owner);
    static const float p[]={60,60,70,90},z[]={1000,1000,1690,2300},sc[]={4500,4500,5500,7000};
    float damage=slash?BpMode(a.variant,1120,100,4000,12000):BpMode(a.variant,504,p[a.stage],z[a.stage],sc[a.stage],a.stage);
    float range=BpProp(a.variant,slash?1400:1008,225),angle=BpProp(a.variant,slash?1456:1064,slash?300:210);TraceResult aimed={};Trace(eye,eye+aim*range,owner,0,aimed);
    void* directObject=SfObstacle(aimed.pHit,owner)?aimed.pHit:nullptr;
    if(directObject)SfHurt(directObject,owner,damage,2);
    ForEntitiesNear(eye,range,[&](void* enemy){
        if(SfObstacle(enemy,owner)){if(enemy!=directObject&&SfObstacleReach(enemy,eye,range,owner)&&TmInSwing(eye,aim,Center(enemy),range,angle))SfHurt(enemy,owner,damage,2);return;}
        if(!SfEnemy(enemy,owner)||!TmInSwing(eye,aim,Center(enemy),range,angle)||!FvSight(eye,enemy,owner))return;
        TraceResult tr=aimed;if(tr.pHit!=enemy){Trace(eye,Center(enemy),owner,0,tr);if(tr.pHit!=enemy)return;}
        // Native TraceAttack applies head/body multipliers, armor and backstab.
        DehTraceDamage(enemy,owner,damage,aim,tr,true);
        BpKnock(a.variant,enemy,Origin(owner),BpProp(a.variant,slash?1512:896,slash?2000:550),BpProp(a.variant,slash?1568:952,slash?200:100));
        if(!slash)BpSlow(a.variant,enemy,BpProp(a.variant,784,1),BpProp(a.variant,840,80));
    });
}
static V3 BpFeet(void* owner){V3 at=Origin(owner);at.z=F<V3>(Vars(owner),EV_ABSMIN).z;return at;}
static bool BpCycloneSpawn(const BpAttack& a,bool storm)
{
    if(!BpActive(a.owner,a.weapon,a.variant))return false;void* owner=a.owner.edict;float life=BpProp(a.variant,storm?3080:3808,storm?4:3);
    V3 direction=J1Aim(owner);float pitch=(std::max)(-40.0f,(std::min)(40.0f,PitchOf(direction)))/RAD,yaw=YawOf(direction)/RAD;
    direction={cosf(pitch)*cosf(yaw),cosf(pitch)*sinf(yaw),-sinf(pitch)};
    // Use the retained CycloneSpawnForward / CycloneSpawnUp properties.
    // Player absmin includes a padding margin below the feet; using that
    // as the FX origin can place it in solid world and hide it from the PVS.
    V3 eye=Eye(owner),at=eye+direction*BpProp(a.variant,4200,10)+V3{0,0,BpProp(a.variant,4256,-15)};
    TraceResult spawn={};Trace(eye,at,owner,0,spawn);
    if(spawn.fStartSolid||spawn.fAllSolid)at=eye;
    else if(spawn.flFraction<1){at=Vec(spawn.vecEndPos);V3 back=eye-at;float length=Len(back);at=length>2?at+back*(2/length):eye;}
    FvIdentity fx=BpEffect(at,BpAsset(a.variant,0),life,BpProp(a.variant,storm?2744:3472,storm?7:3));
    if(!FvValid(fx))return false;
    // CycloneRenderAmt is meaningful only with a translucent render mode.
    F<int>(Vars(fx.edict),SF_EV_RENDERMODE)=5;
    F<float>(Vars(fx.edict),SF_EV_RENDERAMT)=BpProp(a.variant,4312,140);
    g_bpCyclones.push_back({a.owner,a.weapon,fx,a.variant,storm,at,direction*BpProp(a.variant,storm?3024:3752,storm?5:120),Now(),Now(),Now()+life,Now(),{}});
    SfSound(owner,"weapons/divinespear_exp.wav");
    return true;
}
static FvIdentity BpTarget(V3 at,V3 direction,void* owner,int v)
{
    if(!BpZombie())return FvIdentity();FvIdentity best;float distance=8192,cosine=cosf(BpProp(v,6216,30)/RAD);
    ForEntitiesNear(at,distance,[&](void* e){V3 d=Center(e)-at;float len=Len(d);if(SfEnemy(e,owner)&&len>.01f&&len<distance&&(d.x*direction.x+d.y*direction.y+d.z*direction.z)/len>=cosine&&FvSight(at,e,owner)){distance=len;best=FvId(e);}});return best;
}
static V3 BpSpearAngles(V3 direction)
{
    // PitchOf is camera pitch (positive down). GoldSrc studio models
    // use the opposite pitch sign; retain the actual aim/velocity vector.
    return {-PitchOf(direction),YawOf(direction),0};
}
static void BpSpearSpawn(const BpAttack& a)
{
    if(!BpActive(a.owner,a.weapon,a.variant))return;V3 eye=Eye(a.owner.edict),direction=J1Aim(a.owner.edict),at=eye+direction*BpProp(a.variant,7672,25);
    TraceResult tr={};Trace(eye,at,a.owner.edict,0,tr);at=Vec(tr.vecEndPos);
    float life=BpProp(a.variant,6160,2);FvIdentity fx=BpEffect(at,BpAsset(a.variant,2),life);
    if(FvValid(fx))F<V3>(Vars(fx.edict),EV_ANGLES)=BpSpearAngles(direction);
    g_bpSpears.push_back({a.owner,a.weapon,fx,BpTarget(eye,direction,a.owner.edict,a.variant),a.variant,at,direction*BpProp(a.variant,6104,2000),Now(),Now(),Now()+life});
    SfSound(a.owner.edict,"weapons/divinespear_throw.wav");
}
static void BpSpearImpact(BpSpear& s,TraceResult& tr)
{
    V3 at=Vec(tr.vecEndPos),dir=s.velocity;float len=Len(dir);if(len>.01f)at=at-dir*(1/len);
    BpAttack a={s.owner,s.weapon,s.variant,4,0,Now()};void* direct=tr.pHit;
    if(SfObstacle(direct,s.owner.edict))BpDeal(direct,s.owner.edict,BpMode(s.variant,4872,50,s.variant?6313:5900,s.variant?1070:1000),s.weapon);
    if(direct&&SfEnemy(direct,s.owner.edict)){BpDeal(direct,s.owner.edict,BpMode(s.variant,4872,50,s.variant?6313:5900,s.variant?1070:1000),s.weapon);BpMarkEnemy(a,direct);}
    float radius=BpProp(s.variant,6552,2.7f)*SF_METER;
    ForEntitiesNear(at,radius,[&](void* enemy){if(SfObstacleReach(enemy,at,radius,s.owner.edict)){BpDeal(enemy,s.owner.edict,BpMode(s.variant,5040,s.variant?26:25,s.variant?3210:3000,s.variant?3210:3000),s.weapon);return;}if(!SfEnemy(enemy,s.owner.edict)||!RvInRadius(enemy,at,radius)||!FvSight(at,enemy,s.owner.edict))return;
        BpDeal(enemy,s.owner.edict,BpMode(s.variant,5040,s.variant?26:25,s.variant?3210:3000,s.variant?3210:3000),s.weapon);if(enemy!=direct)BpMarkEnemy(a,enemy);
        BpKnock(s.variant,enemy,at,BpMode(s.variant,5544,0,500,50),0);BpSlow(s.variant,enemy,BpProp(s.variant,5824,3),BpProp(s.variant,5880,70));
    });
    PhFx(at,BpAsset(s.variant,5),25.0f/30,.75f,25);SfSound(s.owner.edict,"weapons/divinespear_exp.wav");FvKillFx(s.effect);
}
static void BpChargePulse(BpPlayer& s)
{
    int v=s.variant;void* owner=s.owner.edict;float farRadius=BpProp(v,1848,7.5f)*SF_METER,nearRadius=BpProp(v,2184,6)*SF_METER;
    ForEntitiesNear(Origin(owner),farRadius,[&](void* e){if(SfObstacleReach(e,Eye(owner),farRadius,owner)){bool close=SfObstacleReach(e,Eye(owner),nearRadius,owner);BpDeal(e,owner,close?BpMode(v,2352,v?8:7,v?728:700,v?2704:2600):BpMode(v,2016,v?6:5,v?624:600,v?2392:2300),s.weapon);return;}if(!SfEnemy(e,owner)||!RvInRadius(e,Origin(owner),farRadius)||!FvSight(Eye(owner),e,owner))return;bool close=RvInRadius(e,Origin(owner),nearRadius);
        BpDeal(e,owner,close?BpMode(v,2352,v?8:7,v?728:700,v?2704:2600):BpMode(v,2016,v?6:5,v?624:600,v?2392:2300),s.weapon);
        BpSlow(v,e,BpProp(v,close?2240:1904,close?.75f:1),BpProp(v,close?2296:1960,close?65:150));
    });
}
static void BpPublish(BpPlayer& s)
{
    unsigned char* w=(unsigned char*)s.weapon.priv;F<int>(w,0x1c0)=s.phase==3?1:0;
    F<float>(w,584)=s.phase==3?s.chargeStart:-1;F<float>(w,592)=s.phase==3?s.chargeStart+BpProp(s.variant,1680,s.variant?2.8f:3.3f)+BpProp(s.variant,1624,.25f):-1;
}
static void BpUpdate(BpPlayer& s,int buttons)
{
    void* w=s.weapon.priv;int v=s.variant;float now=Now();BpEnergy(s);
    bool right=(buttons&SF_IN_ATTACK2)!=0,left=(buttons&1)!=0,reload=(buttons&8192)!=0;
    int& energy=F<int>((unsigned char*)w,0x160);
    const bool throwInput=reload&&energy>=(int)BpProp(v,4816,25);
    // A short RMB press is the slash. A held press goes straight into
    // charging_start, without starting or interrupting the slash sequence.
    constexpr float holdThreshold=.12f;
    if(s.phase==2){
        if(!right&&!throwInput){
            BpCancel(s);
            float cycle=(std::max)(BpProp(v,1344,1),40/30.f);
            BpAnimate(s,6,cycle);
            SfSound(s.owner.edict,"weapons/divinespear_attack4.wav");
            s.next=now+cycle;
            g_bpAttacks.push_back({s.owner,s.weapon,v,1,0,now+BpProp(v,1288,.15f)});
        }else if(right&&now>=s.chargeStart+holdThreshold&&
                 !(left&&energy>=(int)BpProp(v,2632,50))&&!throwInput){
            s.phase=3;s.chargeAnim=1;
            s.pulse=s.shield=(std::max)(now,s.chargeStart+BpProp(v,1624,.25f));
            s.loop=now+6/30.f;
            BpAnimate(s,7,6/30.f);
            BpChargeEvent(s,2);
            SfSound(s.owner.edict,"weapons/divinespear_charging_start.wav");
        }
    }
    bool charged=s.phase==3&&now>=s.chargeStart+BpProp(v,1624,.25f)+BpProp(v,1680,v?2.8f:3.3f);
    if(s.phase==3){
        // Native event 1 creates the player-attached chrg model: XYZ scale
        // 2.5, a duck-aware downward offset and a .65-second fading life.
        if(now>=s.chargeStart+BpProp(v,1624,.25f)&&now>=s.shield){BpChargeEvent(s,1);s.shield=now+.5f;}
        if(now>=s.pulse){BpChargePulse(s);s.pulse=now+(std::max)(.01f,BpProp(v,1792,.25f));}
        // Sequence 8 has STUDIO_LOOPING in all three shipped viewmodels.
        // Enter it once; resending it every .63s resets the model and its FX.
        if(s.chargeAnim==1&&now>=s.loop){s.chargeAnim=2;BpAnimate(s,8,18/30.f);}
        if(charged&&!s.readyFx){s.readyFx=true;BpChargeEvent(s,3);}
        // Keep native WeaponIdle from replacing the held looping sequence.
        ImTimer(w,0x144,1.03f);
        if(!right){
            BpCancel(s);
            if(charged){float delay=BpProp(v,3360,.3f),cycle=BpProp(v,3416,1);BpAnimate(s,9,cycle);SfSound(s.owner.edict,"weapons/divinespear_end_shoot.wav");s.next=now+cycle;s.invuln=now+cycle+BpProp(v,4032,2);g_bpAttacks.push_back({s.owner,s.weapon,v,3,0,now+delay});}
            else{BpAnimate(s,10,.23f);SfSound(s.owner.edict,"weapons/divinespear_charging_end.wav");s.next=now+.23f;}
        }
    }
    if(now<s.next){s.buttons=buttons;BpPublish(s);return;}
    if(throwInput){
        BpCancel(s);energy-=(int)BpProp(v,4816,25);float cycle=BpProp(v,5992,.75f);BpAnimate(s,12,cycle);s.next=now+cycle;s.invuln=now+cycle+BpProp(v,5936,1.5f);g_bpAttacks.push_back({s.owner,s.weapon,v,4,0,now+BpProp(v,6048,.1f)});
    }else if(left&&right&&energy>=(int)BpProp(v,2632,50)){
        // Create Storm in this input frame, before committing its energy cost.
        if(BpCycloneSpawn({s.owner,s.weapon,v,2,0,now},true)){
            BpCancel(s);energy-=(int)BpProp(v,2632,50);float cycle=BpProp(v,2688,1);BpAnimate(s,11,cycle);SfSound(s.owner.edict,"weapons/divinespear_end_shoot.wav");s.next=now+cycle;s.invuln=now+cycle+BpProp(v,3304,2);
        }
    }else if(right&&s.phase==0){
        BpCancel(s);s.phase=2;s.chargeAnim=0;s.chargeStart=now;
    }else if(left&&!right&&s.phase!=3){
        if(now-s.lastBasic>1.0f)s.combo=0;int stage=s.combo++%4;static const float delays[]={.2f,.2f,.3f,.3f},cycles[]={.3f,.3f,.4f,.7f};
        float cycle=BpProp(v,728,cycles[stage],stage);BpAnimate(s,stage+1,cycle);s.next=now+cycle;s.lastBasic=now;
        char sound[64];sprintf_s(sound,"weapons/divinespear_attack%d.wav",stage+1);SfSound(s.owner.edict,sound);g_bpAttacks.push_back({s.owner,s.weapon,v,0,stage,now+BpProp(v,672,delays[stage],stage)});
    }
    s.buttons=buttons;BpPublish(s);
}
static void __fastcall BpPerFrame(void* helper,void* edx,void* weapon)
{
    int v=BpVariant(helper);if(v<0)return;BpPlayer* s=BpState(helper,weapon);
    if(s&&s->phase==3)ImTimer(weapon,0x144,1.03f);
    g_bpOriginalFrame[v](helper,edx,weapon);if(s)BpUpdate(*s,F<int>(Vars(s->owner.edict),SF_EV_BUTTON));
}
static void BpFrame()
{
    if(!g_bpInstalled)return;float now=Now();
    for(auto& s:g_bp){if(!s.weapon.priv)continue;if(!BpOwns(s.owner,s.weapon,s.variant)){BpCancel(s);s=BpPlayer();continue;}BpEnergy(s);if(!BpActive(s.owner,s.weapon,s.variant)&&s.phase!=0){BpCancel(s);BpPublish(s);}}
    for(size_t i=0;i<g_bpAttacks.size();){BpAttack a=g_bpAttacks[i];if(now<a.at){++i;continue;}g_bpAttacks.erase(g_bpAttacks.begin()+i);if(a.kind<2)BpMelee(a);else if(a.kind==4)BpSpearSpawn(a);else BpCycloneSpawn(a,a.kind==2);}
    for(size_t i=0;i<g_bpCyclones.size();){BpCyclone& c=g_bpCyclones[i];if(!BpOwns(c.owner,c.weapon,c.variant)||now>=c.until){FvKillFx(c.effect);g_bpCyclones.erase(g_bpCyclones.begin()+i);continue;}
        c.at=c.at+c.velocity*(std::max)(0.0f,now-c.last);c.last=now;PhMove(c.effect,c.at);
        if(FvValid(c.effect)){F<float>(Vars(c.effect.edict),SF_EV_FRAME)=fmodf((now-c.start)*256,256.0f);F<float>(Vars(c.effect.edict),SF_EV_FRAMERATE)=0;}
        if(now>=c.next){int v=c.variant;float radius=BpProp(v,c.storm?2800:3528,c.storm?7:4)*SF_METER;c.next=now+BpProp(v,c.storm?3136:3864,c.storm?.4f:.3f);
            ForEntitiesNear(c.at,radius,[&](void* enemy){bool obstacle=SfObstacleReach(enemy,c.at,radius,c.owner.edict);if(!obstacle&&(!SfEnemy(enemy,c.owner.edict)||!RvInRadius(enemy,c.at,radius)))return;bool hit=false;for(auto& h:c.hit)if(FvValid(h)&&h.edict==enemy)hit=true;
                if(!hit){c.hit.push_back(FvId(enemy));BpDeal(enemy,c.owner.edict,c.storm?BpMode(v,2856,v?52:50,v?10400:10000,v?29120:28000):BpMode(v,3584,v?21:20,v?5200:5000,v?15600:15000),c.weapon);if(!obstacle)BpMarkEnemy({c.owner,c.weapon,v,0,0,now},enemy);}if(obstacle)return;
                BpKnock(v,enemy,c.at,BpProp(v,c.storm?3192:3920,c.storm?300:400),BpProp(v,c.storm?3248:3976,c.storm?200:50));
            });
        }++i;
    }
    for(size_t i=0;i<g_bpSpears.size();){BpSpear& s=g_bpSpears[i];bool remove=!BpOwns(s.owner,s.weapon,s.variant)||now>=s.until;
        if(!remove){float dt=(std::max)(0.0f,now-s.last);s.last=now;if(BpZombie()){
                if(!FvValid(s.target)||!SfEnemy(s.target.edict,s.owner.edict)||!FvSight(s.at,s.target.edict,s.owner.edict))s.target=BpTarget(s.at,s.velocity*(1/(std::max)(.001f,Len(s.velocity))),s.owner.edict,s.variant);
                if(FvValid(s.target)){V3 d=Center(s.target.edict)-s.at;float length=Len(d);if(length>.01f)s.velocity=d*(Len(s.velocity)/length);}
            }TraceResult tr={};Trace(s.at,s.at+s.velocity*dt,s.owner.edict,0,tr);
            if(tr.flFraction<1||tr.fStartSolid||tr.fAllSolid){BpSpearImpact(s,tr);remove=true;}else{s.at=Vec(tr.vecEndPos);PhMove(s.effect,s.at);if(FvValid(s.effect))F<V3>(Vars(s.effect.edict),EV_ANGLES)=BpSpearAngles(s.velocity);}}
        if(remove){FvKillFx(s.effect);g_bpSpears.erase(g_bpSpears.begin()+i);}else ++i;
    }
    static const float damageZ[]={8250,500,400,400,300,300,300,300,200,200,200,200,100,100,100,100,50,50,50,50};
    static const float damageS[]={6000,500,400,400,300,300,300,300,200,200,200,200,100,100,100,100,50,50,50,50};
    static const float intervals[]={.5f,.5f,.5f,.5f,.4f,.4f,.3f,.3f,.2f,.2f,.2f,.2f,.2f,.1f,.1f,.1f,.1f,.1f,.1f,.1f};
    for(size_t i=0;i<g_bpMarks.size();){BpMark& m=g_bpMarks[i];if(!FvValid(m.owner)||!FvValid(m.weapon)||!FvValid(m.victim)||!Alive(m.victim.edict)||now>=m.until||m.index>=20){FvKillFx(m.effect);g_bpMarks.erase(g_bpMarks.begin()+i);continue;}
        PhMove(m.effect,Center(m.victim.edict)+V3{0,0,38});if(now>=m.next){int k=m.index++;float damage=BpMode(m.variant,4368,2,damageZ[k],damageS[k],k);BpDeal(m.victim.edict,m.owner.edict,damage,m.weapon);m.next=now+BpProp(m.variant,4536,intervals[k],k);}++i;
    }
}
static float BpBeforeDamage(void* victim,void* attacker,float damage,int bits)
{
    if(damage<=0||damage>=10000||(bits&(1|32|64|0x1000000)))return damage;
    unsigned char* p=(unsigned char*)victim;unsigned char* pev=p?F<unsigned char*>(p,8):nullptr;if(!pev)return damage;void* e=F<void*>(pev,EV_CONTAINING_ENTITY);int i=e?SfIndex(e):0;
    return i&&BpOwns(g_bp[i].owner,g_bp[i].weapon,g_bp[i].variant)&&g_bp[i].owner.edict==e&&Now()<g_bp[i].invuln&&attacker!=pev?0:damage;
}
static float SafeBpBeforeDamage(void* victim,void* attacker,float damage,int bits){__try{return BpBeforeDamage(victim,attacker,damage,bits);}__except(EXCEPTION_EXECUTE_HANDLER){return damage;}}
static void BpPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_bpInstalled)return;for(int v=0;v<3;++v)for(int k=0;k<6;++k)model(BpAsset(v,k));
    for(const char* s:{"weapons/divinespear_attack1.wav","weapons/divinespear_attack2.wav","weapons/divinespear_attack3.wav","weapons/divinespear_attack4.wav","weapons/divinespear_exp.wav","weapons/divinespear_idle.wav","weapons/divinespear_idle2.wav","weapons/divinespear_idle2_2.wav","weapons/divinespear_throw.wav","weapons/divinespear_end_shoot.wav","weapons/divinespear_draw.wav","weapons/divinespear_charging_start.wav","weapons/divinespear_charging_end.wav"})sound(s);
    for(auto& s:g_bp)s=BpPlayer();g_bpAttacks.clear();g_bpCyclones.clear();g_bpSpears.clear();g_bpMarks.clear();
}
static void FixBrionac(DWORD delta)
{
    if(g_bpInstalled)return;
    for(int i=0;i<3;++i){DWORD* obj=(DWORD*)(BP_OBJECTS[i]+delta);DWORD* vt=(DWORD*)(BP_TABLES[i]+delta);if(!Readable(obj,8)||obj[0]!=BP_TABLES[i]+delta||!Readable(vt,sizeof g_bpTables[i])||vt[25]!=0x10d4a960+delta){Log("Brionac: unexpected helper %d; repair skipped",i);return;}}
    for(int i=0;i<3;++i){void** vt=(void**)(BP_TABLES[i]+delta);memcpy(g_bpTables[i],vt,sizeof g_bpTables[i]);g_bpOriginalFrame[i]=(TmHelperFn)vt[25];g_bpTables[i][25]=(void*)BpPerFrame;InterlockedExchangePointer((PVOID volatile*)(BP_OBJECTS[i]+delta),g_bpTables[i]);}
    g_bpInstalled=true;Log("Brionac revision 6: spear studio pitch corrected at launch and during homing; revision 5 charge/wing effects retained");
}
static WeaponFn g_bpClientPost=nullptr,g_bpClientThink=nullptr;static DWORD g_bpClientDelta=0;
static BpPlayer* BpClientState()
{
    unsigned char* (*local)()=*(unsigned char*(**)())(0x3a83a68+g_bpClientDelta);unsigned char* e=local?local():nullptr;int i=e?F<int>(e,0):0;
    if(i<1||i>32)return nullptr;BpPlayer& s=g_bp[i];return BpActive(s.owner,s.weapon,s.variant)?&s:nullptr;
}
static int BpBody(int original,const BpPlayer& s)
{
    bool spear=F<int>((unsigned char*)s.weapon.priv,0x160)>=(int)BpProp(s.variant,4816,25);
    bool ready=s.phase==3&&Now()>=s.chargeStart+BpProp(s.variant,1624,.25f)+BpProp(s.variant,1680,s.variant?2.8f:3.3f);
    return (original&~3)|(spear?2:0)|(ready?1:0);
}
static bool BpSelectModel(unsigned char* header,unsigned char* entity,int part,CqcStudioFn draw)
{
    if(!g_bpClientPost)return false;
    if(!header||!Readable(header,244)||memcmp(header,"IDST",4)||!strstr((char*)header+8,"v_divinespear"))return false;
    if(!entity||!Readable(entity,0x348)||part<0||part>=F<int>(header,0xcc))return false;
    int offset=F<int>(header,0xd0);if(offset<244)return false;unsigned char* bp=header+offset+part*76;
    if(!Readable(bp,76)||F<int>(bp,64)!=2||
       !((!strcmp((char*)bp,"charge_effect")&&F<int>(bp,68)==1)||(!strcmp((char*)bp,"throw_effect")&&F<int>(bp,68)==2)))return false;
    BpPlayer* s=BpClientState();auto net=WeaponNet(NetBp);if(!s&&!net)return false;
    CqcEntityFn view=*(CqcEntityFn*)(0x3a83a6c+g_bpClientDelta);if(!view||view()!=entity)return false;
    int original=F<int>(entity,0x344);F<int>(entity,0x344)=s?BpBody(original,*s):(original&~3)|net->data[0];
    __try{draw(part);}__finally{F<int>(entity,0x344)=original;}
    return true;
}
static void BpSync(void* weapon,BpPlayer& s)
{
    unsigned char* w=(unsigned char*)weapon,*server=(unsigned char*)s.weapon.priv;
    for(int off:{0x160,0x1c0,584,588,592})F<int>(w,off)=F<int>(server,off);
    for(int off:{0x134,0x13c,0x144})F<float>(w,off)=F<float>(server,off);
}
static void BpRemoteSync(void* weapon,const WeaponNetState& net)
{
    auto w=(unsigned char*)weapon;auto d=net.data;
    float time=((float(__cdecl*)())(0x2a29330+g_bpClientDelta))();
    float age=(GetTickCount()-g_weaponNetReceived)/1000.f;
    F<int>(w,0x160)=d[1];F<int>(w,0x1c0)=d[2];F<float>(w,584)=d[2]?time+d[3]/1000.f-age:-1;F<int>(w,588)=d[4];F<float>(w,592)=d[2]?time+d[5]/1000.f-age:-1;
    for(int j=0;j<3;++j)F<float>(w,0x134+j*8)=time+d[6+j]/1000.f-age;
}
static void __fastcall BpClientThink(void* w,void* edx){BpPlayer* s=BpClientState();if(s)BpSync(w,*s);else if(auto net=WeaponNet(NetBp,w))BpRemoteSync(w,*net);g_bpClientThink(w,edx);}
static void __fastcall BpClientPost(void* w,void* edx)
{
    BpPlayer* s=BpClientState();unsigned char* p=F<unsigned char*>((unsigned char*)w,0xd0);unsigned char* v=p?F<unsigned char*>(p,8):nullptr;
    auto net=WeaponNet(NetBp,w);if((!s&&!net)||!v){g_bpClientPost(w,edx);return;}if(s)BpSync(w,*s);else BpRemoteSync(w,*net);
    auto masked=RepairMaskButtons(p,true,1|SF_IN_ATTACK2|8192);
    bool charging=s?s->phase==3:net->data[2]!=0;
    __try{if(!charging)g_bpClientPost(w,edx);}__finally{RepairRestoreButtons(masked);if(s)BpSync(w,*s);else BpRemoteSync(w,*net);}
    static void* shownWeapon=nullptr;static unsigned shownSerial=0;
    int animation=s?s->animation:net->data[12]==1?net->data[9]:-1;
    unsigned serial=s?s->serial:(unsigned)net->data[10];
    bool visible=s?(charging||Now()<s->animationUntil):(net->data[12]==1&&(charging||net->data[11]>0));
    if(animation>=0&&visible&&(shownWeapon!=w||shownSerial!=serial)&&*(int*)(0x3b636f4+g_bpClientDelta)){
        if(*(int*)(0x3b6371c+g_bpClientDelta)!=animation)((SendWeaponAnimFn)(*(void***)w)[165])(w,nullptr,animation,1);
        shownWeapon=w;shownSerial=serial;
    }
}
static void FixBrionacClient(HMODULE client)
{
    FixConquerorStudio(); // shared model-selector dispatch; no second detour
    DWORD delta=(DWORD)client-0x1900000;if(g_bpClientPost&&g_bpClientDelta==delta)return;void** vt=(void**)(0x30aee80+delta);
    if(!Readable(vt,148*4)||vt[111]!=(void*)(0x26bffb0+delta)||vt[147]!=(void*)(0x26bfa40+delta)){Log("Brionac: unexpected client knife table; prediction hook skipped");return;}
    DWORD old;if(!VirtualProtect(vt+111,37*4,PAGE_READWRITE,&old))return;g_bpClientDelta=delta;g_bpClientPost=(WeaponFn)vt[111];g_bpClientThink=(WeaponFn)vt[147];vt[111]=(void*)BpClientPost;vt[147]=(void*)BpClientThink;VirtualProtect(vt+111,37*4,old,&old);
    Log("Brionac: native client charge/energy state and authoritative animations synchronized");
}
