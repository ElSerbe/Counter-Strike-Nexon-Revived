// P90 Turtle Rabbit: preserve native shooting, special-ammo gain/cost,
// Rabbit Power visuals and the reload-attack deadline. Restore missing hits
// and the Reload Power effect when that deadline is consumed.
static WeaponFn g_trSecondary=nullptr;
typedef BOOL(__fastcall* TrUpdateFn)(void*,void*,char);
static TrUpdateFn g_trUpdate=nullptr;
struct TrBurst {FvIdentity effect;float start,hold,fade;};
static std::vector<TrBurst> g_trBursts;
static bool TrWeapon(void* w)
{
    if(!w||!Readable(w,12))return false;DWORD v=*(DWORD*)w;
    return v==0x11933a24+g_mpDelta||v==0x119336dc+g_mpDelta;
}
static void* TrOwner(void* w)
{
    if(!TrWeapon(w))return nullptr;void* owner=TmOwner(w);void* active=nullptr;
    if(!owner||!Alive(owner))return nullptr;SfActiveClass(owner,&active);return active==w?owner:nullptr;
}
static bool TrInFront(V3 at,V3 aim,V3 target,float range,float horizontal,float vertical)
{
    V3 d=target-at;float length=Len(d);if(length>range)return false;if(length<.001f)return true;
    float yaw=YawOf(aim)/RAD;V3 right={-sinf(yaw),cosf(yaw),0};
    V3 up={-aim.z*right.y,aim.z*right.x,aim.x*right.y-aim.y*right.x};
    float front=d.x*aim.x+d.y*aim.y+d.z*aim.z;
    if(front<=0)return false;
    return fabsf(d.x*right.x+d.y*right.y+d.z*right.z)<=front*tanf(horizontal*.5f/RAD)+.001f&&
        fabsf(d.x*up.x+d.y*up.y+d.z*up.z)<=front*tanf(vertical*.5f/RAD)+.001f;
}
static void TrHit(void* w,void* owner,bool reload)
{
    V3 origin=Origin(owner),eye=Eye(owner),aim=J1Aim(owner);
    float radius=SfProp(w,reload?896:1680,reload?4.5f:8)*SF_METER;
    float damage=reload?PhMode(w,1176,10,500,800):PhMode(w,1904,20,2300,3550);
    ForEntitiesNear(reload?origin:eye,radius,[&](void* enemy){
        if(!SfDamageTarget(enemy,owner)||!FvSight(eye,enemy,owner))return;
        if(reload){
            if(!RvInRadius(enemy,origin,radius)||!TmInSwing(eye,aim,Center(enemy),radius+Len(eye-origin),SfProp(w,952,360)))return;
        }else if(!TrInFront(eye,aim,Center(enemy),radius,SfProp(w,1736,40),SfProp(w,1792,40)))return;
        DhBlood(enemy,owner,damage);FvDeal(enemy,owner,damage,false,w);
        if(!Alive(enemy))return;
        if(reload){
            float xy=CoopMode()?SfProp(w,1456,145):(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?SfProp(w,1344,600):0;
            float z=CoopMode()?SfProp(w,1512,145):(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?SfProp(w,1400,300):0;
            if(xy>0||z>0)SfKnock(enemy,origin,xy,z);
        }else FvSlowEnemy(enemy,SfProp(w,2072,1),SfProp(w,2128,180));
    });
}
static void __fastcall TrSecondary(void* w,void* edx)
{
    void* owner=TrOwner(w);int before=F<int>((unsigned char*)w,0x168);
    g_trSecondary(w,edx);
    // mp.dll 112dce60 already handles the cost, animation, event and .7s
    // cooldown. Do not send another event or spend a second special round.
    if(owner&&F<int>((unsigned char*)w,0x168)<before)TrHit(w,owner,false);
}
static void TrReloadBurst(void* w,void* owner)
{
    float hold=(std::max)(0.0f,SfProp(w,1008,.1f)),fade=(std::max)(.01f,SfProp(w,1064,3));
    float scale=SfProp(w,1120,4);float life=hold+1/fade;
    FvIdentity fx=SyEffect(Origin(owner),"models/ef_y24s3p90_bomb.mdl",life,scale);
    if(FvValid(fx)){
        unsigned char* v=Vars(fx.edict);F<V3>(v,SF_EV_SCALE)={scale,scale,scale};
        F<int>(v,SF_EV_RENDERMODE)=5;F<float>(v,SF_EV_RENDERAMT)=255;
        g_trBursts.push_back({fx,Now(),hold,fade});
    }
    SfSound(FvValid(fx)?fx.edict:owner,"weapons/y24s3p90_exp.wav");TrHit(w,owner,true);
}
static BOOL __fastcall TrUpdate(void* w,void* edx,char active)
{
    unsigned char* weapon=(unsigned char*)w;float deadline=F<float>(weapon,0x22c);
    void* owner=active?TrOwner(w):nullptr;bool due=owner&&deadline>0&&Now()>=deadline;
    // Native slot 200 (112dd050) consumes +22c only for the active weapon.
    // Native reload sets it after 10 shots; native deploy cancels it.
    BOOL result=g_trUpdate(w,edx,active);
    if(due){F<float>(weapon,0x22c)=0;TrReloadBurst(w,owner);}
    return result;
}
static void TrFrame()
{
    float now=Now();for(size_t i=0;i<g_trBursts.size();){TrBurst& b=g_trBursts[i];
        float opacity=1-(std::max)(0.0f,now-b.start-b.hold)*b.fade;
        if(!FvValid(b.effect)||opacity<=0){FvKillFx(b.effect);g_trBursts.erase(g_trBursts.begin()+i);continue;}
        unsigned char* v=Vars(b.effect.edict);F<float>(v,SF_EV_RENDERAMT)=255*opacity;
        F<float>(v,SF_EV_FRAME)=(std::min)(255.0f,(now-b.start)*256);
        F<float>(v,SF_EV_FRAMERATE)=0;F<float>(v,SF_EV_ANIMTIME)=now;++i;
    }
}
static void TrPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_trSecondary)return;model("models/ef_y24s3p90_bomb.mdl");sound("weapons/y24s3p90_exp.wav");g_trBursts.clear();
}
static void FixTurtleRabbit(DWORD delta)
{
    if(g_trSecondary)return;int installed=0;
    for(DWORD address:{0x11933a24UL,0x119336dcUL}){void** vt=(void**)(address+delta);
        if(!Readable(vt,201*4)||vt[167]!=(void*)(0x112dcc70+delta)||vt[168]!=(void*)(0x112dce60+delta)||vt[169]!=(void*)(0x112dcb70+delta)||vt[200]!=(void*)(0x112dd050+delta))continue;
        DWORD old;if(!VirtualProtect(vt+168,33*4,PAGE_READWRITE,&old))continue;
        g_trSecondary=(WeaponFn)vt[168];g_trUpdate=(TrUpdateFn)vt[200];
        vt[168]=(void*)TrSecondary;vt[200]=(void*)TrUpdate;VirtualProtect(vt+168,33*4,old,&old);++installed;
    }
    Log("P90 Turtle Rabbit: Rabbit Power damage/stun and native timed Reload Power model/damage/knockback restored on %d tables",installed);
}
