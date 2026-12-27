// IGNITE-7: normal bullets and segmented reload survive. Restore only the
// missing SP recharge and held secondary attack (IGNITEMG_prop native values).
static WeaponFn g_imPrimary=nullptr,g_imPostFrame=nullptr;
static std::string g_imMap;
static int g_imLightningSprite=0;
struct ImRoute
{
    FvIdentity target;
    V3 corner,source,end;
    bool active=false;
};
struct ImPlayer
{
    FvIdentity owner,weapon,beam,extraBeams[2],beamTargets[3],muzzleFx;
    float nextCharge=0,nextPulse=0,nextSound=0,nextBeam=0;
    ImRoute routes[3];
    int pulses=0;
    bool firing=false,releaseRequired=false,loggedCharge=false,loggedInput=false;
    bool inputCaptured=false,rmbHeld=false,loggedPulse=false;
};
static ImPlayer g_im[33];
// CIgniteMG initialization 0x10d025a0 clears this[90] (clip2),
// as does the native AUG Guardians special-ammo implementation.
static const int IM_SP=0x168;
static bool ImWeapon(void* weapon)
{
    if(!weapon || !Readable(weapon,12))return false;
    DWORD table=*(DWORD*)weapon;
    return table==0x11857ed8+g_mpDelta || table==0x11857b4c+g_mpDelta;
}
static float ImProp(void* weapon,int offset,float fallback){return SfProp(weapon,offset,fallback);}
static float ImRange(void* weapon){return ImProp(weapon,1344,8)*1.5f*SF_METER;}
static float ImMode(void* weapon,int off,float p,float z,float s)
{
    return CoopMode()?ImProp(weapon,off+112,s):(ZombieMode(GameMode()) || GameMode()==MODE_TRAINING)?ImProp(weapon,off+56,z):ImProp(weapon,off,p);
}
static void ImPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_imPrimary)return;
    model("sprites/laserbeam.spr");model("sprites/ef_ignitemg_hit.spr");
    g_imLightningSprite=model("sprites/laserbeam.spr");
    sound("weapons/ignitemg_shoot_fx.wav");sound("weapons/ignitemg_shoot2_loop.wav");sound("weapons/ignitemg_shoot2_loop_end.wav");
    g_imMap=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME));
}
static void ImTimer(void* weapon,int offset,float delay)
{
    unsigned char* w=(unsigned char*)weapon;
    float next=((float(__cdecl*)())(0x10657cf0+g_mpDelta))()+delay;
    F<float>(w,offset+4)=next-F<float>(w,offset);F<float>(w,offset)=next;
}
static void ImStop(ImPlayer& s,bool sound=true)
{
    FvKillFx(s.muzzleFx);s.muzzleFx=FvIdentity();
    for(auto& route:s.routes)route=ImRoute();
    FvKillFx(s.beam);s.beam=FvIdentity();
    for(auto& beam:s.extraBeams){FvKillFx(beam);beam=FvIdentity();}
    if(s.firing && FvValid(s.owner) && Alive(s.owner.edict) && FvValid(s.weapon)){
        if(sound)SfSound(s.owner.edict,"weapons/ignitemg_shoot2_loop_end.wav");
        unsigned char* player=(unsigned char*)PrivateOf(s.owner.edict);
        if(player && CustomActiveItem(player)==s.weapon.priv){
            if(g_sendWeaponAnim)g_sendWeaponAnim(s.weapon.priv,nullptr,10,0);
            float delay=ImProp(s.weapon.priv,1680,0.7f);
            ImTimer(s.weapon.priv,0x134,delay);ImTimer(s.weapon.priv,0x13c,delay);ImTimer(s.weapon.priv,0x144,delay);
        }
        s.nextCharge=Now()+ImProp(s.weapon.priv,1120,1);
    }
    for(auto& target:s.beamTargets)target=FvIdentity();
    s.firing=false;s.pulses=0;
}
static int ImStage(int pulses,void* weapon)
{
    return pulses>=ImProp(weapon,2408,10)?2:pulses>=ImProp(weapon,2352,5)?1:0;
}
static void ImBeamOrigin(void* edict,V3 at)
{
    // Relink its PVS bounds as the owner moves; assigning pev.origin alone
    // leaves a moving beam culled against its original spawn location.
    ((void(__cdecl*)(void*,const V3*))(0x11519ec0+g_mpDelta))(Vars(edict),&at);
}
static FvIdentity& ImBeamSlot(ImPlayer& s,int slot){return slot?s.extraBeams[slot-1]:s.beam;}
static void ImClearBeam(ImPlayer& s,int slot)
{
    FvIdentity& beam=ImBeamSlot(s,slot);FvKillFx(beam);beam=FvIdentity();s.beamTargets[slot]=FvIdentity();s.routes[slot]=ImRoute();
}
static void ImBeam(ImPlayer& s,void* target,int stage,int slot=0)
{
    FvIdentity& beam=ImBeamSlot(s,slot);
    if(g_imMap!=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME)))return;
    if(!FvValid(beam)){
        // Use the native stun-beam entity. Its custom network encoding is
        // decoded by client 0x02a31820, using the local viewmodel attachment.
        static const char cls[]="stunbeameffect";
        const char* base=*(const char**)((DWORD)*g_pGlobals+GV_STRINGBASE);
        void* edict=((CreateNamedFn)(MP_CREATE_NAMED+g_mpDelta))((int)(cls-base),0);
        if(!edict || !PrivateOf(edict))return;
        (*(SfSetModelFn*)(MP_SET_MODEL+g_mpDelta))(edict,"sprites/laserbeam.spr");
        beam=FvId(edict);
        F<int>(Vars(edict),EV_SOLID_OFS)=0;
        F<void*>(Vars(edict),EV_OWNER)=s.owner.edict;
    }
    unsigned char* v=Vars(beam.edict);void* weapon=s.weapon.priv;
    V3 at=Origin(s.owner.edict);ImBeamOrigin(beam.edict,at);
    // Field mapping recovered from 0x11523ea0 / 0x11533c90. EF 0x400
    // selects the native continuous beam renderer. 36 = Ignite sprite (3),
    // muzzle attachment mode (6), attachment zero (hundreds digit).
    F<int>(v,0x128)|=0x400;F<int>(v,SF_EV_SEQUENCE)=SfIndex(s.owner.edict);
    F<int>(v,0x1d4)=target?SfIndex(target):0;
    F<int>(v,SF_EV_RENDERMODE)=36;
    // Client 0x02a3187d reads renderamt as a zero-based beam slot, and
    // 0x02a318bd rejects slots >= 3. Damage2_Effect_Count is a count of
    // effects, not this slot. Each simultaneous target gets its own slot (0, 1, 2).
    F<float>(v,SF_EV_RENDERAMT)=(float)slot;
    int beamColor=stage==0?2744:stage==1?3304:3752;
    int spriteColor=stage==0?3136:stage==1?3472:3920;
    const float greens[3]={238,184,130},blues[3]={144,90,36};
    float rgb[3]={ImProp(weapon,beamColor,255),ImProp(weapon,beamColor+56,greens[stage]),ImProp(weapon,beamColor+112,blues[stage])};
    for(int k=0;k<3;++k){
        F<unsigned char>(v,0x14c+k)=(unsigned char)rgb[k];
        F<float>(v,0x168+k*4)=ImProp(weapon,spriteColor+56*k,rgb[k]);
    }
    // Keep the original Ignite hit sprites, but suppress this renderer's
    // curved, flared beam geometry. The thin angular beam is emitted below.
    F<unsigned char>(v,0x14f)=0;
    F<unsigned char>(v,0x150)=(unsigned char)(ImProp(weapon,3080,0.3f)*10);
    F<unsigned char>(v,0x151)=0;
    F<int>(v,0x120)=(int)ImProp(weapon,2912,230);
    F<int>(v,0x124)=0;
}
// The muzzle follows the player; each enemy has its own fixed bend.
// No other beam shares that bend or any part of the route.
static void ImBeamPoints(void* owner,void* target,V3& muzzle,V3& elbow,V3& end)
{
    V3 eye=Eye(owner),aim=J1Aim(owner);end=Center(target);
    float horizontal=sqrtf(aim.x*aim.x+aim.y*aim.y);
    V3 right=horizontal>0.001f?V3{aim.y/horizontal,-aim.x/horizontal,0}:V3{0,-1,0};
    V3 up={right.y*aim.z,-right.x*aim.z,right.x*aim.y-right.y*aim.x};
    muzzle=eye+aim*18+right*6-up*7;
    float reach=(std::max)(24.0f,(std::min)(96.0f,Len(end-eye)*0.35f));
    elbow=eye+aim*reach+right*2-up*3;
}
static void ImUpdateRoute(ImPlayer& s,int slot,V3 muzzle,V3 end)
{
    ImRoute& route=s.routes[slot];
    if(!route.active || !FvValid(route.target) || route.target.edict!=s.beamTargets[slot].edict || Len(muzzle-route.source)>81.6f || Len(end-route.end)>81.6f){
        route.target=s.beamTargets[slot];route.source=muzzle;route.end=end;
        // A distinct midpoint on each player-enemy line starts as a V.
        // Holding it in world space then creates an independent elbow as
        // either endpoint moves. Large motion establishes a new bend.
        route.corner=(muzzle+end)*0.5f;route.active=true;
    }
}
static void ImMuzzleProxy(ImPlayer& s,V3 muzzle)
{
    if(g_imMap!=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME)))return;
    if(!FvValid(s.muzzleFx)){
        static const char cls[]="stunbeameffect";
        const char* base=*(const char**)((DWORD)*g_pGlobals+GV_STRINGBASE);
        void* edict=((CreateNamedFn)(MP_CREATE_NAMED+g_mpDelta))((int)(cls-base),0);
        if(!edict || !PrivateOf(edict))return;
        (*(SfSetModelFn*)(MP_SET_MODEL+g_mpDelta))(edict,"sprites/laserbeam.spr");
        s.muzzleFx=FvId(edict);unsigned char* v=Vars(edict);
        F<int>(v,EV_SOLID_OFS)=0;F<void*>(v,EV_OWNER)=s.owner.edict;
        F<int>(v,0x128)=0x420; // custom renderer + EF_NOINTERP.
        F<int>(v,SF_EV_SEQUENCE)=SfIndex(s.owner.edict);
        F<int>(v,SF_EV_RENDERMODE)=36;
        F<float>(v,SF_EV_RENDERAMT)=3; // Invisible proxy: outside render slots 0..2.
    }
    ImBeamOrigin(s.muzzleFx.edict,muzzle);
}
static void ImUpdateVisualEndpoints(ImPlayer& s)
{
    for(int slot=0;slot<3;++slot){
        FvIdentity& fx=ImBeamSlot(s,slot);FvIdentity& target=s.beamTargets[slot];
        if(!FvValid(fx) || !FvValid(target))continue;
        V3 muzzle,desired,end;ImBeamPoints(s.owner.edict,target.edict,muzzle,desired,end);
        if(slot==0)ImMuzzleProxy(s,muzzle);
        ImUpdateRoute(s,slot,muzzle,end);
        F<int>(Vars(fx.edict),0x128)|=0x20;
        ImBeamOrigin(fx.edict,end);
    }
}
static void ImLightningSegment(void* weapon,V3 start,V3 end,int stage,int startEntity=0)
{
    int color=stage==0?2744:stage==1?3304:3752;
    const int greens[3]={238,184,130},blues[3]={144,90,36};
    g_MessageBegin(0,23,nullptr,nullptr);
    // Entity endpoints update continuously instead of preserving stale
    // muzzle/target snapshots for the lifetime of each lightning message.
    g_WriteByte(startEntity?1:0);
    if(startEntity)g_WriteShort(startEntity);
    else{g_WriteCoord(start.x);g_WriteCoord(start.y);g_WriteCoord(start.z);}
    g_WriteCoord(end.x);g_WriteCoord(end.y);g_WriteCoord(end.z);
    g_WriteShort(g_imLightningSprite);
    g_WriteByte(0);g_WriteByte(20);g_WriteByte(1);
    g_WriteByte(10+4*stage); // narrow 1.0 / 1.4 / 1.8 unit core, no broad flare.
    g_WriteByte((int)ImProp(weapon,stage==0?3024:stage==1?3696:4144,(float)(10+10*stage)));
    g_WriteByte((int)ImProp(weapon,color,255));
    g_WriteByte((int)ImProp(weapon,color+56,(float)greens[stage]));
    g_WriteByte((int)ImProp(weapon,color+112,(float)blues[stage]));
    g_WriteByte((int)ImProp(weapon,2912,230));g_WriteByte(20);
    g_MessageEnd();
}
static void ImDrawLightning(ImPlayer& s)
{
    if(g_imLightningSprite<=0 || !g_MessageBegin || !g_WriteByte || !g_WriteShort || !g_WriteCoord || !g_MessageEnd || !g_IndexOfEdict)return;
    ImUpdateVisualEndpoints(s);
    if(Now()<s.nextBeam || !FvValid(s.muzzleFx))return;
    s.nextBeam=Now()+0.08f;
    int stage=ImStage(s.pulses,s.weapon.priv);
    int muzzleIndex=g_IndexOfEdict(s.muzzleFx.edict);if(muzzleIndex<=0 || muzzleIndex>4095)return;
    V3 muzzle=F<V3>(Vars(s.muzzleFx.edict),EV_ORIGIN);
    for(int slot=0;slot<3;++slot){
        FvIdentity& target=s.beamTargets[slot];FvIdentity& fx=ImBeamSlot(s,slot);ImRoute& route=s.routes[slot];
        if(!FvValid(target) || !FvValid(fx) || !route.active)continue;
        if(!SfDamageTarget(target.edict,s.owner.edict) || !FvSight(Eye(s.owner.edict),target.edict,s.owner.edict)){
            ImClearBeam(s,slot);continue;
        }
        int index=g_IndexOfEdict(fx.edict);if(index<=0 || index>4095)continue;
        // Each enemy has two private legs meeting at its own corner. The
        // only common point is the muzzle: never a shared stem or junction.
        ImLightningSegment(s.weapon.priv,muzzle,route.corner,stage,muzzleIndex);
        ImLightningSegment(s.weapon.priv,Center(target.edict),route.corner,stage,index);
    }
}
static void* ImTarget(void* owner,void* weapon)
{
    V3 eye=Eye(owner),aim=J1Aim(owner);void* best=nullptr;float bestScore=-2;
    float range=ImRange(weapon);
    float yawLimit=ImProp(weapon,1400,35)/RAD,pitchLimit=ImProp(weapon,1456,35)/RAD;
    float yaw=atan2f(aim.y,aim.x),pitch=asinf((std::max)(-1.0f,(std::min)(1.0f,aim.z)));
    ForEntitiesNear(eye,range,[&](void* e){
        if(!SfDamageTarget(e,owner) || !FvSight(eye,e,owner))return;
        V3 d=Center(e)-eye;float distance=Len(d);if(distance<0.01f)return;
        float dy=atan2f(d.y,d.x)-yaw;dy=atan2f(sinf(dy),cosf(dy));
        float dp=asinf((std::max)(-1.0f,(std::min)(1.0f,d.z/distance)))-pitch;
        if(fabsf(dy)>yawLimit || fabsf(dp)>pitchLimit)return;
        float score=(d.x*aim.x+d.y*aim.y+d.z*aim.z)/distance-distance*0.00001f;
        if(score>bestScore){best=e;bestScore=score;}
    });return best;
}
static void ImPulse(ImPlayer& s)
{
    void* weapon=s.weapon.priv;unsigned char* w=(unsigned char*)weapon;
    if(F<int>(w,IM_SP)<=0)return;
    --F<int>(w,IM_SP);int stage=ImStage(++s.pulses,weapon);
    void* target=ImTarget(s.owner.edict,weapon);
    if(!s.loggedPulse){Log("IGNITE-7: beam firing, SP %d, stage %d, target %d",F<int>(w,IM_SP),stage+1,target?SfIndex(target):0);s.loggedPulse=true;}
    std::vector<void*> targets;
    if(target){
        V3 at=Center(target),eye=Eye(s.owner.edict);float range=ImRange(weapon);
        targets.push_back(target);
        ForEntitiesNear(at,ImProp(weapon,1512,3)*SF_METER,[&](void* e){
            if(e==target || !SfDamageTarget(e,s.owner.edict) || Len(Center(e)-eye)>range || !FvSight(eye,e,s.owner.edict) || !FvSight(at,e,s.owner.edict))return;
            targets.push_back(e);
        });
        std::sort(targets.begin()+1,targets.end(),[&](void* a,void* b){return Len(Center(a)-at)<Len(Center(b)-at);});
        int count=(std::max)(1,(std::min)(3,(int)ImProp(weapon,2688,3)));
        if((int)targets.size()>count)targets.resize(count);
    }
    float damage=ImMode(weapon,1848+stage*168,(float)(5+5*stage),(float)(500+100*stage),(float)(600+150*stage));
    ImRoute previous[3];for(int k=0;k<3;++k)previous[k]=s.routes[k];
    for(int slot=0;slot<3;++slot){
        if(slot>=(int)targets.size()){ImClearBeam(s,slot);continue;}
        void* e=targets[slot];s.routes[slot]=ImRoute();
        for(const auto& route:previous)if(FvValid(route.target) && route.target.edict==e){s.routes[slot]=route;break;}
        s.beamTargets[slot]=FvId(e);ImBeam(s,e,stage,slot);
        DhBlood(e,s.owner.edict,damage);FvDeal(e,s.owner.edict,damage,false,weapon);
        FvSlowEnemy(e,ImProp(weapon,1736,0.2f),ImProp(weapon,1792,150));
    }
}
static ImPlayer* ImState(void* weapon)
{
    void* owner=TmOwner(weapon);int index=owner?SfIndex(owner):0;
    if(index<1 || index>32 || !Alive(owner))return nullptr;
    ImPlayer& s=g_im[index];
    if(!FvValid(s.owner) || !FvValid(s.weapon) || s.owner.edict!=owner || s.weapon.priv!=weapon){
        ImStop(s,false);s=ImPlayer();s.owner=FvId(owner);s.weapon=TmWeaponId(weapon);
        s.nextCharge=Now()+ImProp(weapon,1120,1);
        Log("IGNITE-7: tracking player %d, native weapon %d, special counter +0x168=%d",index,F<int>((unsigned char*)weapon,0xe4),F<int>((unsigned char*)weapon,IM_SP));
    }return &s;
}
static void __fastcall ImPostFrame(void* weapon,void* edx)
{
    // Native 0x11528830 consumes IN_ATTACK2 after its secondary dispatch.
    // Capture the fresh command before that function clears pev.button; the
    // StartFrame observer otherwise cancels every windup as a false release.
    ImPlayer* s=ImState(weapon);
    if(s){s->inputCaptured=true;s->rmbHeld=(F<int>(Vars(s->owner.edict),SF_EV_BUTTON)&SF_IN_ATTACK2)!=0;}
    g_imPostFrame(weapon,edx);
}
static void __fastcall ImSecondary(void* weapon,void*)
{
    ImPlayer* s=ImState(weapon);if(!s || s->firing || s->releaseRequired)return;
    unsigned char* w=(unsigned char*)weapon;
    if(!s->loggedInput){Log("IGNITE-7: RMB received, special ammo %d, reload %d",F<int>(w,IM_SP),F<int>(w,0x174));s->loggedInput=true;}
    if(F<int>(w,IM_SP)<=0 || F<int>(w,0x174) || F<float>(w,0x13c)>((float(__cdecl*)())(0x10657cf0+g_mpDelta))())return;
    s->firing=true;s->pulses=0;s->nextPulse=Now()+ImProp(weapon,1568,0.3f);s->nextSound=s->nextPulse;
    if(g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,8,0);
    SfSound(s->owner.edict,"weapons/ignitemg_shoot_fx.wav");
    ImTimer(weapon,0x134,ImProp(weapon,1568,0.3f));ImTimer(weapon,0x13c,0.05f);ImTimer(weapon,0x144,1);
}
static void __fastcall ImPrimary(void* weapon,void* edx)
{
    ImPlayer* s=ImState(weapon);if(s && s->firing)return;
    g_imPrimary(weapon,edx);
}
static void ImFrame()
{
    if(!g_imPrimary)return;
    for(int i=1;i<=32;++i){
        void* owner=SfPlayerAt(i);void* weapon=nullptr;
        bool live=owner && !*(int*)owner && PrivateOf(owner) && Alive(owner);
        if(live)weapon=SfOwnedWeapon(owner,ImWeapon);
        if(!ImWeapon(weapon)){ImStop(g_im[i]);g_im[i]=ImPlayer();continue;}
        bool held=CustomActiveItem((unsigned char*)PrivateOf(owner))==weapon;
        ImPlayer* state=ImState(weapon);if(!state)continue;ImPlayer& s=*state;
        unsigned char* w=(unsigned char*)weapon;
        if(!held){ImStop(s);s.inputCaptured=false;s.releaseRequired=false;}
        bool pressed=held&&(s.inputCaptured?s.rmbHeld:(F<int>(Vars(owner),SF_EV_BUTTON)&SF_IN_ATTACK2)!=0);
        if(!pressed)s.releaseRequired=false;
        // ItemPostFrame can skip its native secondary dispatch for item flags.
        // Read the held button here as well, respecting the normal cooldown.
        if(pressed && !s.firing && !s.releaseRequired)ImSecondary(weapon,nullptr);
        if(s.firing){
            if(!pressed || F<int>(w,0x174)){ImStop(s);continue;}
            if(F<int>(w,IM_SP)<=0){s.releaseRequired=true;ImStop(s);continue;}
            ImTimer(weapon,0x134,0.1f);ImTimer(weapon,0x144,1);
            if(Now()>=s.nextPulse){
                if(g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,9,0);
                ImPulse(s);s.nextPulse=Now()+(std::max)(0.01f,ImProp(weapon,1624,0.25f));
            }
            if(Now()>=s.nextSound){SfSound(owner,"weapons/ignitemg_shoot2_loop.wav");s.nextSound=Now()+ImProp(weapon,4200,0.75f);}
            ImDrawLightning(s);
        }else{
            float interval=(std::max)(0.01f,ImMode(weapon,1176,1,1,1));
            int cap=(int)ImProp(weapon,1064,25);
            if(Now()>=s.nextCharge){
                int ticks=(std::min)(cap,1+(int)((Now()-s.nextCharge)/interval));
                F<int>(w,IM_SP)=(std::min)(cap,(std::max)(0,F<int>(w,IM_SP))+ticks);s.nextCharge=Now()+interval;
                if(!s.loggedCharge){Log("IGNITE-7: special counter charging, now %d/%d",F<int>(w,IM_SP),cap);s.loggedCharge=true;}
            }
        }
    }
}
static void FixIgnite7(DWORD delta)
{
    if(g_imPrimary)return;
    int installed=0;
    for(DWORD address:{0x11857ed8UL,0x11857b4cUL}){
        void** vt=(void**)(address+delta);
        if(!Readable(vt,0x2a4) || vt[0x29c/4]!=(void*)(0x10d026e0+delta) || vt[0x2a0/4]!=(void*)(0x10d02a50+delta) || vt[0x1bc/4]!=(void*)(0x10d02d60+delta))continue;
        DWORD old;if(!VirtualProtect(vt+0x1bc/4,0xe8,PAGE_READWRITE,&old))continue;
        g_imPostFrame=(WeaponFn)vt[0x1bc/4];vt[0x1bc/4]=(void*)ImPostFrame;
        g_imPrimary=(WeaponFn)vt[0x29c/4];vt[0x29c/4]=(void*)ImPrimary;vt[0x2a0/4]=(void*)ImSecondary;
        VirtualProtect(vt+0x1bc/4,0xe8,old,&old);++installed;
    }
    Log("IGNITE-7: held RMB capture and Ignite Force installed on %d tables; primary/reload preserved",installed);
}
