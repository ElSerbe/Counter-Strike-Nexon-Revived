// Lycaon: direct IDA MCP CWolfPack and WOLFPACK_prop, plus the supplied review.
// Preserve native input/cast animations, property object and recharge method.
// The missing slot214 never commits the queued mode or runs either drone.
#include "lycaon_models.inl"
static const DWORD WP_TABLES[]={0x1191c2fc,0x1191c684};
static WeaponFn g_wpPrimary=nullptr,g_wpSecondary=nullptr;
struct WpPlayer
{
    FvIdentity owner,weapon,totem,range,ground;int mode=0,reportedMode=-1,reportedReady=-1;
    float nextDrain=0,nextAttack=0,nextRing=0,colorUntil=0,nextRush=0;
    int attacks=0;bool rushing=false,hadTargets=false;V3 at={};
    std::vector<FvIdentity> targets,kills;
};
struct WpVisual {FvIdentity entity;float start=0,fade=0,end=0;V3 from={},to={},bend={};};
struct WpPush {FvIdentity target;V3 velocity;float start=0,end=0;};
static std::vector<WpPlayer> g_wpPlayers;
static std::vector<WpVisual> g_wpVisuals;
static std::vector<WpPush> g_wpPushes;
static bool WpWeapon(void* w)
{
    if(!w||!Readable(w,0x240))return false;
    DWORD vt=*(DWORD*)w;return vt==WP_TABLES[0]+g_mpDelta||vt==WP_TABLES[1]+g_mpDelta;
}
static bool WpOwns(const WpPlayer& s)
{return FvValid(s.owner)&&FvValid(s.weapon)&&Alive(s.owner.edict)&&WpWeapon(s.weapon.priv)&&TmOwner(s.weapon.priv)==s.owner.edict;}
static bool WpActive(const WpPlayer& s)
{void* w=nullptr;if(!WpOwns(s))return false;SfActiveClass(s.owner.edict,&w);return w==s.weapon.priv;}
// The weapon outlives its owner in the modes that give the equipment back: without this it stayed in Phantom Rush (mode 3) when
// they died in the middle of it, and took no button any more until another one was bought (#326).
static void WpAtRest(void* weapon,int buttons)
{
    auto w=(unsigned char*)weapon;
    F<int>(w,0x218)=F<int>(w,0x21c)=0;F<unsigned char>(w,0x220)=0;F<int>(w,0x238)=-1;F<float>(w,0x14c)=3.402823466e38f;
    F<int>(w,0x234)&=buttons;
}
static WpPlayer* WpState(void* w)
{
    if(!WpWeapon(w))return nullptr;void* owner=TmOwner(w);int index=owner?SfIndex(owner):0;
    if(!owner||index<1||index>32||!Alive(owner))return nullptr;
    for(auto& s:g_wpPlayers)if(s.weapon.priv==w&&WpOwns(s))return &s;
    WpPlayer s;s.owner=FvId(owner);s.weapon=TmWeaponId(w);s.mode=F<int>((unsigned char*)w,0x218);
    if(s.mode<0||s.mode>2){WpAtRest(w,F<int>(Vars(owner),SF_EV_BUTTON));s.mode=0;}
    g_wpPlayers.push_back(s);return &g_wpPlayers.back();
}
static float WpMode(void* w,int offset,float normal,float zombie,float scenario)
{return CoopMode()?SfProp(w,offset+112,scenario):(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?SfProp(w,offset+56,zombie):SfProp(w,offset,normal);}
// Native MPToCL2 case90, not a new HUD: subtype2 mode,3 ready,4 B-loop.
// READ_LONG consumes these four little-endian bytes exactly like WRITE_LONG.
static void WpMessage(const WpPlayer& s,int subtype,int value)
{
    if(!FvValid(s.owner)||!g_MessageBegin||!g_WriteByte||!g_WriteShort||!g_MessageEnd)return;
    int index=SfIndex(s.owner.edict);if(index<1||index>32)return;
    int id=*(int*)(0x121d298c+g_mpDelta);if(id<=0)return;
    g_MessageBegin(2,id,nullptr,nullptr);g_WriteByte(90);g_WriteByte(subtype);
    if(subtype==4)g_WriteShort(index);else g_WriteByte(index);
    g_WriteByte(value);for(int i=0;i<4;++i)g_WriteByte((613>>(i*8))&255);g_MessageEnd();
}
static void WpNotify(WpPlayer& s)
{
    int mode=(s.mode==1||s.mode==2)?s.mode:0;
    if(mode!=s.reportedMode){WpMessage(s,2,mode);WpMessage(s,4,mode==2);s.reportedMode=mode;}
    int ready=F<int>((unsigned char*)s.weapon.priv,0x168)>=(int)SfProp(s.weapon.priv,4648,100);
    F<unsigned char>((unsigned char*)s.weapon.priv,0x221)=(unsigned char)ready;
    if(ready!=s.reportedReady){WpMessage(s,3,ready);s.reportedReady=ready;}
}
static FvIdentity WpFx(V3 at,const char* model,float scale,float life,int frames=0,int sequence=0,bool loop=false)
{
    if(g_sfFx.size()>=384)return {};size_t before=g_sfFx.size();SfFxSpawn(at,model,nullptr,life);
    if(g_sfFx.size()==before)return {};auto& f=g_sfFx.back();auto v=Vars(f.edict);
    // Spectral models and black-backed DDS sprites use additive blending.
    F<int>(v,SF_EV_RENDERMODE)=strstr(model,"wolfpack_totem.mdl")?0:5;F<float>(v,SF_EV_RENDERAMT)=255;
    for(int o:{0x154,0x158,0x15c})F<float>(v,o)=scale;
    F<int>(v,SF_EV_SEQUENCE)=sequence;
    if(frames){f.frames=frames;f.fps=30;f.loop=loop;f.start=Now();F<float>(v,SF_EV_FRAMERATE)=0;}
    return FvId(f.edict);
}
static V3 WpFloor(V3 at,void* owner)
{TraceResult tr={};Trace(at,at-V3{0,0,256},owner,1,tr);return tr.flFraction<1&&!tr.fStartSolid?Vec(tr.vecEndPos)+V3{0,0,2}:at;}
static void WpRange(WpPlayer& s,float radius)
{
    V3 at=WpFloor(s.at,s.owner.edict);
    if(!FvValid(s.range)){
        // Native ring band lies ~64 pixels from the center in its256px art.
        s.range=WpFx(at,"sprites/ef_wolfpack_range.spr",radius/64.f,120,21,0,true);
        if(FvValid(s.range))F<V3>(Vars(s.range.edict),EV_ANGLES)={90,0,0};
    }
    if(s.mode==1&&!FvValid(s.ground)){
        s.ground=WpFx(at,"sprites/ef_wolfpack_range2.spr",SfProp(s.weapon.priv,2856,2.4f),120,21,0,true);
        if(FvValid(s.ground))F<V3>(Vars(s.ground.edict),EV_ANGLES)={90,YawOf(J1Aim(s.owner.edict)),0};
    }
    PhMove(s.range,at);
    if(FvValid(s.range)){
        int energy=F<int>((unsigned char*)s.weapon.priv,0x160);
        float opacity=energy<20?(fmodf(Now(),.5f)<.25f?255.f:25.f):255.f;
        F<float>(Vars(s.range.edict),SF_EV_RENDERAMT)=opacity;
    }
}
static void WpEndDrone(WpPlayer& s)
{FvKillFx(s.totem);FvKillFx(s.range);FvKillFx(s.ground);s.totem={};s.range={};s.ground={};s.nextDrain=s.nextAttack=s.nextRing=0;}
static void WpSetMode(WpPlayer& s,int mode)
{
    int old=s.mode;WpEndDrone(s);s.mode=mode;auto w=(unsigned char*)s.weapon.priv;
    F<int>(w,0x218)=F<int>(w,0x21c)=mode;
    if(mode==1||mode==2){
        // Sentinel stays where its owner casts it. Vanguard follows the owner.
        s.at=mode==1?WpFloor(Origin(s.owner.edict),s.owner.edict):Origin(s.owner.edict);
        float drain=mode==1?SfProp(w,CoopMode()?1344:1288,CoopMode()?.5f:.25f):SfProp(w,CoopMode()?3080:3024,CoopMode()?.4f:.2f);
        s.nextDrain=Now()+(std::max)(.01f,drain);s.nextAttack=Now();
        if(mode==1){s.totem=WpFx(s.at,"models/wolfpack_totem.mdl",1,120,2,0,true);}
    }
    if((old==1||old==2)&&mode==0)SfSound(s.owner.edict,"weapons/wolfpack_mode_exp.wav");
    WpNotify(s);
}
static void WpCancel(WpPlayer& s)
{
    auto w=(unsigned char*)s.weapon.priv;WpSetMode(s,0);
    F<unsigned char>(w,0x220)=0;F<int>(w,0x238)=-1;F<float>(w,0x14c)=3.402823466e38f;
    if(WpActive(s)&&g_sendWeaponAnim)g_sendWeaponAnim(w,nullptr,0,0);
}
static void __fastcall WpUpdate(void* weapon,void*)
{
    auto s=WpState(weapon);if(!s)return;auto w=(unsigned char*)weapon;float now=Now();
    if(!F<unsigned char>(w,0x220))return;
    if(now>=F<float>(w,0x14c)){
        int next=F<int>(w,0x21c);
        if(next>=0&&next<=2&&next!=s->mode)WpSetMode(*s,next);
        F<float>(w,0x14c)=3.402823466e38f;
    }
    if(now>=F<float>(w,0x23c)){
        F<unsigned char>(w,0x220)=0;int seq=F<int>(w,0x238);F<int>(w,0x238)=-1;
        if(seq>=0&&WpActive(*s)&&g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,seq,0);
    }
}
static void WpInput(void* w,void* edx,WeaponFn original,int button)
{
    auto s=WpState(w);if(!s||!WpActive(*s)||s->rushing)return;
    // A second press can cancel an unfinished cast. Casting never spends the
    // entire remaining soul gauge, and switching weapons retains an active drone.
    WpUpdate(w,nullptr);auto b=(unsigned char*)w;
    if(F<int>(b,0x234)&button)return;
    if(F<unsigned char>(b,0x220)&&Now()<F<float>(b,0x14c)&&F<float>(b,0x14c)<3e38f){WpCancel(*s);return;}
    if(s->mode==0&&F<int>(b,0x160)<=0)return;
    original(w,edx);
}
static void __fastcall WpPrimary(void* w,void* edx){WpInput(w,edx,g_wpPrimary,1);}
static void __fastcall WpSecondary(void* w,void* edx){WpInput(w,edx,g_wpSecondary,SF_IN_ATTACK2);}
static std::vector<void*> WpTargets(WpPlayer& s,V3 at,float radius,int limit)
{
    std::vector<void*> found;ForEntitiesNear(at,radius+128,[&](void* e){
        if(SfDamageTarget(e,s.owner.edict)&&RvInRadius(e,at,radius)&&FvSight(at,e,s.owner.edict))found.push_back(e);
    });
    std::sort(found.begin(),found.end(),[&](void* a,void* b){if(SfActor(a)!=SfActor(b))return SfActor(a);return Len(Center(a)-at)<Len(Center(b)-at);});
    if((int)found.size()>limit)found.resize((std::max)(0,limit));return found;
}
static void WpDamage(WpPlayer& s,void* enemy,float damage)
{
    if(!SfDamageTarget(enemy,s.owner.edict)||damage<=0)return;
    if(SfObstacle(enemy,s.owner.edict)){SfHurt(enemy,s.owner.edict,damage,2);return;}
    // Use the same native hit blood path as the other restored weapons.
    float hp=F<float>(Vars(enemy),EV_HEALTH);DhBlood(enemy,s.owner.edict,damage);FvDeal(enemy,s.owner.edict,damage,false,s.weapon.priv);
    if(F<float>(Vars(enemy),EV_HEALTH)<hp)SboNativeHit(s.owner.edict);
    if(hp>0&&(!Alive(enemy)||F<float>(Vars(enemy),EV_HEALTH)<=0)&&s.rushing){
        auto killed=FvId(enemy);for(auto& k:s.kills)if(k.edict==killed.edict&&k.serial==killed.serial)return;
        s.kills.push_back(killed);auto w=(unsigned char*)s.weapon.priv;
        // Native Rift-specific refund is separate from ordinary scenario.
        bool rift=strstr(String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME)),"zsrift")!=nullptr;
        int gain=(int)SfProp(w,rift?5768:5712,rift?1:15);
        F<int>(w,0x168)=(std::min)(100,F<int>(w,0x168)+gain);
    }
}
static void WpControl(WpPlayer& s,void* enemy,V3 from,int kind)
{
    if(!SfActor(enemy)||!Alive(enemy)||SfBoss(enemy))return;void* w=s.weapon.priv;
    int base=kind==0?1680:kind==1?3416:6496;
    auto v=Vars(enemy);int flags=F<int>(v,EV_FLAGS),band=0;
    if(!(flags&SF_FL_ONGROUND)){
        auto velocity=F<V3>(v,EV_VELOCITY);
        band=(velocity.x*velocity.x+velocity.y*velocity.y)>.01f?2:1;
    }else if(flags&0x4000)band=3;
    float force=WpMode(w,base+band*168,100,kind==0?650:kind==1?450:250,100);
    if(force>0)SfKnock(enemy,from,force,0);
    int vel=kind==0?2352:kind==1?4088:7168;
    float modifier=WpMode(w,vel,1,kind==0?.6f:kind==1?.2f:.4f,kind==2?.8f:.6f);
    int control=kind==0?2688:kind==1?4424:5544;
    float speed=SfProp(w,control+56,kind==0?120:kind==1?90:80);
    float maximum=F<float>(v,EV_MAXSPEED);
    if(maximum>0&&modifier>0)speed=(std::min)(speed,maximum*modifier);
    // Native TakeDamage retains the victim's own hit/flinch animation.
    FvSlowEnemy(enemy,SfProp(w,control,kind==1?.9f:1.f),speed);
}
static void WpExplosionPush(WpPlayer& s,void* enemy,V3 at)
{
    if(!Alive(enemy)||SfBoss(enemy))return;void* w=s.weapon.priv;
    V3 d=Origin(enemy)-at;d.z=0;
    if(Len(d)<1){d=Origin(enemy)-Origin(s.owner.edict);d.z=0;float length=Len(d);
        if(length<1){d=J1Aim(s.owner.edict);d.z=0;length=Len(d);}
        if(length<.001f)d={1,0,0};else d=d*(1.f/length);
        at=Origin(enemy)-d*2;
    }
    SfKnock(enemy,at,WpMode(w,5040,0,1500,300),WpMode(w,5208,100,100,100));
    float duration=WpMode(w,4872,0,.5f,.5f);if(duration<=0)return;
    WpPush push={FvId(enemy),F<V3>(Vars(enemy),EV_VELOCITY),Now(),Now()+duration};
    for(auto& old:g_wpPushes)if(old.target.edict==enemy){old=push;return;}
    g_wpPushes.push_back(push);
}
static void WpDrone(WpPlayer& s,float now)
{
    if(s.mode!=1&&s.mode!=2)return;auto w=(unsigned char*)s.weapon.priv;bool fixed=s.mode==1;
    if(!fixed)s.at=Origin(s.owner.edict);
    else if(!FvValid(s.totem)){s.totem=WpFx(s.at,"models/wolfpack_totem.mdl",1,120,2,0,true);}
    float drain=SfProp(w,fixed?(CoopMode()?1344:1288):(CoopMode()?3080:3024),fixed?(CoopMode()?.5f:.25f):(CoopMode()?.4f:.2f));
    drain=(std::max)(.01f,drain);
    if(now>=s.nextDrain){int ticks=1+(int)((now-s.nextDrain)/drain);F<int>(w,0x160)=(std::max)(0,F<int>(w,0x160)-ticks);s.nextDrain+=ticks*drain;}
    if(F<int>(w,0x160)<=0){WpCancel(s);return;}
    float radius=SfProp(w,fixed?1400:3136,fixed?10.1f:8.3f)*SF_METER;
    WpRange(s,radius);
    if(now<s.nextAttack)return;
    s.nextAttack=now+(std::max)(.01f,SfProp(w,fixed?1232:2968,fixed?.6f:.2f));
    auto targets=WpTargets(s,s.at,radius,(int)SfProp(w,fixed?1456:3192,fixed?3:4));
    for(void* enemy:targets){
        WpDamage(s,enemy,WpMode(w,fixed?1512:3248,fixed?15:6,fixed?1157:409,fixed?3097:743));
        WpFx(Center(enemy),"sprites/ef_wolfpack_hit.spr",SfProp(w,2800,.5f),.5f,15);
        WpControl(s,enemy,s.at,fixed?0:1);
    }
}
static void __fastcall WpRush(void* weapon,void*)
{
    auto s=WpState(weapon);if(!s||!WpActive(*s)||s->rushing)return;auto w=(unsigned char*)weapon;
    // Generic ItemPostFrame also invokes Reload automatically at empty clip.
    // Phantom Rush is an explicit R press, never an automatic empty reload.
    if(!(F<int>(Vars(s->owner.edict),SF_EV_BUTTON)&0x2000))return;
    if(F<int>(w,0x234)&0x2000)return;
    int cost=(std::max)(1,(int)SfProp(w,4648,100));if(F<int>(w,0x168)<cost)return;
    F<int>(w,0x168)-=cost;WpEndDrone(*s);s->mode=3;F<int>(w,0x218)=F<int>(w,0x21c)=3;
    F<unsigned char>(w,0x220)=0;F<int>(w,0x238)=-1;F<float>(w,0x14c)=3.402823466e38f;
    s->rushing=true;s->attacks=0;s->nextRush=Now()+SfProp(w,840,.1f);s->colorUntil=Now()+SfProp(w,672,1.5f);
    if(g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,0,0); // leave the A/B hand-effects loop immediately
    s->targets.clear();s->kills.clear();
    for(void* e:WpTargets(*s,Eye(s->owner.edict),SfProp(w,5376,20)*SF_METER,(int)SfProp(w,4592,2)))s->targets.push_back(FvId(e));
    s->hadTargets=!s->targets.empty();
    SfSound(s->owner.edict,"weapons/wolfpack_fire.wav");
    if(g_sfFx.size()<384)SfFxSpawn(Origin(s->owner.edict),nullptr,"weapons/wolfpack_fire_fx.wav",6);
    WpFx(WpFloor(Origin(s->owner.edict),s->owner.edict),"models/ef_wolfpack_explo.mdl",1,.6f,18);
    ImTimer(w,0x134,SfProp(w,1120,.2f));ImTimer(w,0x13c,SfProp(w,1120,.2f));WpNotify(*s);
}
// Alternate left, center and right lanes. The side displacement vanishes at
// launch and impact, so every wolf emerges from its owner and converges again.
static V3 WpWolfBend(V3 from,V3 to,int sequence)
{
    V3 d=to-from;float horizontal=sqrtf(d.x*d.x+d.y*d.y);
    if(horizontal<.001f||sequence==1)return {};
    float width=(std::min)(160.f,horizontal*.35f),side=sequence==0?-1.f:1.f;
    return V3{-d.y/horizontal,d.x/horizontal,0}*(side*width);
}
static void WpMoveWolf(const WpVisual& v,float progress)
{
    const float pi=3.141592654f;V3 d=v.to-v.from;
    float arc=progress>0&&progress<1?sinf(pi*progress):0;
    PhMove(v.entity,v.from+d*progress+v.bend*arc);
    V3 tangent=d+v.bend*(pi*cosf(pi*progress));
    if(Len(tangent)>.001f)F<V3>(Vars(v.entity.edict),EV_ANGLES)={PitchOf(tangent),YawOf(tangent),0};
}
static void WpRushStep(WpPlayer& s,float now)
{
    if(!s.rushing||now<s.nextRush)return;void* w=s.weapon.priv;
    float maxDistance=SfProp(w,5432,35)*SF_METER;
    for(size_t i=0;i<s.targets.size();){auto& id=s.targets[i];
        if(!FvValid(id)||!SfDamageTarget(id.edict,s.owner.edict)||Len(Center(id.edict)-Eye(s.owner.edict))>maxDistance||
           !FvSight(Eye(s.owner.edict),id.edict,s.owner.edict))s.targets.erase(s.targets.begin()+i);else ++i;
    }
    int maximum=(std::max)(0,(std::min)(8,(int)SfProp(w,4592,2)));
    float acquire=s.attacks?maxDistance:SfProp(w,5376,20)*SF_METER;
    for(void* e:s.hadTargets?WpTargets(s,Eye(s.owner.edict),acquire,64):std::vector<void*>{}){
        if((int)s.targets.size()>=maximum)break;bool present=false;
        for(auto& id:s.targets)if(id.edict==e){present=true;break;}
        if(!present)s.targets.push_back(FvId(e));
    }
    if(!s.hadTargets){
        V3 from=Eye(s.owner.edict),to=from+J1Aim(s.owner.edict)*SfProp(w,5656,400);
        int sequence=s.attacks%3;
        auto wolf=WpFx(from,"models/ef_wolfpack_wolf.mdl",1,1.4f,sequence==1?43:42,sequence);
        if(FvValid(wolf)){
            F<V3>(Vars(wolf.edict),EV_ANGLES)={PitchOf(to-from),YawOf(to-from),0};
            g_wpVisuals.push_back({wolf,now,now+.5f,now+1.4f,from,to,WpWolfBend(from,to,sequence)});
            WpMoveWolf(g_wpVisuals.back(),0);
        }
    }
    bool final=s.attacks+1>=(int)SfProp(w,4760,10);
    for(auto id:s.targets){if(!FvValid(id)||!SfDamageTarget(id.edict,s.owner.edict))continue;
        V3 at=Center(id.edict),floor=WpFloor(at,s.owner.edict);int sequence=s.attacks%3;
        float duration=SfProp(w,6384,.5f),fade=SfProp(w,6440,.44f);
        V3 from=Eye(s.owner.edict);
        auto wolf=WpFx(from,"models/ef_wolfpack_wolf.mdl",1,duration+fade,sequence==1?43:42,sequence);
        if(FvValid(wolf)){F<V3>(Vars(wolf.edict),EV_ANGLES)={PitchOf(at-from),YawOf(at-from),0};g_wpVisuals.push_back({wolf,now,now+duration,now+duration+fade,from,at,WpWolfBend(from,at,sequence)});WpMoveWolf(g_wpVisuals.back(),0);}
        WpFx(at,"sprites/ef_wolfpack_wolf_explo.spr",SfProp(w,6328,1.28f),.5f,15);
        WpDamage(s,id.edict,WpMode(w,5824,4,4016,5731));
        for(void* enemy:WpTargets(s,at,SfProp(w,5488,3)*SF_METER,64))
            if(enemy!=id.edict)WpDamage(s,enemy,WpMode(w,5992,2,2438,6699));
        WpControl(s,id.edict,Eye(s.owner.edict),2);
        const char* sounds[]={"weapons/wolfpack_fire_exp1.wav","weapons/wolfpack_fire_exp2.wav","weapons/wolfpack_fire_exp3.wav"};
        if(g_sfFx.size()<384)SfFxSpawn(at,nullptr,sounds[sequence],3);
        if(final){
            float scale=SfProp(w,6328,1.28f);WpFx(floor,"models/ef_wolfpack_explo.mdl",scale,.6f,18);
            for(void* enemy:WpTargets(s,at,SfProp(w,4816,4)*SF_METER,64)){
                WpDamage(s,enemy,WpMode(w,6160,10,1515,4050));
                WpExplosionPush(s,enemy,at);
            }
        }
    }
    ++s.attacks;s.nextRush=now+(std::max)(.01f,SfProp(w,4704,.13f));
    if(final){s.rushing=false;WpSetMode(s,0);if(WpActive(s)&&g_sendWeaponAnim)g_sendWeaponAnim(w,nullptr,0,0);}
}
static void WpPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_wpPrimary)return;
    for(const char* asset:{"models/wolfpack_totem.mdl","models/ef_wolfpack_wolf.mdl","models/ef_wolfpack_explo.mdl","sprites/ef_wolfpack_hit.spr","sprites/ef_wolfpack_wolf_explo.spr","sprites/ef_wolfpack_range.spr","sprites/ef_wolfpack_range2.spr"})model(asset);
    for(const char* asset:{"weapons/wolfpack_fire.wav","weapons/wolfpack_fire_exp1.wav","weapons/wolfpack_fire_exp2.wav","weapons/wolfpack_fire_exp3.wav","weapons/wolfpack_fire_fx.wav","weapons/wolfpack_mode_exp.wav","weapons/wolfpack_idle.wav","weapons/wolfpack_idle_B_mode.wav","weapons/wolfpack_charge.wav"})sound(asset);
    g_wpPlayers.clear();g_wpVisuals.clear();g_wpPushes.clear();
}
static void WpFrame()
{
    if(!g_wpPrimary)return;float now=Now();
    for(int i=1;i<=32;++i){void* owner=SfPlayerAt(i),*w=nullptr;if(owner&&!*(int*)owner&&PrivateOf(owner)&&Alive(owner))SfActiveClass(owner,&w);if(WpWeapon(w))WpState(w);}
    for(size_t i=0;i<g_wpPlayers.size();){auto& s=g_wpPlayers[i];
        if(!WpOwns(s)){WpEndDrone(s);if(FvValid(s.weapon)&&WpWeapon(s.weapon.priv))WpAtRest(s.weapon.priv,0);if(FvValid(s.owner)){s.mode=0;WpMessage(s,2,0);WpMessage(s,3,0);WpMessage(s,4,0);}g_wpPlayers.erase(g_wpPlayers.begin()+i);continue;}
        // Native routine controls both regeneration clocks. Its boolean says
        // whether a drone remains active; no active A/B mode regains soul energy.
        ((void(__fastcall*)(void*,void*,int))(0x11281380+g_mpDelta))(s.weapon.priv,nullptr,s.mode==1||s.mode==2);
        WpUpdate(s.weapon.priv,nullptr);WpDrone(s,now);WpRushStep(s,now);WpNotify(s);++i;
    }
    for(size_t i=0;i<g_wpVisuals.size();){auto& v=g_wpVisuals[i];
        if(!FvValid(v.entity)||now>=v.end){g_wpVisuals.erase(g_wpVisuals.begin()+i);continue;}
        float travel=(std::max)(.01f,v.fade-v.start);
        float progress=(std::max)(0.f,(std::min)(1.f,(now-v.start)/travel));
        WpMoveWolf(v,progress);
        if(now>v.fade)F<float>(Vars(v.entity.edict),SF_EV_RENDERAMT)=255*(v.end-now)/(v.end-v.fade);++i;
    }
    // The dedicated-server push scheduler is absent. Keep its native duration
    // finite and decay horizontal force to rest over that window; retain Z
    // physics after the initial impulse. Collision remains engine-owned.
    for(size_t i=0;i<g_wpPushes.size();){auto& p=g_wpPushes[i];
        if(!FvValid(p.target)||!Alive(p.target.edict)||SfBoss(p.target.edict)){g_wpPushes.erase(g_wpPushes.begin()+i);continue;}
        float f=(std::max)(0.f,(p.end-now)/(p.end-p.start));auto v=Vars(p.target.edict);
        F<float>(v,EV_VELOCITY)=p.velocity.x*f;F<float>(v,EV_VELOCITY+4)=p.velocity.y*f;
        if(now>=p.end)g_wpPushes.erase(g_wpPushes.begin()+i);else ++i;
    }
}
static void FixLycaon(DWORD delta)
{
    if(g_wpPrimary)return;int count=0;
    for(DWORD address:WP_TABLES){auto vt=(void**)(address+delta);
        if(!Readable(vt,215*4)||vt[167]!=(void*)(0x11281070+delta)||vt[168]!=(void*)(0x112811e0+delta)||vt[214]!=(void*)(0x10657440+delta))continue;
        DWORD old;if(!VirtualProtect(vt+167,48*4,PAGE_READWRITE,&old))continue;
        g_wpPrimary=(WeaponFn)vt[167];g_wpSecondary=(WeaponFn)vt[168];vt[167]=(void*)WpPrimary;vt[168]=(void*)WpSecondary;vt[169]=(void*)WpRush;vt[214]=(void*)WpUpdate;
        VirtualProtect(vt+167,48*4,old,&old);++count;
    }
    Log("Lycaon: original casts/recharge retained; Vanguard, Sentinel, Phantom Rush and recall restored on %d tables",count);
}
static DWORD g_wpcDelta=0;static std::map<DWORD,WeaponFn> g_wpcPost;
static WpPlayer* WpLocal()
{
    if(g_wpcPost.empty())return nullptr;auto get=*(CqcEntityFn*)(0x3a83a68+g_wpcDelta);auto local=get?get():nullptr;
    int index=local&&Readable(local,4)?F<int>(local,0):0;if(index<1||index>32)return nullptr;
    for(auto& s:g_wpPlayers)if(WpOwns(s)&&SfIndex(s.owner.edict)==index)return &s;return nullptr;
}
static void WpSync(void* weapon,WpPlayer* s)
{
    auto client=(unsigned char*)weapon;
    if(!s){if(auto net=WeaponNet(NetWp,weapon)){auto d=net->data;F<int>(client,0x160)=d[0];F<int>(client,0x168)=d[1];F<int>(client,0x220)=d[2];F<int>(client,0x224)=d[3];F<int>(client,0x1c0)=(F<int>(client,0x1c0)&~4)|(d[4]?4:0);F<unsigned char>(client,0x228)=(unsigned char)d[5];}return;}
    auto server=(unsigned char*)s->weapon.priv;
    for(int offset:{0x160,0x168})F<int>(client,offset)=F<int>(server,offset);
    for(int offset:{0x218,0x21c})F<int>(client,offset+8)=F<int>(server,offset);
    bool ready=F<int>(server,0x168)>=(int)SfProp(server,4648,100);
    // CHUDWolfPack::Draw reads bit4 at client1c0 to draw the original, fixed
    // screen-center wolf glyph. The reference shows it with the100% vignette.
    F<int>(client,0x1c0)=(F<int>(client,0x1c0)&~4)|(ready?4:0);
    F<unsigned char>(client,0x228)=F<unsigned char>(server,0x220);
    // Keep client229 from the previous frame. Original PostFrame snapshots it,
    // invokes its native readiness updater, then enables/disables the screen
    // webm on that edge. Pre-copying it suppresses both native transitions.
}
static void __fastcall WpClientPost(void* weapon,void* edx)
{
    auto original=g_wpcPost.find(*(DWORD*)weapon);if(original==g_wpcPost.end())return;
    auto s=WpLocal();WpSync(weapon,s);original->second(weapon,edx);WpSync(weapon,s);
}
static void WpSelectSkin(unsigned char* header,unsigned char* entity)
{
    if(!header||!entity||!Readable(header,244)||memcmp(header,"IDST",4)||!strstr((const char*)header+8,"v_wolfpack")||F<int>(header,196)!=2||!Readable(entity,0x348))return;
    auto s=WpLocal();auto net=WeaponNet(NetWp);if((!s||!WpActive(*s))&&!net)return;auto get=*(CqcEntityFn*)(0x3a83a6c+g_wpcDelta);
    if(get&&get()==entity){
        if(!s){F<unsigned short>(entity,0x310)=net->data[6];F<int>(entity,0x344)=(F<int>(entity,0x344)&~1)|(net->data[7]?1:0);return;}
        F<unsigned short>(entity,0x310)=Now()<s->colorUntil?1:0;
        auto w=(unsigned char*)s->weapon.priv;int queued=F<int>(w,0x21c);
        bool effect=s->mode==1||s->mode==2||
            (F<unsigned char>(w,0x220)&&(queued==1||queued==2));
        // The original effect bodygroup contains the expanded gold gear and
        // energy strands. Only its low bit changes; hand bit1 is retained.
        F<int>(entity,0x344)=(F<int>(entity,0x344)&~1)|(effect?1:0);
    }
}
static void FixLycaonClient(HMODULE client)
{
    DWORD delta=(DWORD)client-0x1900000;if(!g_wpcPost.empty()&&delta==g_wpcDelta)return;WpInstallSpriteLoader();FixConquerorStudio();int count=0;
    for(DWORD address:{0x3089944UL,0x3089530UL}){auto vt=(void**)(address+delta);
        if(!Readable(vt,215*4)||vt[167]!=(void*)(0x2493ef0+delta)||vt[111]!=(void*)(0x24941e0+delta)||
           vt[213]!=(void*)(0x24944d0+delta)||vt[214]!=(void*)(0x2494520+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,4,PAGE_READWRITE,&old))continue;
        g_wpcDelta=delta;g_wpcPost[address+delta]=(WeaponFn)vt[111];vt[111]=(void*)WpClientPost;VirtualProtect(vt+111,4,old,&old);
        ++count;
    }
    Log("Lycaon revision5: verified native readiness entry retained; authoritative mode/gauge and body visuals on %d client tables",count);
}
