// Star Forge, knife 92: native helper keeps stage-aware swing animation and
// knockback properties, but omits all damage and the server forging cycle.
static const DWORD FG_HELPER=0x11c0b4b8,FG_VTABLE=0x11860c94;
static bool g_fgInstalled=false;static void* g_fgTable[37];
static std::string g_fgMap;
struct FgState {FvIdentity owner,weapon;bool hammer=false;float end=0;int stage=0;unsigned resultSerial=0,playedResult=0;bool success=false;float resultAt=0;unsigned animationSerial=0,playedAnimation=0;int animation=-1;float animationUntil=0;};
struct FgAction {FvIdentity owner,weapon;int kind,stage;float at;};
struct FgGroundFx {FvIdentity owner,effect;float until;};
static std::vector<FgGroundFx> g_fgGrounds;
static std::vector<FgState> g_fgStates;static std::vector<FgAction> g_fgActions;
static float FgProp(int off,float fallback)
{
    auto p=*(unsigned char**)(FG_HELPER+g_mpDelta+4);auto v=p?p+off:nullptr;
    if(!v||!Readable(v,36)||F<DWORD>(v,28)==F<DWORD>(v,32))return fallback;
    return ((SfPropGetFn)(SF_PROP_GET+g_mpDelta))(v,nullptr,0);
}
static float FgMode(int p,int z,int s,float pv,float zv,float sv)
{
    return CoopMode()?FgProp(s,sv):(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?FgProp(z,zv):FgProp(p,pv);
}
static int FgStage(void* w)
{
    for(auto& s:g_fgStates)if(FvValid(s.weapon)&&s.weapon.priv==w&&FvValid(s.owner))return s.stage;
    return (std::max)(0,(std::min)(3,F<int>((unsigned char*)w,0x1c0)));
}
static void FgSetStage(void* w,int stage)
{
    stage=(std::max)(0,(std::min)(3,stage));
    for(auto& s:g_fgStates)if(FvValid(s.weapon)&&s.weapon.priv==w)s.stage=stage;
    F<int>((unsigned char*)w,0x1c0)=stage;
}
static bool FgActive(const FgAction& a)
{
    return FvValid(a.owner)&&FvValid(a.weapon)&&Alive(a.owner.edict)&&
        CustomActiveItem((unsigned char*)a.owner.priv)==a.weapon.priv&&
        ((int(__cdecl*)(void*))(0x110974b0+g_mpDelta))(a.weapon.priv)==92;
}
static FgState* FgStateFor(void* w)
{
    void* owner=TmOwner(w);if(!owner||!Alive(owner))return nullptr;
    for(auto& s:g_fgStates)if(FvValid(s.weapon)&&s.weapon.priv==w&&FvValid(s.owner)&&s.owner.edict==owner)return &s;
    FgState s;s.owner=FvId(owner);s.weapon=TmWeaponId(w);s.stage=(std::max)(0,(std::min)(3,F<int>((unsigned char*)w,0x1c0)));
    g_fgStates.push_back(s);return &g_fgStates.back();
}
static void FgCancel(void* w)
{
    g_fgActions.erase(std::remove_if(g_fgActions.begin(),g_fgActions.end(),[&](const FgAction& a){return a.weapon.priv==w;}),g_fgActions.end());
}
static void FgTimers(void* w,float delay){for(int off:{0x134,0x13c,0x144})ImTimer(w,off,delay);}
static void FgRecordAnimation(void* w,int seq)
{
    auto state=FgStateFor(w);if(!state)return;
    state->animation=seq;++state->animationSerial;
    state->animationUntil=Now()+(seq==6?50.f/30/FgProp(11032,1.3f):31.f/30);
}
static void FgAnimate(void* w,int seq){FgRecordAnimation(w,seq);if(g_sendWeaponAnim)g_sendWeaponAnim(w,nullptr,seq,0);}
static void FgPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_fgInstalled)return;
    for(const char* m:{"models/v_forgesword.mdl","models/p_forgesword.mdl","models/v_forgesword_wave.mdl","models/ef_forgesword_skill_1view.mdl","models/ef_forgesword_skill_3view.mdl"})model(m);
    for(const char* s:{"weapons/forgesword_draw.wav","weapons/forgesword_slash.wav","weapons/forgesword_stab.wav","weapons/forgesword_stab_draw.wav","weapons/forgesword_stab_skill.wav","weapons/forgesword_fx_wave.wav","weapons/forgesword_success.wav","weapons/forgesword_fail.wav","weapons/forgesword_shoot.wav","weapons/forgesword_idle.wav","weapons/knife_hit1.wav","weapons/knife_hit2.wav","weapons/mastercombat_wall.wav"})sound(s);
    g_fgMap=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME));g_fgActions.clear();g_fgStates.clear();g_fgGrounds.clear();
}
static void __fastcall FgPrimary(void* self,void*,void* w)
{
    auto s=FgStateFor(w);if(!s)return;int stage=FgStage(w);s->hammer=false;
    FgCancel(w);FgSetStage(w,stage);((TmHelperFn)(0x10d62ca0+g_mpDelta))(self,nullptr,w);
    FgRecordAnimation(w,stage==0?2:stage==1?3:4);
    int base=224+stage*2016;
    g_fgActions.push_back({s->owner,s->weapon,0,stage,Now()+FgProp(base+112,stage?.1f:.35f)});
    g_fgActions.push_back({s->owner,s->weapon,5,stage,Now()+31.f/30});
    if(stage>=2)g_fgActions.push_back({s->owner,s->weapon,3,stage,Now()+13.f/30});
    // Keep the stage through the animation's authored I417 wave event.
    if(stage)g_fgActions.push_back({s->owner,s->weapon,4,stage,Now()+.5f});
}
static void __fastcall FgSecondary(void*,void*,void* w)
{
    auto s=FgStateFor(w);if(!s)return;
    if(s->hammer&&Now()<s->end)return;
    // A tap performs the complete hammer cycle. Holding repeats the same
    // cycle after its cooldown; there is no separate draw-only first press.
    s->hammer=true;FgCancel(w);
    FgAnimate(w,6);float delay=FgProp(11088,.3f),strike=FgProp(11480,1.3f);
    s->end=Now()+strike+delay;FgTimers(w,strike+delay);
    g_fgActions.push_back({s->owner,s->weapon,1,FgStage(w),Now()+FgProp(11256,.67f)});
    g_fgActions.push_back({s->owner,s->weapon,2,FgStage(w),Now()+strike});
}
static void __fastcall FgIdle(void* self,void*,void* w)
{
    auto s=FgStateFor(w);
    if(s&&s->hammer)
    {
        // Finish both strikes even when RMB has already been released.
        if(Now()<s->end)return;
        s->hammer=false;FgAnimate(w,1);FgTimers(w,31.f/30);return;
    }
    ((TmHelperFn)(0x10d62c00+g_mpDelta))(self,nullptr,w);
}
static int __fastcall FgHolster(void* self,void*,void* w)
{
    FgCancel(w);for(auto& s:g_fgStates)if(s.weapon.priv==w){s.hammer=false;s.animation=-1;s.playedAnimation=s.animationSerial;}
    return ((int(__fastcall*)(void*,void*,void*))(0x10d62b90+g_mpDelta))(self,nullptr,w);
}
// Animated vertex inspection gives min Z -6.089, not the rounded -6
// sequence bound. Keep extra clearance for interpolation and terrain edges.
static bool FgPlaceGround(void* owner,void* effect)
{
    V3 from=Origin(owner),at=from;TraceResult floor={};
    Trace(from,from-V3{0,0,128},owner,1,floor);
    if(floor.fStartSolid||floor.fAllSolid)return false;
    float scale=FgProp(8288,6);
    at.z=(floor.flFraction<1?floor.vecEndPos[2]:F<V3>(Vars(owner),EV_ABSMIN).z)+6.1f*scale+4;
    auto v=Vars(effect);PhMove(FvId(effect),at);
    // A ground effect follows view yaw; pitch would rotate it into the floor.
    F<V3>(v,EV_ANGLES)={0,F<float>(Vars(owner),EV_VANGLE+4),0};
    for(int off:{0x154,0x158,0x15c})F<float>(v,off)=scale;
    return true;
}
static void FgGroundEffect(const FgAction& a)
{
    if(g_fgMap!=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME)))return;
    size_t count=g_sfFx.size();SfFxSpawn(Origin(a.owner.edict),"models/ef_forgesword_skill_1view.mdl",nullptr,20.f/30);
    if(g_sfFx.size()==count)return;
    auto edict=g_sfFx.back().edict;auto effect=FvId(edict);
    if(!FgPlaceGround(a.owner.edict,edict)){FvKillFx(effect);return;}
    auto v=Vars(edict);F<int>(v,SF_EV_RENDERMODE)=5;F<float>(v,SF_EV_RENDERAMT)=255;
    g_fgGrounds.push_back({a.owner,effect,Now()+20.f/30});
    SfSound(a.owner.edict,"weapons/forgesword_shoot.wav");
}
static V3 FgHitPoint(void* enemy,V3 eye,V3 aim,float range)
{
    auto v=Vars(enemy);V3 lo=F<V3>(v,EV_ABSMIN),hi=F<V3>(v,EV_ABSMAX),center=Center(enemy);
    if(hi.x<=lo.x||hi.y<=lo.y||hi.z<=lo.z)return center;
    V3 d=center-eye;float along=(std::max)(0.f,(std::min)(range,d.x*aim.x+d.y*aim.y+d.z*aim.z));
    V3 point=eye+aim*along;
    point.x=(std::max)(lo.x,(std::min)(hi.x,point.x));
    point.y=(std::max)(lo.y,(std::min)(hi.y,point.y));
    point.z=(std::max)(lo.z,(std::min)(hi.z,point.z));return point;
}
static void FgHit(const FgAction& a)
{
    auto owner=a.owner.edict;V3 eye=Eye(owner),aim=J1Aim(owner);
    bool hammer=a.kind==1||a.kind==2,wave=a.kind==3;
    int base=224+a.stage*2016;
    int sp=8344+a.stage*616;
    float range=hammer?FgProp(11144,5)*SF_METER:FgProp(wave?sp:base,wave?500:a.stage?430:184);
    float angle=hammer?360:FgProp(wave?sp+56:base+56,a.stage?40:200);
    static const float normal[]={40,50,60,70},zombie[]={1200,4165,8925,21420},scenario[]={8160,12300,20500,41000};
    int hitCount=0;int h=a.kind==2?11536:11312;
    float damage=hammer?FgMode(h,h+56,h+112,10,a.kind==2?1195:950,a.kind==2?5720:4890)
        :wave?FgMode(sp+112,sp+168,sp+224,a.stage==3?20:10,a.stage==3?8330:4125,a.stage==3?8200:4100)
        :FgMode(base+168,base+224,base+280,normal[a.stage],zombie[a.stage],scenario[a.stage]);
    ForEntitiesNear(hammer?Origin(owner):eye,range+(hammer?0:64),[&](void* enemy){
        if(!SfDamageTarget(enemy,owner)||(!hammer&&!TmInSwing(eye,aim,FgHitPoint(enemy,eye,aim,range),range,angle))||!FvSight(eye,enemy,owner))return;
        float dealt=damage;
        if(!hammer&&!wave&&SfActor(enemy))
        {
            V3 d=Center(enemy)-eye;float n=Len(d);auto v=Vars(enemy);float yaw=F<float>(v,(F<int>(v,EV_FLAGS)&FL_CLIENT)?EV_VANGLE+4:EV_ANGLES+4)/RAD;
            float back=FgProp(base+336,a.stage?0:3);
            if(back>0&&n>.001f&&(d.x*cosf(yaw)+d.y*sinf(yaw))/n>.8f)dealt*=back;
        }
        DhBlood(enemy,owner,dealt);FvDeal(enemy,owner,dealt,false,a.weapon.priv);++hitCount;
        if(Alive(enemy))
        {
            if(hammer){int t=a.kind==2?12712:12376;FvSlowEnemy(enemy,FgMode(t,t+112,t+224,0,1,1),FgMode(t+56,t+168,t+280,0,150,150));}
            else if(wave)FvSlowEnemy(enemy,FgMode(sp+280,sp+392,sp+504,0,2,2),FgMode(sp+336,sp+448,sp+560,0,a.stage==3?120:130,a.stage==3?120:130));
            if(!hammer&&FvZombieMode())
                SfKnock(enemy,Origin(owner),FgProp(2016,750)*(a.stage?1.f:.2f),a.stage?FgProp(2072,200):0);
        }
    });
    if(a.kind==0&&a.stage>0)FgGroundEffect(a);
    // Knife 92 has zero flesh samples in its native table. Use the stock
    // knife impacts instead of calling the native random selector with -1.
    if(hitCount&&!wave)SfSound(owner,(a.stage&1)?"weapons/knife_hit2.wav":"weapons/knife_hit1.wav");
    else if(a.kind==0)DhWallHit(owner,a.weapon.priv,eye,aim,range);
    static int reports=0;if(a.kind==0&&reports++<32)
        Log("Star Forge attack: stage %d, range %.1f, angle %.1f, damage %.1f, targets %d",a.stage,range,angle,damage,hitCount);
}
static void FgFrame()
{
    for(size_t i=0;i<g_fgActions.size();)
    {
        auto a=g_fgActions[i];if(!FgActive(a)){g_fgActions.erase(g_fgActions.begin()+i);continue;}
        if(Now()<a.at){++i;continue;}g_fgActions.erase(g_fgActions.begin()+i);
        if(a.kind==4){FgSetStage(a.weapon.priv,0);continue;}
        if(a.kind==5){FgAnimate(a.weapon.priv,1);ImTimer(a.weapon.priv,0x144,31.f/30);continue;}
        FgHit(a);
        if(a.kind==2&&FgStage(a.weapon.priv)<3)
        {
            int stage=FgStage(a.weapon.priv);static const float chance[]={.8f,.5f,.25f,0};
            bool success=(*(float(__cdecl**)(float,float))(0x121d3bd8+g_mpDelta))(0,1)<FgProp(10808+stage*56,chance[stage]);
            if(success)FgSetStage(a.weapon.priv,stage+1);
            if(auto s=FgStateFor(a.weapon.priv)){s->success=success;s->resultAt=Now();++s->resultSerial;}
            static int reports=0;if(reports++<40)Log("Star Forge result: stage %d -> %d (%s)",stage,FgStage(a.weapon.priv),success?"success":"failure");
        }
    }
    g_fgStates.erase(std::remove_if(g_fgStates.begin(),g_fgStates.end(),[](const FgState& s){return !FvValid(s.owner)||!FvValid(s.weapon)||!Alive(s.owner.edict);}),g_fgStates.end());
    for(auto& s:g_fgStates)
    {
        if(!FgActive({s.owner,s.weapon,0,0,0})){s.hammer=false;s.animation=-1;s.playedAnimation=s.animationSerial;}
        else if(s.hammer&&Now()>=s.end&&!(F<int>(Vars(s.owner.edict),SF_EV_BUTTON)&SF_IN_ATTACK2))
        {
            // Release is authoritative; it must not depend on the client's
            // expired idle timer calling the same helper at the same time.
            s.hammer=false;FgAnimate(s.weapon.priv,1);FgTimers(s.weapon.priv,31.f/30);
        }
        F<int>((unsigned char*)s.weapon.priv,0x1c0)=s.stage;
    }
    for(size_t i=0;i<g_fgGrounds.size();)
    {
        auto& f=g_fgGrounds[i];
        if(!FvValid(f.owner)||!FvValid(f.effect)||!Alive(f.owner.edict)||Now()>=f.until)
        {g_fgGrounds.erase(g_fgGrounds.begin()+i);continue;}
        if(!FgPlaceGround(f.owner.edict,f.effect.edict))FvKillFx(f.effect);
        ++i;
    }
}

