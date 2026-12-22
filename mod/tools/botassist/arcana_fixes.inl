// Arcana I..VI: shared CBurstDischarge callbacks, separate native property
// objects. Keep native ammo/reload/animations; replace the old bullet guess.
static WeaponFn g_acPrimary=nullptr,g_acSecondary=nullptr,g_acPost=nullptr;
struct AcPlayer {FvIdentity owner,weapon;int variant;float charge=0,until=0,immune=0;int animation=-1;unsigned animationSerial=0,playedSerial=0;};
struct AcMissile {FvIdentity owner,weapon,effect;int variant;V3 at,velocity;float start,last,until;std::vector<FvIdentity> hits;};
static std::vector<AcPlayer> g_ac;
static std::vector<AcMissile> g_acMissiles;
static const DWORD AC_TABLES[6][2]={{0x11831d78,0x11830578},{0x11831a28,0x11830900},{0x118316d8,0x11830c88},{0x118320c8,0x11830228},{0x11831388,0x11830ff4},{0x11832418,0x1182febc}};
static int AcVariant(void* w)
{
    if(!w||!Readable(w,12))return -1;DWORD vt=*(DWORD*)w;
    for(int i=0;i<6;++i)for(int j=0;j<2;++j)if(vt==AC_TABLES[i][j]+g_mpDelta)return i;return -1;
}
static float AcProp(void* w,int offset,float fallback)
{
    unsigned char* prop=F<unsigned char*>((unsigned char*)w,0x204);unsigned char* value=prop?prop+offset:nullptr;
    if(!value||!Readable(value,56)||F<DWORD>(value,28)==F<DWORD>(value,32))return fallback;
    // Native 106452d0 takes the property OBJECT in ECX, then (value,
    // enhancement). Native client 02000500 explicitly loads ECX from +204.
    // It resolves the property's modification category and level itself.
    typedef float(__fastcall* Getter)(void*,void*,void*,int);
    float result=((Getter)(0x106452d0+g_mpDelta))(prop,nullptr,value,F<int>((unsigned char*)w,0x130));
    return result==result?result:fallback;
}
static float AcMode(void* w,int offset,float p,float z,float s)
{
    return CoopMode()?AcProp(w,offset+112,s):(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?AcProp(w,offset+56,z):AcProp(w,offset,p);
}
static bool AcOwns(const FvIdentity& owner,const FvIdentity& weapon)
{
    return FvValid(owner)&&FvValid(weapon)&&Alive(owner.edict)&&AcVariant(weapon.priv)>=0&&TmOwner(weapon.priv)==owner.edict;
}
static bool AcActive(const AcPlayer& s){if(!AcOwns(s.owner,s.weapon))return false;void* w=nullptr;SfActiveClass(s.owner.edict,&w);return w==s.weapon.priv;}
static AcPlayer* AcState(void* w)
{
    int variant=AcVariant(w);void* owner=variant>=0?TmOwner(w):nullptr;if(!owner||!Alive(owner))return nullptr;
    for(auto& s:g_ac)if(s.weapon.priv==w&&AcOwns(s.owner,s.weapon))return &s;
    AcPlayer s;s.owner=FvId(owner);s.weapon=TmWeaponId(w);s.variant=variant;s.charge=Now()+(std::max)(.001f,AcProp(w,840,.15f));g_ac.push_back(s);return &g_ac.back();
}
static void AcAnimate(AcPlayer& s,int animation,float delay)
{
    s.animation=animation;++s.animationSerial;
    if(AcActive(s)&&g_sendWeaponAnim)g_sendWeaponAnim(s.weapon.priv,nullptr,animation,0);
    for(int off:{0x134,0x13c,0x144})ImTimer(s.weapon.priv,off,delay);
}
static void AcUpdate(AcPlayer& s)
{
    unsigned char* w=(unsigned char*)s.weapon.priv;int& state=F<int>(w,0x1c0);int& gauge=F<int>(w,0x168);float now=Now();
    if(s.variant==0){state=0;gauge=0;return;} // I has no Buster Form.
    float interval=(std::max)(.001f,AcProp(w,840,.15f));
    if(state<=1){
        gauge=(std::max)(0,(std::min)(100,gauge));
        if(state==0&&gauge<100&&now>=s.charge){int n=1+(int)((now-s.charge)/interval);gauge=(std::min)(100,gauge+n);s.charge+=n*interval;}
        if(gauge>=100){state=1;s.charge=now+interval;}
    }else if(state==2&&now>=F<float>(w,0x21c)){
        state=3;s.until=now+AcProp(w,896,30);if(AcActive(s)&&g_sendWeaponAnim)g_sendWeaponAnim(w,nullptr,0,0);
    }else if(state==3&&now>=s.until){state=4;F<float>(w,0x21c)=now+1.03f;AcAnimate(s,6,1.03f);}
    else if(state==4&&now>=F<float>(w,0x21c)){state=0;gauge=0;s.charge=now+interval;if(AcActive(s)&&g_sendWeaponAnim)g_sendWeaponAnim(w,nullptr,0,0);}
}
static void AcPublishVisual(AcPlayer& s,void* target,V3 at)
{
    int shooter=SfIndex(s.owner.edict);
    if(!shooter||!g_MessageBegin||!g_MessageEnd||!g_WriteByte)return;
    int message=*(int*)(0x121d298c+g_mpDelta);
    if(message<=0||message>255)return;
    WeaponNetState packet={0xe7,0xa9,1,NetAcVisual,
        s.variant==5?660:s.variant==4?587:s.variant==3?659:585,{}};
    packet.data[0]=shooter;
    packet.data[1]=target&&g_IndexOfEdict?g_IndexOfEdict(target):0;
    memcpy(packet.data+2,&at,sizeof at);
    // Every viewer needs the confirmed endpoint, independent of the weapon
    // they have equipped. The client resolves the original muzzle attachment.
    g_MessageBegin(2,message,nullptr,nullptr);
    auto bytes=(unsigned char*)&packet;
    for(size_t i=0;i<sizeof packet;++i)g_WriteByte(bytes[i]);
    g_MessageEnd();
}
static void AcGuided(AcPlayer& s)
{
    void* w=s.weapon.priv;void* owner=s.owner.edict;V3 eye=Eye(owner),aim=J1Aim(owner);
    float range=AcProp(w,56,15.1f)*SF_METER,height=AcProp(w,112,4)*SF_METER,angle=AcProp(w,168,90);
    int cap=(std::max)(1,(std::min)(32,(int)AcProp(w,224,3)));std::vector<std::pair<float,FvIdentity>> targets;
    float flat=sqrtf(aim.x*aim.x+aim.y*aim.y);V3 horizontal=flat>.001f?V3{aim.x/flat,aim.y/flat,0}:V3{1,0,0};
    ForEntitiesNear(eye,range+height,[&](void* enemy){
        if(!SfDamageTarget(enemy,owner)||!FvSight(eye,enemy,owner))return;V3 delta=Center(enemy)-eye;float xy=sqrtf(delta.x*delta.x+delta.y*delta.y);
        if(flat>.001f){
            if(xy>range||fabsf(delta.z-xy*aim.z/flat)>height)return;
            if(xy>.001f&&(delta.x*horizontal.x+delta.y*horizontal.y)/xy<cosf(angle*.5f/RAD))return;
        }else if(Len(delta)>range||delta.z*aim.z<0||xy>height)return;
        targets.push_back({Len(delta),FvId(enemy)});
    });
    std::sort(targets.begin(),targets.end(),[](const std::pair<float,FvIdentity>& a,const std::pair<float,FvIdentity>& b){if(SfActor(a.second.edict)!=SfActor(b.second.edict))return SfActor(a.second.edict);return a.first<b.first;});
    int count=0;for(auto& entry:targets){if(count>=cap)break;if(!FvValid(entry.second)||!SfDamageTarget(entry.second.edict,owner))continue;
        void* target=entry.second.edict;V3 at=Center(target);AcPublishVisual(s,target,at);float damage=AcMode(w,280,24,1000,3000);
        TraceResult tr={};Trace(eye,at,owner,0,tr);
        if(tr.pHit==target)DehTraceDamage(target,owner,damage,aim,tr,false);else{DhBlood(target,owner,damage);FvDeal(target,owner,damage,false,w);}++count;
    }
    if(!count){TraceResult tr={};Trace(eye,eye+aim*range,owner,0,tr);AcPublishVisual(s,nullptr,Vec(tr.vecEndPos));}
}
static const char* AcMissileModel(int v){return v==5?"models/ef_burstdischarge6_02.mdl":v>=3?"models/ef_burstdischargeadv02.mdl":"models/ef_burstdischarge02.mdl";}
static void AcLaunch(AcPlayer& s)
{
    V3 aim=J1Aim(s.owner.edict),at=Eye(s.owner.edict)+aim*(AcProp(s.weapon.priv,1064,2.2f)*SF_METER)+V3{0,0,AcProp(s.weapon.priv,1120,.2f)*SF_METER};
    TraceResult tr={};Trace(Eye(s.owner.edict),at,s.owner.edict,1,tr);if(tr.flFraction<1)at=Vec(tr.vecEndPos)-aim*2;
    float start=Now()+(std::max)(0.0f,AcProp(s.weapon.priv,1008,.1f)),life=AcProp(s.weapon.priv,2016,2);
    g_acMissiles.push_back({s.owner,s.weapon,FvIdentity(),s.variant,at,aim*AcProp(s.weapon.priv,1960,1600),start,start,start+life,{}});
}
static void __fastcall AcPrimary(void* w,void* edx)
{
    AcPlayer* s=AcState(w);if(!s){g_acPrimary(w,edx);return;}AcUpdate(*s);if(!AcActive(*s))return;
    unsigned char* weapon=(unsigned char*)w;int mode=F<int>(weapon,0x1c0),clip=F<int>(weapon,0x160),missiles=F<int>(weapon,0x220);
    g_acPrimary(w,edx);
    if(mode<=1&&F<int>(weapon,0x160)<clip)AcGuided(*s);
    else if(mode==3&&F<int>(weapon,0x220)<missiles){s->animation=F<int>(weapon,0x220)>0?5:7;++s->animationSerial;AcLaunch(*s);}
}
static void __fastcall AcSecondary(void* w,void* edx)
{
    AcPlayer* s=AcState(w);if(!s||s->variant==0||!AcActive(*s))return;AcUpdate(*s);
    unsigned char* weapon=(unsigned char*)w;if(F<int>(weapon,0x1c0)!=1||F<int>(weapon,0x168)<100)return;
    g_acSecondary(w,edx);if(F<int>(weapon,0x1c0)!=2)return;
    s->animation=4;++s->animationSerial;
    s->immune=Now()+(std::max)(0.0f,AcProp(w,2744,0));
    float radius=AcProp(w,1288,4)*SF_METER;V3 at=Origin(s->owner.edict);
    ForEntitiesNear(at,radius,[&](void* enemy){
        if(!SfEnemy(enemy,s->owner.edict)||!RvInRadius(enemy,at,radius)||!FvSight(Eye(s->owner.edict),enemy,s->owner.edict))return;
        float xy=AcMode(w,1344,0,1200,500),up=AcMode(w,1512,0,200,100);if(xy>0||up>0)SfKnock(enemy,at,xy,up);
    });
}
static void __fastcall AcPost(void* w,void* edx)
{
    AcPlayer* s=AcState(w);if(!s||!AcActive(*s)){g_acPost(w,edx);return;}AcUpdate(*s);
    unsigned char* v=Vars(s->owner.edict);int buttons=F<int>(v,SF_EV_BUTTON),mode=F<int>((unsigned char*)w,0x1c0);
    // Transform has priority even when primary fire's timer is still running.
    if((buttons&SF_IN_ATTACK2)&&mode==1){AcSecondary(w,edx);mode=F<int>((unsigned char*)w,0x1c0);}
    int routed=buttons&~SF_IN_ATTACK2;
    if(mode==3&&(buttons&SF_IN_ATTACK2))routed|=1;
    if(mode==2||mode==4)routed&=~1;
    F<int>(v,SF_EV_BUTTON)=routed;
    __try{g_acPost(w,edx);}__finally{F<int>(v,SF_EV_BUTTON)=(F<int>(v,SF_EV_BUTTON)&~(1|SF_IN_ATTACK2))|(buttons&(1|SF_IN_ATTACK2));}
}
static void AcMissileHit(AcMissile& m,V3 from,V3 to)
{
    V3 segment=to-from;float length=segment.x*segment.x+segment.y*segment.y+segment.z*segment.z;void* w=m.weapon.priv;
    float radius=AcProp(w,1736,4)*SF_METER;
    ForEntitiesNear((from+to)*.5f,radius+sqrtf(length)*.5f,[&](void* enemy){
        if(!SfDamageTarget(enemy,m.owner.edict))return;for(auto& h:m.hits)if(FvValid(h)&&h.edict==enemy)return;
        V3 delta=Center(enemy)-from;float t=length>.001f?(delta.x*segment.x+delta.y*segment.y+delta.z*segment.z)/length:0;t=(std::max)(0.0f,(std::min)(1.0f,t));V3 nearest=from+segment*t;
        if(!RvInRadius(enemy,nearest,radius)||!FvSight(nearest,enemy,m.owner.edict))return;
        m.hits.push_back(FvId(enemy));float damage=AcMode(w,1792,31,9800,28000);DhBlood(enemy,m.owner.edict,damage);FvDeal(enemy,m.owner.edict,damage,false,w);
        if(Alive(enemy)){float xy=AcMode(w,2072,0,1100,500),up=AcMode(w,2240,0,0,0);if(xy>0||up>0)SfKnock(enemy,nearest,xy,up);
            float time=AcMode(w,2408,0,2,2);if(time>0)FvSlowEnemy(enemy,time,AcMode(w,2576,0,150,150));}
    });
}
static void AcFrame()
{
    if(!g_acPrimary)return;float now=Now();
    for(size_t i=0;i<g_ac.size();)if(!AcOwns(g_ac[i].owner,g_ac[i].weapon))g_ac.erase(g_ac.begin()+i);else{AcUpdate(g_ac[i]);++i;}
    for(size_t i=0;i<g_acMissiles.size();){AcMissile& m=g_acMissiles[i];bool remove=!AcOwns(m.owner,m.weapon);
        if(!remove&&now>=m.start){
            if(!m.effect.edict){float scale=AcProp(m.weapon.priv,1680,2);m.effect=SyEffect(m.at,AcMissileModel(m.variant),(std::max)(.01f,m.until-now),scale);
                if(FvValid(m.effect)){unsigned char* v=Vars(m.effect.edict);F<V3>(v,SF_EV_SCALE)={scale,scale,scale};F<V3>(v,EV_ANGLES)={-PitchOf(m.velocity),YawOf(m.velocity),0};F<int>(v,SF_EV_RENDERMODE)=5;F<float>(v,SF_EV_RENDERAMT)=255;}}
            float remaining=(std::max)(0.0f,(std::min)(now,m.until)-m.last);
            for(int n=0;n<256&&remaining>0&&!remove;++n){float dt=(std::min)(.02f,remaining);V3 end=m.at+m.velocity*dt;TraceResult tr={};Trace(m.at,end,m.owner.edict,1,tr);
                V3 hit=Vec(tr.vecEndPos);AcMissileHit(m,m.at,hit);m.at=hit;remaining-=dt;
                if(tr.flFraction<1||tr.fStartSolid||tr.fAllSolid)remove=true;
            }
            m.last=(std::min)(now,m.until);PhMove(m.effect,m.at);
            if(FvValid(m.effect)){unsigned char* v=Vars(m.effect.edict);F<float>(v,SF_EV_FRAME)=fmodf((now-m.start)*256,256.0f);F<float>(v,SF_EV_FRAMERATE)=0;F<float>(v,SF_EV_ANIMTIME)=now;}
            if(now>=m.until)remove=true;
        }
        if(remove){FvKillFx(m.effect);g_acMissiles.erase(g_acMissiles.begin()+i);}else ++i;
    }
}
static float SafeAcBeforeDamage(void* victim,void* attacker,float damage,int bits)
{
    __try{
        if(damage<=0||damage>=10000||(bits&(1|32|64|0x1000000)))return damage;
        unsigned char* v=victim?F<unsigned char*>((unsigned char*)victim,8):nullptr;if(!v||attacker==v)return damage;
        void* e=F<void*>(v,EV_CONTAINING_ENTITY);for(auto& s:g_ac)if(s.owner.edict==e&&AcOwns(s.owner,s.weapon)&&Now()<s.immune)return 0;
    }__except(EXCEPTION_EXECUTE_HANDLER){}return damage;
}
static void AcPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_acPrimary)return;for(int v:{0,3,5})model(AcMissileModel(v));for(const char* s:{"sprites/ef_burstdischarge_laser.spr","sprites/ef_burstdischargeadv_laser.spr","sprites/ef_burstdischarge6_laser.spr"})model(s);
    sound("weapons/burstdischarge-1.wav");sound("weapons/burstdischarge-2.wav");g_ac.clear();g_acMissiles.clear();
}
static void FixArcanaFamily(DWORD delta)
{
    if(g_acPrimary)return;int installed=0;
    for(int i=0;i<6;++i)for(int j=0;j<2;++j){void** vt=(void**)(AC_TABLES[i][j]+delta);
        if(!Readable(vt,170*4)||vt[111]!=(void*)(0x10c1bac0+delta)||vt[167]!=(void*)(0x10c1b5b0+delta)||vt[168]!=(void*)(0x10c1b8f0+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,58*4,PAGE_READWRITE,&old))continue;g_acPrimary=(WeaponFn)vt[167];g_acSecondary=(WeaponFn)vt[168];g_acPost=(WeaponFn)vt[111];
        vt[111]=(void*)AcPost;vt[167]=(void*)AcPrimary;vt[168]=(void*)AcSecondary;VirtualProtect(vt+111,58*4,old,&old);++installed;
    }
    Log("Arcana I-VI: native properties, guided targeting, charge/form transitions and penetrating Buster restored on %d tables",installed);
}
static WeaponFn g_accPost=nullptr,g_accThink=nullptr;static DWORD g_accDelta=0;
static AcPlayer* AcClientState()
{
    CqcEntityFn local=*(CqcEntityFn*)(0x3a83a68+g_accDelta);unsigned char* e=local?local():nullptr;int i=e?F<int>(e,0):0;
    for(auto& s:g_ac)if(SfIndex(s.owner.edict)==i&&AcActive(s))return &s;return nullptr;
}
static void AcSync(void* w,AcPlayer& s)
{
    unsigned char* client=(unsigned char*)w,*server=(unsigned char*)s.weapon.priv;
    for(int off:{0x168,0x1c0})F<int>(client,off)=F<int>(server,off);
    // Client +21c..230 is its deferred callback queue, not server fields.
    F<int>(client,0x238)=F<int>(server,0x220);
    if(F<int>(server,0x1c0)>=2)for(int off:{0x134,0x13c,0x144})F<float>(client,off)=F<float>(server,off);
}
static bool AcClientMatches(void* w,AcPlayer& s){return F<int>((unsigned char*)w,0xe4)==F<int>((unsigned char*)s.weapon.priv,0xe4);}
static void AcClientAnimation(void* w,AcPlayer& s)
{
    if(s.playedSerial==s.animationSerial||s.animation<0)return;
    typedef void(__cdecl* Animation)(int,int,int,int,float);
    // Native animation dispatcher: force=1 allows playback outside the
    // prediction runfuncs window. Each confirmed shot restarts sequence 5.
    ((Animation)(0x2a29180+g_accDelta))(s.animation,F<int>((unsigned char*)w,0xe4),0,1,0);s.playedSerial=s.animationSerial;
}
static void AcRemoteSync(void* weapon,const WeaponNetState& net)
{
    auto w=(unsigned char*)weapon;auto d=net.data;F<int>(w,0x168)=d[0];F<int>(w,0x1c0)=d[1];F<int>(w,0x238)=d[2];
    if(d[1]>=2){float time=((float(__cdecl*)())(0x2a29330+g_accDelta))();float age=(GetTickCount()-g_weaponNetReceived)/1000.f;for(int j=0;j<3;++j)F<float>(w,0x134+j*8)=time+d[7+j]/1000.f-age;}
}
static void __fastcall AcClientPost(void* w,void* edx)
{
    AcPlayer* s=AcClientState();unsigned char* player=F<unsigned char*>((unsigned char*)w,0xd0),*v=player?F<unsigned char*>(player,8):nullptr;
    auto net=WeaponNet(NetAc,w);if(s&&!AcClientMatches(w,*s))s=nullptr;
    if((!s&&!net)||!v){g_accPost(w,edx);return;}if(s)AcSync(w,*s);else AcRemoteSync(w,*net);
    int mask=SF_IN_ATTACK2|(F<int>((unsigned char*)w,0x1c0)>=2?1:0),saved=F<int>(v,SF_EV_BUTTON)&mask;F<int>(v,SF_EV_BUTTON)&=~mask;
    __try{g_accPost(w,edx);}__finally{F<int>(v,SF_EV_BUTTON)|=saved;if(s)AcSync(w,*s);else AcRemoteSync(w,*net);}
}
static void __fastcall AcClientThink(void* w,void* edx)
{
    AcPlayer* s=AcClientState();bool matches=s&&AcClientMatches(w,*s);auto net=WeaponNet(NetAc,w);if(matches)AcSync(w,*s);else if(net)AcRemoteSync(w,*net);g_accThink(w,edx);if(matches)AcClientAnimation(w,*s);else if(net)WeaponNetAnimation(*net,net->data[6],net->data[5],(std::max)(net->data[7],net->data[9]),w);
}
// Original client tracer and impact routines select each variant's sprite
// and use its local viewmodel or remote player's muzzle attachment.
static void AcReceiveVisual(const WeaponNetState& packet)
{
    if(!g_accPost||packet.data[0]<1||packet.data[0]>32)return;
    int type=packet.id;
    if(type!=585&&type!=587&&type!=659&&type!=660)return;
    V3 at;memcpy(&at,packet.data+2,sizeof at);
    if(!std::isfinite(at.x)||!std::isfinite(at.y)||!std::isfinite(at.z))return;
    auto get=*(CqcEntityFn*)(0x3a83a68+g_accDelta);
    auto local=get?get():nullptr;
    if(!local)return;
    if(F<int>(local,0)==packet.data[0]){
        auto view=*(CqcEntityFn*)(0x3a83a6c+g_accDelta);
        if(!view||!view())return;
    }
    using NativeFx=void(__cdecl*)(int,int,float,float,float,float);
    ((NativeFx)(0x2563180+g_accDelta))(type,packet.data[0],at.x,at.y,at.z,0);
    ((NativeFx)(0x2563410+g_accDelta))(type,packet.data[1],at.x,at.y,at.z,0);
}
typedef void(__fastcall* AcHudDrawFn)(void*,void*,float);
static AcHudDrawFn g_acHudDraw=nullptr;
static void AcHudState(AcPlayer& s)
{
    int id=F<int>((unsigned char*)s.weapon.priv,0xe4);if(id<=0||id>742)return;
    unsigned char* w=*(unsigned char**)(0x3931560+g_accDelta+id*4);
    if(!w||!Readable(w,0x23c)||!AcClientMatches(w,s))return;AcSync(w,s);
    // Original CHudBurstDischargeScope uses these message-owned fields,
    // independently of predicted weapon data. Keep the native circular art.
    float duration=(std::max)(.001f,AcProp(s.weapon.priv,896,30));
    float remaining=(std::max)(0.0f,(std::min)(duration,s.until-Now()));
    *(float*)(0x3e30c58+g_accDelta)=*(float*)(0x3a83dbc+g_accDelta)-(duration-remaining);
    *(float*)(0x3e30c5c+g_accDelta)=duration;
    *(int*)(0x3e30c60+g_accDelta)=F<int>((unsigned char*)s.weapon.priv,0x220);
}
static void __fastcall AcHudDraw(void* hud,void* edx,float time)
{
    AcPlayer* s=AcClientState();if(s)AcHudState(*s);else if(auto net=WeaponNet(NetAc)){
        auto d=net->data;float duration=d[3]/1000.f;float remaining=(std::max)(0.f,d[4]/1000.f-(GetTickCount()-g_weaponNetReceived)/1000.f);
        *(float*)(0x3e30c58+g_accDelta)=*(float*)(0x3a83dbc+g_accDelta)-(duration-remaining);*(float*)(0x3e30c5c+g_accDelta)=duration;*(int*)(0x3e30c60+g_accDelta)=d[2];
    }g_acHudDraw(hud,edx,time);
}
static bool AcSelectModel(unsigned char* header,unsigned char* entity,int part,CqcStudioFn draw)
{
    if(!g_accPost||!header||!Readable(header,244)||memcmp(header,"IDST",4))return false;
    bool world=strstr((char*)header+8,"p_burstdischarge")!=nullptr;
    if(!world&&!strstr((char*)header+8,"v_burstdischarge"))return false;
    if(!entity||!Readable(entity,0x348)||part<0||part>=F<int>(header,0xcc))return false;
    int offset=F<int>(header,0xd0);if(offset<244)return false;unsigned char* bp=header+offset+part*76;
    if(!Readable(bp,76)||strcmp((char*)bp,"parts")||F<int>(bp,64)!=2)return false;
    int base=F<int>(bp,68);if(base<=0)return false;
    if(world){
        int index=F<int>(entity,0);if(index<1||index>32)return false;
        bool known=GetTickCount()-g_weaponNetBusterReceived<2500;
        bool buster=(g_weaponNetBusterPlayers&(1u<<(index-1)))!=0;
        if(!known){for(auto& s:g_ac)if(SfIndex(s.owner.edict)==index&&AcActive(s)){known=true;buster=F<int>((unsigned char*)s.weapon.priv,0x1c0)>=2;break;}}
        // The ordinary form is the default, including for new clients while
        // the all-zero world state is absent or its last refresh has expired.
        if(!known)buster=false;
        int original=F<int>(entity,0x344);
        F<int>(entity,0x344)=original-(original/base%2)*base+(buster?base:0);
        __try{draw(part);}__finally{F<int>(entity,0x344)=original;}return true;
    }
    if(base!=2)return false;
    CqcEntityFn view=*(CqcEntityFn*)(0x3a83a6c+g_accDelta);if(!view||view()!=entity)return false;
    AcPlayer* s=AcClientState();auto net=WeaponNet(NetAc);
    // Never display the Buster bodygroup from the uninitialized predicted
    // model. A confirmed transformation is required to select it.
    int original=F<int>(entity,0x344);int mode=s?F<int>((unsigned char*)s->weapon.priv,0x1c0):net?net->data[1]:0;
    F<int>(entity,0x344)=(original&~2)|(mode>=2?2:0);
    __try{draw(part);}__finally{F<int>(entity,0x344)=original;}return true;
}
static void FixArcanaClient(HMODULE client)
{
    FixConquerorStudio(); // shared draw-time selector, no second detour
    DWORD delta=(DWORD)client-0x1900000;if(g_accPost&&g_accDelta==delta)return;int installed=0;
    if(!Readable((void*)(0x2563180+delta),3)||memcmp((void*)(0x2563180+delta),"\x55\x8b\xec",3)||memcmp((void*)(0x2563410+delta),"\x55\x8b\xec",3))return;
    for(DWORD a:{0x2ff30b4UL,0x2ff2d5cUL,0x2ff3404UL,0x2ff2a0cUL,0x2ff3754UL,0x2ff26bcUL,0x2ff3aa4UL,0x2ff2350UL,0x2ff3df4UL,0x2ff1fc8UL,0x2ff4144UL,0x2ff1c40UL}){
        void** vt=(void**)(a+delta);if(!Readable(vt,148*4)||vt[111]!=(void*)(0x2000470+delta)||vt[147]!=(void*)(0x2000570+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,37*4,PAGE_READWRITE,&old))continue;g_accDelta=delta;g_accPost=(WeaponFn)vt[111];g_accThink=(WeaponFn)vt[147];vt[111]=(void*)AcClientPost;vt[147]=(void*)AcClientThink;VirtualProtect(vt+111,37*4,old,&old);++installed;
    }
    void** hud=(void**)(0x316a620+delta);if(!g_acHudDraw&&Readable(hud,12)&&hud[2]==(void*)(0x2abfff0+delta)){
        DWORD old;if(VirtualProtect(hud+2,4,PAGE_READWRITE,&old)){g_acHudDraw=(AcHudDrawFn)hud[2];hud[2]=(void*)AcHudDraw;VirtualProtect(hud+2,4,old,&old);}}
    Log("Arcana multiplayer revision 2: initial normal bodygroups and networked native beam/impact on %d tables (HUD %s)",installed,g_acHudDraw?"on":"unavailable");
}
