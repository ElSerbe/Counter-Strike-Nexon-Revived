// Ascalon I..VI (V is sfboomerang, without a suffix). Direct IDA: all six
// helpers retain deploy/properties but primary, secondary and frame are empty.
// Keep each native property object, modification getter, event and authored
// models. The video establishes impact -> pause -> return/final explosion.
static const DWORD SBO_HELPERS[6]={0x11c12228,0x11c12238,0x11c12248,0x11c12258,0x11c12218,0x11c12268};
static const DWORD SBO_TABLES[6]={0x118650a4,0x11865140,0x118651dc,0x11865278,0x11865008,0x11865314};
static const int SBO_INDICES[6]={122,123,124,125,97,126};
static bool g_sboInstalled=false;static std::string g_sboMap;static int g_sboExplosionSprite[2]={};
struct SboShot
{
    FvIdentity fx,ring,target;V3 at={0,0,0},velocity={0,0,0};
    int phase=0;float start=0,last=0,until=0,tick=0,sparkAt=0;bool struck=false,catching=false;
    std::vector<FvIdentity> returningHits;
};
struct SboPlayer
{
    FvIdentity owner,weapon;int tier=0,throws=0;float chargeAt=0,catchUntil=0,launchAt=0,immune=0;
    float primaryAt=0,secondaryAt=0,animationUntil=0;int anim=0;unsigned serial=0,played=0;
    bool parts=false;SboShot shot;
};
struct SboSwing {FvIdentity owner,weapon;float at;};
static std::vector<SboPlayer> g_sboPlayers;static std::vector<SboSwing> g_sboSwings;
static int SboTier(void* w)
{
    if(!w)return -1;int index=((int(__cdecl*)(void*))(0x110974b0+g_mpDelta))(w);
    for(int i=0;i<6;++i)if(index==SBO_INDICES[i])return i;return -1;
}
static float SboProp(void* w,int offset,float fallback)
{
    int tier=SboTier(w);if(tier<0)return fallback;
    auto prop=*(unsigned char**)(SBO_HELPERS[tier]+g_mpDelta+4),value=prop?prop+offset:nullptr;
    if(!value||!Readable(value,56)||F<DWORD>(value,28)==F<DWORD>(value,32))return fallback;
    typedef float(__fastcall* Getter)(void*,void*,void*,int);
    float v=((Getter)(0x106452d0+g_mpDelta))(prop,nullptr,value,F<int>((unsigned char*)w,0x130));
    return v==v?v:fallback;
}
static float SboMode(void* w,int offset,float p,float z,float s)
{
    return CoopMode()?SboProp(w,offset+112,s):(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?SboProp(w,offset+56,z):SboProp(w,offset,p);
}
static bool SboOwns(const SboPlayer& s)
{
    return FvValid(s.owner)&&FvValid(s.weapon)&&Alive(s.owner.edict)&&
        SboTier(s.weapon.priv)==s.tier&&TmOwner(s.weapon.priv)==s.owner.edict;
}
static bool SboActive(const SboPlayer& s)
{return SboOwns(s)&&CustomActiveItem((unsigned char*)s.owner.priv)==s.weapon.priv;}
static SboPlayer* SboState(void* w)
{
    int tier=SboTier(w);if(tier<0)return nullptr;void* owner=TmOwner(w);if(!owner||!Alive(owner))return nullptr;
    for(auto& s:g_sboPlayers)if(s.weapon.priv==w&&SboOwns(s))return &s;
    SboPlayer s;s.owner=FvId(owner);s.weapon=TmWeaponId(w);s.tier=tier;
    s.chargeAt=Now()+(std::max)(.01f,SboMode(w,392,3,.5f,.5f));
    F<int>((unsigned char*)w,0x160)=(std::max)(0,(std::min)(100,F<int>((unsigned char*)w,0x160)));
    g_sboPlayers.push_back(s);return &g_sboPlayers.back();
}
static bool SboReady(const SboPlayer& s)
{return s.tier>0&&(F<int>((unsigned char*)s.weapon.priv,0x160)>=100||s.catchUntil>Now());}
static bool SboCharged(const SboPlayer& s)
{return s.tier>0&&(F<int>((unsigned char*)s.weapon.priv,0x160)>0||s.catchUntil>Now());}
static int SboSkin(const SboPlayer& s)
{
    // VI: native ori = cyan, charge = gold. At zero, its additive
    // weapon inlay is hidden separately, leaving the physical orange base.
    if(s.tier==5&&s.anim==3&&Now()<s.animationUntil)return 0; // authored throw ribbon stays cyan
    return s.tier==5?(SboReady(s)||!SboCharged(s)?1:0):
        (F<int>((unsigned char*)s.weapon.priv,0x160)>=100||s.catchUntil>Now()?1:0);
}
static bool SboGlow(const SboPlayer& s)
{return s.tier>0&&F<int>((unsigned char*)s.weapon.priv,0x160)>=100&&!s.throws&&!s.catchUntil&&!s.launchAt&&!s.shot.phase;}
static void SboGauge(SboPlayer& s,int value)
{
    // The native HUD reads clip (+160). Tyrant's gauge helper also emits
    // Tyrant-specific events and changes unrelated state, so don't reuse it.
    F<int>((unsigned char*)s.weapon.priv,0x160)=(std::max)(0,(std::min)(100,value));
}
static void SboEvent(const SboPlayer& s,int branch,int enabled=0,float duration=0,int skin=0)
{
    if(!FvValid(s.owner)||!FvValid(s.weapon))return;
    auto event=*(PlaybackEventFn*)(MP_PLAYBACK_EVENT+g_mpDelta);
    int index=*(unsigned short*)(SBO_HELPERS[s.tier]+g_mpDelta+12);
    V3 aim=J1Aim(s.owner.edict),angles={-PitchOf(aim)/3,YawOf(aim),0},origin=Origin(s.owner.edict);
    // Parts and catch bar use local globals in the original client. Send
    // those only to their owner; slash sound/effect remains visible to all.
    if(event&&index)event(branch?18:2,s.owner.edict,index,0,(float*)&origin,(float*)&angles,duration,0,0,skin,enabled,branch);
}
static void SboParts(SboPlayer& s,bool enabled)
{if(s.parts!=enabled){SboEvent(s,2,enabled?1:0);s.parts=enabled;}}
static void SboAnimate(SboPlayer& s,int seq,float duration)
{
    s.anim=seq;++s.serial;s.animationUntil=Now()+duration;
    if(SboActive(s)&&g_sendWeaponAnim)g_sendWeaponAnim(s.weapon.priv,nullptr,seq,0);
    ImTimer(s.weapon.priv,0x144,duration);
}
static void SboTimers(SboPlayer& s,float primary,float secondary)
{
    s.primaryAt=Now()+primary;s.secondaryAt=Now()+secondary;
    ImTimer(s.weapon.priv,0x134,primary);ImTimer(s.weapon.priv,0x13c,secondary);
}
static void SboEndChain(SboPlayer& s)
{
    if(s.throws||s.catchUntil||s.launchAt||s.shot.phase)SboGauge(s,0);
    s.throws=0;s.catchUntil=0;s.launchAt=0;s.immune=0;
    FvKillFx(s.shot.fx);FvKillFx(s.shot.ring);s.shot=SboShot();SboEvent(s,1);
    s.chargeAt=Now()+(std::max)(.01f,SboMode(s.weapon.priv,392,3,.5f,.5f));
}
static void SboPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_sboInstalled)return;
    for(const char* m:{"models/v_sfboomerang.mdl","models/p_sfboomerang.mdl","models/v_sfboomerang1.mdl",
        "models/v_sfboomerang6.mdl","models/p_sfboomerang6.mdl","models/v_sfboomerang_parts.mdl",
        "models/v_sfboomerang1_parts.mdl","models/v_sfboomerang6_parts.mdl","models/ef_sfboomerang_slash.mdl",
        "models/ef_sfboomerang1_slash.mdl","models/ef_sfboomerang6_slash.mdl",
        "models/ef_sfboomerang_projectile.mdl","models/ef_sfboomerang6_projectile.mdl","sprites/ef_sfboomerang_smoke.spr",
        "sprites/ef_sfboomerang6_smoke.spr","sprites/ef_sfboomerang6_smoke2.spr","sprites/ef_sfboomerang_explosion.spr",
        "sprites/ef_sfboomerang6_explosion.spr"}){
        int index=model(m);
        if(!strcmp(m,"sprites/ef_sfboomerang_explosion.spr"))g_sboExplosionSprite[0]=index;
        if(!strcmp(m,"sprites/ef_sfboomerang6_explosion.spr"))g_sboExplosionSprite[1]=index;
    }
    for(const char* sample:{"weapons/sfboomerang_idle.wav","weapons/sfboomerang_shootA.wav","weapons/sfboomerang_shootB.wav",
        "weapons/sfboomerang_shootC.wav","weapons/sfboomerang_shootD_exp.wav",
        "weapons/sfboomerang_changeAB.wav","weapons/sfboomerang_changeBA.wav","weapons/sfboomerang_draw.wav",
        "weapons/sfboomerang_catch.wav","weapons/knife_hit1.wav","weapons/knife_hit2.wav","weapons/mastercombat_wall.wav"})sound(sample);
    g_sboMap=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME));g_sboPlayers.clear();g_sboSwings.clear();
}
static FvIdentity SboFx(SboPlayer& s,const char* model,V3 at,float life,bool additive,float scale=1)
{
    if(g_sboMap!=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME)))return {};
    size_t n=g_sfFx.size();SfFxSpawn(at,model,nullptr,life);if(n==g_sfFx.size())return {};
    auto& fx=g_sfFx.back();fx.start=Now();auto v=Vars(fx.edict);
    bool sprite=strstr(model,".spr")!=nullptr;
    F<int>(v,SF_EV_RENDERMODE)=sprite?2:additive?5:0;F<float>(v,SF_EV_RENDERAMT)=255.f;
    // Skin 1 selects charged model textures. A sprite's skin field has
    // attachment semantics, so leave world-space sprites at skin 0.
    for(int off:{0x154,0x158,0x15c})F<float>(v,off)=scale;
    F<int>(v,0x13c)=strstr(model,".mdl")?1:0;
    return FvId(fx.edict);
}
static void SboExplosionVisual(SboPlayer& s,V3 at,float scale)
{
    // Preserve the DDS alpha gradient. TransAlpha (4) clips the soft layers;
    // TransTexture (2), at full opacity, retains the white core and both
    // opening strokes without exposing RGB outside the original alpha.
    auto fx=SboFx(s,s.tier==5?"sprites/ef_sfboomerang6_explosion.spr":"sprites/ef_sfboomerang_explosion.spr",
        at,45.f/22,true,scale*(2.f/3));
    if(FvValid(fx)){auto& f=g_sfFx.back();f.fps=22;f.frames=45;F<float>(Vars(fx.edict),SF_EV_FRAMERATE)=0;
    }
    // Native Ascalon detonation sample, on an independent persistent channel.
    if(FvValid(s.owner))((EmitSoundFn)(MP_EMIT_SOUND+g_mpDelta))(s.owner.edict,0,
        "weapons/sfboomerang_shootD_exp.wav",1.0f,.8f,0,100);
}
// Player::TakeDamage sends MPToCL 77 at 0x114dc8c7/0x114d8479.
// Client case 77 (0x2810329) starts the native ishot.spr timer. No custom HUD.
static void SboNativeHit(void* owner)
{
    if(!owner||!g_MessageBegin||!g_WriteByte||!g_MessageEnd)return;
    int message=*(int*)(0x121d2988+g_mpDelta);if(message<=0)return;
    g_MessageBegin(1,message,nullptr,owner);g_WriteByte(77);g_MessageEnd();
}
static void SboDamage(void* enemy,void* owner,float damage, void* weapon)
{
    if(damage<=0||!SfEnemy(enemy,owner))return;
    float before=F<float>(Vars(enemy),EV_HEALTH);
    DhBlood(enemy,owner,damage);FvDeal(enemy,owner,damage,false,weapon);
    if(F<float>(Vars(enemy),EV_HEALTH)<before)SboNativeHit(owner);
}
static void SboArea(SboPlayer& s,V3 at,int kind)
{
    void* w=s.weapon.priv;int off=kind==2?4480:kind==1?4256:3360;
    float damage=SboMode(w,off,kind==2?50:kind?5:10,kind==2?13000:kind?2500:3500,kind==2?13600:kind?2800:3600);
    float radius=SboProp(w,kind==2?4424:kind==1?4200:3304,kind==2?5:3)*SF_METER;
    // Knockback fields are XY/Z pairs per mode, spaced by 112 bytes.
    // Treating them as mode triples applied zombie XY=1200 as vertical Z.
    int pair=(kind==2?4648:3528)+(CoopMode()?224:(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?112:0);
    float force=SboProp(w,pair,0),up=SboProp(w,pair+56,0);
    float slowTime=SboMode(w,3864,0,1.5f,0),slowSpeed=SboMode(w,4032,0,120,0);
    ForEntitiesNear(at,radius,[&](void* enemy){
        if(!SfEnemy(enemy,s.owner.edict)||Len(Center(enemy)-at)>radius||!FvSight(at,enemy,s.owner.edict))return;
        SboDamage(enemy,s.owner.edict,damage,w);
        if(kind!=1&&(force>0||up>0))SfKnock(enemy,at,force,up);
        if(kind!=2)FvSlowEnemy(enemy,slowTime,slowSpeed);
    });
}
static void SboExplosion(SboPlayer& s)
{
    V3 at=s.shot.at;SboArea(s,at,2);
    float scale=SboProp(s.weapon.priv,4984,1.5f);if(scale<=0)scale=1.5f;
    SboExplosionVisual(s,at,scale);
    SboEndChain(s);if(SboActive(s))SboAnimate(s,4,20.f/30);
}
static void SboHit(SboPlayer& s)
{
    void* w=s.weapon.priv;void* owner=s.owner.edict;V3 eye=Eye(owner),aim=J1Aim(owner);
    float range=SboProp(w,728,4.8f)*SF_METER,angle=SboProp(w,784,240);
    ((void(__fastcall*)(void*,void*,float*))(0x110a6f50+g_mpDelta))(w,nullptr,&range);
    float damage=SboMode(w,896,60,1900,7200);
    ((void(__stdcall*)(void*,float*))(0x110b0f40+g_mpDelta))(w,&damage);
    bool walls=SboProp(w,5152,0)>0,hit=false;
    ForEntitiesNear(eye,range,[&](void* enemy){
        if(!SfEnemy(enemy,owner)||!TmInSwing(eye,aim,Center(enemy),range,angle)||(walls&&!FvSight(eye,enemy,owner)))return;
        float dealt=damage;
        if(((int(__cdecl*)(void*,void*))(0x11096ee0+g_mpDelta))(PrivateOf(enemy),PrivateOf(owner)))dealt*=SboProp(w,840,3);
        SboDamage(enemy,owner,dealt,w);hit=true;
        int kbBase=CoopMode()?2296:(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?1848:1400;
        if(SboProp(w,kbBase,0)>0){auto v=Vars(enemy);int flags=F<int>(v,EV_FLAGS);
            float ratio=SboProp(w,kbBase+((flags&SF_FL_ONGROUND)?56:112),.1f);
            float force=(std::min)(500.f,dealt*ratio);SfKnock(enemy,eye,force,SboProp(w,kbBase+280,.04f)*force);}
        float stun=SboMode(w,1792,.85f,1,.85f),modifier=SboMode(w,1736,0,.5f,0);
        if(modifier>0)FvSlowEnemy(enemy,stun,(std::max)(1.f,F<float>(Vars(enemy),EV_MAXSPEED))*modifier);
        float fixedTime=SboMode(w,1064,0,0,0),fixedSpeed=SboMode(w,1232,0,0,0);
        FvSlowEnemy(enemy,fixedTime,fixedSpeed);
    });
    if(hit)SfSound(owner,"weapons/knife_hit1.wav");else{
        TraceResult tr;Trace(eye,eye+aim*range,owner,1,tr);if(tr.flFraction<1)DhWallSound(w);
    }
}
static void SboSparks(V3 at)
{
    if(!g_MessageBegin||!g_WriteByte||!g_WriteCoord||!g_WriteShort||!g_MessageEnd)return;
    float origin[3]={at.x,at.y,at.z};g_MessageBegin(4,23,origin,nullptr);
    // CSO extends TE_SPARKS with a mandatory 16-bit style after XYZ.
    // Omitting it consumes the next service opcode and disconnects the host.
    g_WriteByte(9);for(float x:origin)g_WriteCoord(x);g_WriteShort(0);g_MessageEnd();
}
static void SboLaunch(SboPlayer& s)
{
    void* w=s.weapon.priv;auto& shot=s.shot;shot=SboShot();shot.phase=1;
    shot.at=Eye(s.owner.edict);V3 aim=J1Aim(s.owner.edict);
    shot.velocity=aim*SboProp(w,2912,800);shot.start=shot.last=Now();shot.until=Now()+SboProp(w,2968,.6f);
    // Original projectile art includes the weapon, rotating rings, trails,
    // glow and particles in one authored 41-frame looping model.
    const char* model=s.tier==5?"models/ef_sfboomerang6_projectile.mdl":"models/ef_sfboomerang_projectile.mdl";
    shot.fx=SboFx(s,model,shot.at+aim*32,8,true,1.0f);
    if(FvValid(shot.fx)){
        auto v=Vars(shot.fx.edict);F<int>(v,SF_EV_SEQUENCE)=0;
        F<float>(v,SF_EV_FRAME)=0;F<float>(v,SF_EV_FRAMERATE)=1;F<int>(v,0x13c)=0;
        F<float>(v,EV_ANGLES)=-PitchOf(aim);F<float>(v,EV_ANGLES+4)=YawOf(aim);
        SfSound(shot.fx.edict,"weapons/sfboomerang_shootC.wav");
    }
    s.launchAt=0;if(s.tier==5)s.immune=Now()+8;
}
static void SboCatch(SboPlayer& s)
{
    bool catching=s.shot.catching;
    FvKillFx(s.shot.fx);FvKillFx(s.shot.ring);s.shot=SboShot();s.immune=0;
    s.catchUntil=Now()+SboProp(s.weapon.priv,3024,2);
    SboEvent(s,3,0,SboProp(s.weapon.priv,3024,2));if(!catching)SboAnimate(s,5,1);
    SboTimers(s,SboProp(s.weapon.priv,5040,.1f),SboProp(s.weapon.priv,5096,.1f));
}
static void SboStep(SboPlayer& s)
{
    auto& shot=s.shot;void* w=s.weapon.priv;float now=Now();
    float dt=(std::max)(0.f,(std::min)(.1f,now-shot.last));shot.last=now;
    if(shot.phase==3){
        V3 d=Eye(s.owner.edict)-shot.at;float distance=Len(d),step=SboProp(w,3136,1200)*dt;
        // Start the authored catch pose before the disc reaches the camera.
        // Damage/ownership still complete at the original catch radius.
        if(!shot.catching&&distance<=2.f*SF_METER){shot.catching=true;SboAnimate(s,5,1);FvKillFx(shot.fx);shot.fx={};FvKillFx(shot.ring);shot.ring={};}
        bool caught=distance<=(std::max)(SboProp(w,3248,1)*SF_METER,step);
        V3 from=shot.at,to=caught?Eye(s.owner.edict):from+d*(step/(std::max)(.001f,distance));
        float radius=SboProp(w,4200,3)*SF_METER;
        ForEntitiesNear((from+to)*.5f,Len(to-from)*.5f+radius,[&](void* enemy){
            if(!SfEnemy(enemy,s.owner.edict)||HgDistance(Center(enemy),from,to)>radius||!FvSight(from,enemy,s.owner.edict))return;
            for(auto& id:shot.returningHits)if(FvValid(id)&&id.edict==enemy)return;
            shot.returningHits.push_back(FvId(enemy));SboDamage(enemy,s.owner.edict,SboMode(w,4256,5,2500,2800),w);
            FvSlowEnemy(enemy,SboMode(w,3864,0,1.5f,0),SboMode(w,4032,0,120,0));
        });
        shot.velocity=d*(SboProp(w,3136,1200)/(std::max)(.001f,distance));shot.at=to;
        if(caught){SboCatch(s);return;}
    }else if(shot.phase==1){
        V3 from=shot.at,to=from+shot.velocity*(std::min)(dt,(std::max)(0.f,shot.until-(now-dt)));
        TraceResult tr;Trace(from,to,s.owner.edict,1,tr);
        bool wall=tr.flFraction<1||tr.fStartSolid||tr.fAllSolid;
        if(wall)to=Vec(tr.vecEndPos);void* target=nullptr;float nearest=1e9f;
        ForEntitiesNear((from+to)*.5f,Len(to-from)*.5f+48,[&](void* enemy){
            if(!SfEnemy(enemy,s.owner.edict)||HgDistance(Center(enemy),from,to)>32||!FvSight(from,enemy,s.owner.edict))return;
            float distance=Len(Center(enemy)-from);if(distance<nearest){nearest=distance;target=enemy;}
        });
        if(target){V3 travel=to-from,d=Center(target)-from;float square=travel.x*travel.x+travel.y*travel.y+travel.z*travel.z;
            float t=square>.001f?(d.x*travel.x+d.y*travel.y+d.z*travel.z)/square:0;
            to=from+travel*(std::max)(0.f,(std::min)(1.f,t));shot.target=FvId(target);}
        shot.at=to;
        if(target||wall||now>=shot.until){
            shot.phase=2;
            if(SboProp(w,5208,0)>0){SboExplosion(s);return;}
            // VI's extra direct-contact damage belongs to its final throw.
            // The earlier V/II footage confirms one outbound area hit only.
            if(s.tier==5&&s.throws>=(int)SboProp(w,3080,3)&&target){
                SboDamage(target,s.owner.edict,SboMode(w,5264,20,0,0),w);shot.tick=now+.1f;
                // The VI reference shows the final impact/tick/explosion
                // compressed into about .2s, versus V's half-second pause.
                shot.until=(std::min)(shot.until,now+.2f);
            }else SboArea(s,shot.at,0);
            shot.struck=true;
        }
    }
    if(shot.phase==2&&s.tier==5&&s.throws>=(int)SboProp(w,3080,3)&&FvValid(shot.target)&&now>=shot.tick&&now<shot.until){
        SboDamage(shot.target.edict,s.owner.edict,SboMode(w,5432,2,0,0),w);shot.tick=now+.1f;
    }
    if(shot.phase==2&&now>=shot.until){
        if(s.throws>=(int)SboProp(w,3080,3)){SboExplosion(s);return;}
        shot.phase=3;shot.returningHits.clear();
    }
    if(now-shot.start>7){SboEndChain(s);return;}
    V3 visualAt=shot.at;
    if(shot.phase==1&&now-shot.start<.06f){V3 d=shot.velocity;float n=Len(d);if(n>.001f)visualAt=visualAt+d*(32.f/n);}
    PhMove(shot.fx,visualAt);PhMove(shot.ring,visualAt);
    if(FvValid(shot.fx)){
        auto v=Vars(shot.fx.edict);
        // Native looping sequence owns the ring/particle motion; rotate
        // only with the flight direction, never spin the whole effect.
        F<float>(v,SF_EV_FRAME)=fmodf((now-shot.start)*30*256/40,256);
        F<float>(v,SF_EV_ANIMTIME)=now;
        F<float>(v,EV_ANGLES)=-PitchOf(shot.velocity);
        F<float>(v,EV_ANGLES+4)=YawOf(shot.velocity);
    }
}
static int __fastcall SboDeploy(void* self,void* edx,void* w)
{
    int result=((int(__fastcall*)(void*,void*,void*))(0x10da8340+g_mpDelta))(self,edx,w);
    auto s=SboState(w);if(s){SboParts(*s,SboGlow(*s));SboAnimate(*s,6,1.03f);SboTimers(*s,SboProp(w,112,.3f),SboProp(w,168,.3f));}
    return result;
}
static int __fastcall SboHolster(void*,void*,void* w)
{
    auto s=SboState(w);if(s){SboParts(*s,false);if(s->throws||s->launchAt||s->shot.phase)SboEndChain(*s);
        s->anim=-1;s->played=s->serial;}
    g_sboSwings.erase(std::remove_if(g_sboSwings.begin(),g_sboSwings.end(),[&](const SboSwing& a){return a.weapon.priv==w;}),g_sboSwings.end());return 1;
}
static void __fastcall SboPrimary(void*,void*,void* w)
{
    auto s=SboState(w);if(!s||!SboActive(*s)||Now()<s->primaryAt||s->launchAt||s->shot.phase)return;
    float wait=SboProp(w,560,.65f);SboAnimate(*s,1,31.f/30);SboEvent(*s,0,0,0,SboSkin(*s));
    SboTimers(*s,wait,SboProp(w,616,.5f));g_sboSwings.push_back({s->owner,s->weapon,Now()+SboProp(w,672,.2f)});
}
static void __fastcall SboSecondary(void*,void*,void* w)
{
    auto s=SboState(w);if(!s||!SboActive(*s)||Now()<s->secondaryAt||!SboReady(*s)||s->shot.phase||s->launchAt)return;
    if(!s->catchUntil)s->throws=0;
    ++s->throws;s->catchUntil=0;SboParts(*s,false);SboEvent(*s,1);
    SboAnimate(*s,3,20.f/30);SboTimers(*s,SboProp(w,2744,.5f),SboProp(w,2800,.5f));
    s->launchAt=Now()+(std::max)(.001f,SboProp(w,2856,.1f));
    if(s->tier==5)s->immune=Now()+8; // includes the accepted skill's wind-up
    SboEvent(*s,0,0,0,1); // native B audio; local ribbon colour is selected independently
}
// Zombie Z can leave the native max-speed calculation at zero for this knife
// family. Recover its authored speed only during an active human round, and
// respect the native freeze flag and timed movement restrictions.
static void SboRecoverZombieZSpeed(SboPlayer& s)
{
    if (GameMode() != 45 || !SboActive(s)) return;
    auto p = (unsigned char*)s.owner.priv;
    auto v = Vars(s.owner.edict);
    if (!Readable(p + 0x2e08,4) || !Readable(v + EV_MAXSPEED,4) ||
        p[0x2166] || p[0xe21] || F<int>(v,EV_FLAGS) & FL_FROZEN ||
        F<float>(v,EV_MAXSPEED) > 1.f) return;
    auto match = *(unsigned char**)(0x121d3ec4 + g_mpDelta);
    if (!match || !Readable(match+4,4) || F<int>(match,4)) return;
    if (F<float>(p,0x2df8) > Now() && F<short>(p,0x2dfc) <= 1) return;
    for (const FvSlow& slow : g_fvSlows)
        if (FvValid(slow.target) && slow.target.edict == s.owner.edict &&
            Now() < slow.until && slow.speed <= 1.f) return;
    float speed = SboProp(s.weapon.priv,56,s.tier < 3 ? 250.f : 260.f);
    if (!std::isfinite(speed) || speed <= 1.f) speed = s.tier < 3 ? 250.f : 260.f;
    F<float>(p,0x2e08) = speed;
    F<float>(v,EV_MAXSPEED) = speed;
    static int told = 0;
    if (told++ < 12) Log("Ascalon: recovered Zombie Z movement speed %.1f (tier %d)",speed,s.tier+1);
}

static void SboUpdate(SboPlayer& s)
{
    void* w=s.weapon.priv;float now=Now();
    if(!SboActive(s)){SboParts(s,false);if(s.throws||s.shot.phase||s.launchAt)SboEndChain(s);return;}
    SboRecoverZombieZSpeed(s);
    SboParts(s,SboGlow(s));
    if(s.catchUntil&&now>=s.catchUntil)SboEndChain(s);
    if(!s.shot.phase&&!s.launchAt&&!s.catchUntil&&now>=s.chargeAt){
        float interval=SboMode(w,392,3,.5f,.5f),amount=SboMode(w,224,0,7,8);
        if(interval>0&&amount>0&&s.tier>0){int n=1+(int)((now-s.chargeAt)/interval);
            SboGauge(s,(std::min)(100,F<int>((unsigned char*)w,0x160)+(int)(n*amount)));s.chargeAt+=n*interval;}
        else{s.chargeAt=now+.5f;if(s.tier==0)SboGauge(s,0);}
    }
    if(s.launchAt&&now>=s.launchAt)SboLaunch(s);
    if(s.shot.phase)SboStep(s);
    if(!s.shot.phase&&!s.launchAt&&now>=s.animationUntil&&s.anim>0){
        int end=s.anim==1?2:s.anim==3?4:0;SboAnimate(s,end,end?20.f/30:4);
    }
}
static void __fastcall SboPost(void*,void*,void* w){auto s=SboState(w);if(s)SboUpdate(*s);}
static void __fastcall SboIdle(void*,void*,void* w)
{
    auto s=SboState(w);if(!s)return;SboUpdate(*s);
    if(s->anim==0&&Now()>=s->animationUntil&&!s->shot.phase&&!s->launchAt)SboAnimate(*s,0,4);
}
static void SboFrame()
{
    for(auto& s:g_sboPlayers){if(!SboOwns(s)){FvKillFx(s.shot.fx);FvKillFx(s.shot.ring);continue;}SboUpdate(s);}
    g_sboPlayers.erase(std::remove_if(g_sboPlayers.begin(),g_sboPlayers.end(),[](const SboPlayer& s){return !SboOwns(s);}),g_sboPlayers.end());
    for(size_t i=0;i<g_sboSwings.size();){auto a=g_sboSwings[i];
        if(!FvValid(a.owner)||!FvValid(a.weapon)||!Alive(a.owner.edict)||CustomActiveItem((unsigned char*)a.owner.priv)!=a.weapon.priv){g_sboSwings.erase(g_sboSwings.begin()+i);continue;}
        if(Now()<a.at){++i;continue;}g_sboSwings.erase(g_sboSwings.begin()+i);auto s=SboState(a.weapon.priv);if(s&&SboActive(*s))SboHit(*s);
    }
}
static float SboOnDamage(void* victimPriv,float damage)
{
    for(auto& s:g_sboPlayers)if(s.tier==5&&s.owner.priv==victimPriv&&SboActive(s)&&(s.launchAt||s.shot.phase)&&Now()<s.immune)return 0;
    return damage;
}
static float SafeSboBeforeDamage(void* victimPriv,float damage)
{
    __try{return SboOnDamage(victimPriv,damage);}
    __except(EXCEPTION_EXECUTE_HANDLER){return damage;}
}
static void FixAscalon(DWORD delta)
{
    if(g_sboInstalled)return;int count=0;
    for(int i=0;i<6;++i){auto obj=(DWORD*)(SBO_HELPERS[i]+delta);auto vt=(void**)(SBO_TABLES[i]+delta);
        if(!Readable(obj,16)||*obj!=SBO_TABLES[i]+delta||!Readable(vt,40*4)||vt[2]!=(void*)(0x10da8340+delta)||
            vt[7]!=(void*)(0x10657840+delta)||vt[8]!=(void*)(0x10657840+delta))continue;
        DWORD old;if(!VirtualProtect(vt+2,19*4,PAGE_READWRITE,&old))continue;
        vt[2]=(void*)SboDeploy;vt[4]=(void*)SboHolster;vt[6]=(void*)SboIdle;vt[7]=(void*)SboPrimary;vt[8]=(void*)SboSecondary;vt[20]=(void*)SboPost;
        VirtualProtect(vt+2,19*4,old,&old);++count;
    }
    // The I-III parts filename is also absent; the base authored parts are
    // the same fallback already used for their missing main viewmodel.
    g_modelAliases["sfboomerang1_parts"]="sfboomerang_parts";
    g_sboInstalled=count>0;Log("Ascalon I-VI: native tier melee, charge, throw/catch/rethrow and final explosion restored on %d helpers",count);
}
static DWORD g_sbocDelta=0;static TmHelperFn g_sbocPost=nullptr,g_sbocParts=nullptr;
static SboPlayer* SboLocal(void* w)
{
    auto local=*(CqcEntityFn*)(0x3a83a68+g_sbocDelta);auto entity=local?local():nullptr;int index=entity?F<int>(entity,0):0;
    if(index<1||index>32)return nullptr;
    for(auto& s:g_sboPlayers)if(SboActive(s)&&SfIndex(s.owner.edict)==index&&(!w||F<int>((unsigned char*)w,0xe4)==F<int>((unsigned char*)s.weapon.priv,0xe4)))return &s;
    return nullptr;
}
// The native HUD also gates ishot by mode/weapon eligibility at 0x2a1c074.
// Permit Ascalon at that exact HUD call only; every other query retains the
// native predicate, including gameplay/balance queries on the same interface.
using SboHitEligibleFn=int(__fastcall*)(void*,void*,int,int);
static SboHitEligibleFn g_sboHitEligible=nullptr;
static int __fastcall SboHitEligible(void* self,void* edx,int weapon,int flags)
{
    if((DWORD)_ReturnAddress()==0x2a1c076+g_sbocDelta&&SboLocal(nullptr))return 1;
    return g_sboHitEligible?g_sboHitEligible(self,edx,weapon,flags):0;
}
static void SboInstallHitEligibility()
{
    if(g_sboHitEligible)return;
    auto site=(unsigned char*)(0x2a1c074+g_sbocDelta);
    auto get=*(void*(__cdecl**)())(0x3a83c00+g_sbocDelta);
    if(!get||!Readable(site,2)||site[0]!=0xff||site[1]!=0xd6)return;
    void* object=get();if(!object||!Readable(object,4))return;
    auto vt=*(void***)object;if(!Readable(vt,988)||!vt[246])return;
    DWORD old;if(!VirtualProtect(vt+246,4,PAGE_READWRITE,&old))return;
    g_sboHitEligible=(SboHitEligibleFn)vt[246];vt[246]=(void*)SboHitEligible;
    VirtualProtect(vt+246,4,old,&old);
}
static void SboSelectSkin(unsigned char* header,unsigned char* entity)
{
    if(!g_sbocPost||!header||!entity||!Readable(header,244)||memcmp(header,"IDST",4)||
        !strstr((const char*)header+8,"v_sfboomerang")||F<int>(header,0xc4)<2)return;
    auto view=*(CqcEntityFn*)(0x3a83a6c+g_sbocDelta);
    if(!view||view()!=entity||!Readable(entity,0x348))return;
    auto s=SboLocal(nullptr);if(s)F<unsigned short>(entity,0x310)=(unsigned short)SboSkin(*s);else if(auto net=WeaponNet(NetSbo))F<unsigned short>(entity,0x310)=(unsigned short)net->data[1];
}
static bool SboSelectModel(unsigned char* header,unsigned char* entity,int part,CqcStudioFn setup)
{
    if(!g_sbocPost||!header||!entity||!Readable(header,244)||memcmp(header,"IDST",4)||
        !strstr((const char*)header+8,"v_sfboomerang"))return false;
    auto view=*(CqcEntityFn*)(0x3a83a6c+g_sbocDelta);
    if(!view||view()!=entity)return false;auto s=SboLocal(nullptr);auto net=WeaponNet(NetSbo);if(!s&&!net)return false;
    F<unsigned short>(entity,0x310)=(unsigned short)(s?SboSkin(*s):net->data[1]);setup(part);
    // The accelerated renderer indexes GPU meshes by (selected - header).
    // A nonempty copied model outside that header corrupts the cache index.
    // Keep every visible model at its original address. A fully empty model
    // has zero vertices and returns before the accelerated cache lookup.
    int tier=s?s->tier:net->data[5],anim=s?s->anim:net->data[6];bool charged=s?SboCharged(*s):net->data[3]!=0,glow=s?SboGlow(*s):net->data[4]!=0;
    bool zeroOverlay=tier==5&&part==3&&!charged&&anim!=1&&anim!=2;
    bool idleFlame=tier==5&&part==4&&F<int>(header,0xcc)==6&&!glow;
    if(zeroOverlay||idleFlame){
        static unsigned char emptyModel[112]={};
        *(unsigned char**)(0x3d9d680+g_cqcStudioDelta)=emptyModel;
    }
    return true;
}
static void __fastcall SboClientParts(void* self,void* edx,void* parts)
{
    auto s=SboLocal(nullptr);auto view=*(CqcEntityFn*)(0x3a83a6c+g_sbocDelta);auto entity=view?view():nullptr;
    auto net=WeaponNet(NetSbo);if((!s&&!net)||!entity||!Readable(entity,0x348)){g_sbocParts(self,edx,parts);return;}
    auto weaponRef=Readable(self,16)?F<unsigned char**>((unsigned char*)self,8):nullptr;
    auto predicted=weaponRef&&Readable(weaponRef,4)?*weaponRef:nullptr;
    if(predicted&&Readable(predicted,0x164))F<int>(predicted,0x160)=s?(SboReady(*s)?100:F<int>((unsigned char*)s->weapon.priv,0x160)):net->data[0];
    // The native parts state machine uses skin as its on/off input too.
    // Give that machine the full-charge state, then restore the weapon's
    // separate flame emission: cyan at partial charge, gold while ready.
    F<unsigned short>(entity,0x310)=(s?SboReady(*s):net->data[2]!=0)?1:0;
    __try{g_sbocParts(self,edx,parts);}
    __finally{F<unsigned short>(entity,0x310)=(unsigned short)(s?SboSkin(*s):net->data[1]);}
}
static void __fastcall SboClientPost(void* self,void* edx,void* w)
{
    SboInstallHitEligibility();
    auto s=SboLocal(w);if(s)F<int>((unsigned char*)w,0x160)=SboReady(*s)?100:F<int>((unsigned char*)s->weapon.priv,0x160);
    auto view=*(CqcEntityFn*)(0x3a83a6c+g_sbocDelta);auto entity=view?view():nullptr;
    // Prediction can restore skin 0 before every update. The native parts
    // callback reads that skin alongside the gauge: setting it only AFTER
    // the callback alternates changeAB/changeBA forever at full charge.
    if(s&&entity&&Readable(entity,0x348))F<unsigned short>(entity,0x310)=(unsigned short)SboSkin(*s);
    auto net=WeaponNet(NetSbo,w);if(!s&&net){F<int>((unsigned char*)w,0x160)=net->data[0];if(entity&&Readable(entity,0x348))F<unsigned short>(entity,0x310)=(unsigned short)net->data[1];}
    g_sbocPost(self,edx,w);if(!s){if(net){
        F<int>((unsigned char*)w,0x160)=net->data[0];WeaponNetAnimation(*net,net->data[7],net->data[6],net->data[8],w);entity=view?view():nullptr;if(entity&&Readable(entity,0x348))F<unsigned short>(entity,0x310)=(unsigned short)net->data[1];
    }return;}
    entity=view?view():nullptr;
    if(entity&&Readable(entity,0x348))F<unsigned short>(entity,0x310)=(unsigned short)SboSkin(*s);
    if(s->serial!=s->played){s->played=s->serial;if(s->anim>=0&&Now()<s->animationUntil)
        ((void(__cdecl*)(int,int,int,int,float))(0x2a29180+g_sbocDelta))(s->anim,F<int>((unsigned char*)w,0xe4),0,1,0);}
    // The animation dispatcher can replace the predicted current state.
    // Reapply the selected colour after that final write, before rendering.
    entity=view?view():nullptr;if(entity&&Readable(entity,0x348))F<unsigned short>(entity,0x310)=(unsigned short)SboSkin(*s);
}
static void FixAscalonClient(HMODULE client)
{
    DWORD delta=(DWORD)client-0x1900000;if(g_sbocPost&&g_sbocDelta==delta)return;int count=0;
    auto parts=(unsigned char*)(0x213cdf0+delta);const unsigned char expected[]={0x55,0x8b,0xec,0x53,0x56};
    if(!g_sbocParts){
        if(!Readable(parts,5)||memcmp(parts,expected,5)){Log("Ascalon: unexpected native parts callback; client repair skipped");return;}
        g_sbocDelta=delta;g_sbocParts=(TmHelperFn)DetourCdecl(parts,5,(void*)SboClientParts);
        if(!g_sbocParts)return;
    }
    FixConquerorStudio();
    for(DWORD a:{0x3012eccUL,0x3012f70UL,0x3013014UL,0x30130b8UL,0x3012e28UL,0x301315cUL}){
        auto vt=(void**)(a+delta);if(!Readable(vt,40*4)||vt[20]!=(void*)(0x212f870+delta)||vt[7]!=(void*)(0x212f3c0+delta))continue;
        DWORD old;if(!VirtualProtect(vt+20,4,PAGE_READWRITE,&old))continue;g_sbocDelta=delta;g_sbocPost=(TmHelperFn)vt[20];
        vt[20]=(void*)SboClientPost;VirtualProtect(vt+20,4,old,&old);++count;
    }
    Log("Ascalon I-VI revision 9: separate flame bodypart, final animation colour and native sprite playback on %d client helpers",count);
}