// The viewmodel has four authored skin families. Weapon-state replication
// alone does not select them. Sync local prediction and select the skin at
// Studio setup, where prediction can no longer overwrite it before drawing.
static DWORD g_fgcDelta=0;
static TmHelperFn g_fgcFrame=nullptr,g_fgcIdle=nullptr;
static int(__fastcall* g_fgcHolster)(void*,void*,void*)=nullptr;
static unsigned char* g_fgSkinEntity=nullptr;static unsigned short g_fgOriginalSkin=0;
static FgState* FgLocalState()
{
    auto local=*(CqcEntityFn*)(0x3a83a68+g_fgcDelta);auto e=local?local():nullptr;
    int index=e?F<int>(e,0):0;if(index<1||index>32)return nullptr;
    for(auto& s:g_fgStates)if(FgActive({s.owner,s.weapon,0,0,0})&&SfIndex(s.owner.edict)==index)return &s;
    return nullptr;
}
static void FgReleaseSkin()
{
    if(g_fgSkinEntity&&Readable(g_fgSkinEntity,0x348))F<unsigned short>(g_fgSkinEntity,0x310)=g_fgOriginalSkin;
    g_fgSkinEntity=nullptr;
}
// hw.dll 0245c19e / 0245d1f0 / 0245e73f load skin as a WORD at
// entity+0x310. +0x340 is a FLOAT animation rate (02460aae).
static void FgApplySkin(unsigned char* entity,const FgState& state)
{
    if(!entity||!Readable(entity,0x348))return;
    if(g_fgSkinEntity!=entity){FgReleaseSkin();g_fgSkinEntity=entity;g_fgOriginalSkin=F<unsigned short>(entity,0x310);}
    F<unsigned short>(entity,0x310)=(unsigned short)state.stage;
}
static void FgSelectSkin(unsigned char* header,unsigned char* entity)
{
    if(!g_fgcFrame||!header||!entity||!Readable(header,244)||memcmp(header,"IDST",4)||
        !strstr((const char*)header+8,"v_forgesword.mdl")||F<int>(header,0xc4)<4)return;
    auto view=*(CqcEntityFn*)(0x3a83a6c+g_fgcDelta);
    if(!view||view()!=entity||!Readable(entity,0x348))return;
    auto state=FgLocalState();if(state)FgApplySkin(entity,*state);else if(auto net=WeaponNet(NetFg)){FgState remote;remote.stage=net->data[0];FgApplySkin(entity,remote);}
}
static void __fastcall FgClientIdle(void* self,void* edx,void* w)
{
    auto state=FgLocalState();
    // Native client 020fa840 otherwise sends idle sequence 0 from its stale
    // weapon timer, immediately replacing the server's hammer draw on a tap.
    if(state&&(state->hammer||Now()<state->animationUntil))return;
    if(!state)if(auto net=WeaponNet(NetFg,w))if(net->data[1]||net->data[7]>(int)(GetTickCount()-g_weaponNetReceived))return;
    g_fgcIdle(self,edx,w);
}
static void FgClientAnimation(void* w,FgState& state)
{
    if(state.playedAnimation==state.animationSerial||state.animation<0)return;
    state.playedAnimation=state.animationSerial;
    if(Now()>=state.animationUntil)return;
    // Use the original forced dispatcher outside prediction's runfuncs gate,
    // once for each confirmed transition; never restart it every frame.
    ((void(__cdecl*)(int,int,int,int,float))(0x2a29180+g_fgcDelta))
        (state.animation,F<int>((unsigned char*)w,0xe4),0,1,0);
}
static void __fastcall FgClientFrame(void* self,void* edx,void* w)
{
    auto state=FgLocalState();
    auto net=WeaponNet(NetFg,w);if(state)F<int>((unsigned char*)w,0x1c0)=state->stage;else if(net)F<int>((unsigned char*)w,0x1c0)=net->data[0];
    g_fgcFrame(self,edx,w);
    if(!state){if(net){
        auto d=net->data;F<int>((unsigned char*)w,0x1c0)=d[0];WeaponNetAnimation(*net,d[5],d[6],d[7],w);
        auto view=*(CqcEntityFn*)(0x3a83a6c+g_fgcDelta);FgState remote;remote.stage=d[0];if(view)FgApplySkin(view(),remote);
        static unsigned generation=~0u;static int result=0;if(generation!=g_weaponNetGeneration){generation=g_weaponNetGeneration;result=0;}
        if(result!=d[2]){result=d[2];if(d[4]<2000)((void(__cdecl*)(bool))(0x2108690+g_fgcDelta))(d[3]!=0);}
    }return;}
    FgClientAnimation(w,*state);
    F<int>((unsigned char*)w,0x1c0)=state->stage;
    // Set it before the renderer resolves the material table as well as at
    // model setup. Native prediction may have replaced the current state.
    auto view=*(CqcEntityFn*)(0x3a83a6c+g_fgcDelta);
    if(view)FgApplySkin(view(),*state);
    if(state->resultSerial!=state->playedResult)
    {
        state->playedResult=state->resultSerial;
        // Native ForgeSwordBinkPanel: creates the panel if necessary, plays
        // success/fail WebM, positions the original icon and plays its sound.
        if(Now()-state->resultAt<2)
            ((void(__cdecl*)(bool))(0x2108690+g_fgcDelta))(state->success);
    }
}
static int __fastcall FgClientHolster(void* self,void* edx,void* w)
{
    FgReleaseSkin();return g_fgcHolster(self,edx,w);
}
static void FixStarForgeClient(HMODULE client)
{
    DWORD delta=(DWORD)client-0x1900000;if(g_fgcFrame&&g_fgcDelta==delta)return;
    auto vt=(void**)(0x3010b4c+delta);
    if(!Readable(vt,37*4)||vt[20]!=(void*)(0x20fb5d0+delta)||vt[4]!=(void*)(0x20fa7d0+delta)||vt[6]!=(void*)(0x20fa840+delta)||
        !Readable((void*)(0x2108690+delta),5)||memcmp((void*)(0x2108690+delta),"\x55\x8b\xec\x6a\xff",5))return;
    DWORD old;if(!VirtualProtect(vt+4,17*4,PAGE_READWRITE,&old))return;
    g_fgcDelta=delta;g_fgcFrame=(TmHelperFn)vt[20];g_fgcIdle=(TmHelperFn)vt[6];g_fgcHolster=(decltype(g_fgcHolster))vt[4];
    vt[20]=(void*)FgClientFrame;vt[4]=(void*)FgClientHolster;vt[6]=(void*)FgClientIdle;VirtualProtect(vt+4,17*4,old,&old);
    FixConquerorStudio();
    Log("Star Forge revision 7: leg-height FX; reduced ordinary slash push; flesh and native wall impacts");
}
static void FixStarForge(DWORD delta)
{
    if(g_fgInstalled)return;auto obj=(DWORD*)(FG_HELPER+delta),vt=(DWORD*)(FG_VTABLE+delta);
    if(!Readable(obj,8)||*obj!=FG_VTABLE+delta||!Readable(vt,sizeof(g_fgTable))||vt[7]!=0x10d62ca0+delta||vt[8]!=0x10d4a960+delta)return;
    memcpy(g_fgTable,vt,sizeof(g_fgTable));g_fgTable[7]=(void*)FgPrimary;g_fgTable[8]=(void*)FgSecondary;g_fgTable[6]=(void*)FgIdle;g_fgTable[4]=(void*)FgHolster;
    InterlockedExchangePointer((PVOID volatile*)obj,g_fgTable);g_fgInstalled=true;
    Log("Star Forge: staged melee damage, hammer pulses, forging probabilities and Starlight Wave restored");
}
