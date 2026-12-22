// Destroyer / Refined: native FireBullets3 (type 74) still works, but no
// delayed follow-up is scheduled. Capture its real trace results while the
// weapon's native enhancement scope is active. Do not fire a replacement
// bullet or alter the shared destroyer_explode / destroyerb_explode entries.
struct DrImpact
{
    FvIdentity target;V3 at,offset;float delay,damage,radius,scale,kickSide,kickUp;
};
struct DrCapture {void* weapon;FvIdentity owner;int clip;std::vector<DrImpact>* hits;};
struct DrBurst {FvIdentity owner,weapon,target;V3 at,offset;float when,damage,radius,scale,kickSide,kickUp;};
static __declspec(thread) DrCapture* g_drCapture=nullptr;
static WeaponFn g_drPrimary=nullptr;
static TraceLineFn g_drTrace=nullptr;
static bool g_drInstalled=false;
static std::string g_drMap;
static std::vector<DrBurst> g_drBursts;
static const DWORD DR_TABLES[]={0x1183e86c,0x1183f16c,0x1183ee04};
static bool DrWeapon(void* w)
{
    if(!w||!Readable(w,4))return false;
    for(DWORD a:DR_TABLES)if(*(DWORD*)w==a+g_mpDelta)return true;
    return false;
}
static float DrMode(void* w,int off,float p,float z,float s)
{
    // BeforePrimary/AfterPrimary apply and restore the Refined property
    // adjustments. Read the active values here, not after Primary returns.
    return CoopMode()?SfProp(w,off+112,s):(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?SfProp(w,off+56,z):SfProp(w,off,p);
}
static void __cdecl DrTrace(const float* from,const float* to,int flags,void* skip,TraceResult* tr)
{
    g_drTrace(from,to,flags,skip,tr);
    DrCapture* cap=g_drCapture;
    if(!cap||!tr||(flags&1)||!DrWeapon(cap->weapon)||
        F<int>((unsigned char*)cap->weapon,WPN_CLIP)>=cap->clip||
        !FvValid(cap->owner)||skip!=cap->owner.edict||tr->flFraction>=1||
        !tr->pHit||!SfDamageTarget(tr->pHit,cap->owner.edict)||cap->hits->size()>=32)return;
    for(auto& hit:*cap->hits)if(FvValid(hit.target)&&hit.target.edict==tr->pHit)return;
    DrImpact hit;hit.target=FvId(tr->pHit);hit.at=Vec(tr->vecEndPos);hit.offset=hit.at-Origin(tr->pHit);
    hit.delay=(std::max)(0.f,SfProp(cap->weapon,2128,.6f));
    hit.damage=DrMode(cap->weapon,1624,30,90,350);
    hit.radius=DrMode(cap->weapon,1792,1,3,4)*SF_METER;
    hit.scale=DrMode(cap->weapon,1960,4,6,7)*.1f;
    hit.kickSide=DrMode(cap->weapon,2184,0,0,0);hit.kickUp=DrMode(cap->weapon,2352,0,0,0);
    cap->hits->push_back(hit);
}
static void DrRunPrimary(void* w,void* edx,DrCapture* capture)
{
    DrCapture* previous=g_drCapture;g_drCapture=capture;
    __try{g_drPrimary(w,edx);}__finally{g_drCapture=previous;}
}
static void __fastcall DrPrimary(void* w,void* edx)
{
    void* owner=TmOwner(w);
    if(!DrWeapon(w)||!owner||!Alive(owner)){g_drPrimary(w,edx);return;}
    std::vector<DrImpact> hits;
    DrCapture cap={w,FvId(owner),F<int>((unsigned char*)w,WPN_CLIP),&hits};
    DrRunPrimary(w,edx,&cap);
    if(F<int>((unsigned char*)w,WPN_CLIP)>=cap.clip)return;
    for(auto& hit:hits)g_drBursts.push_back({cap.owner,TmWeaponId(cap.weapon),hit.target,hit.at,hit.offset,
        Now()+hit.delay,hit.damage,hit.radius,hit.scale,hit.kickSide,hit.kickUp});
}
static void DrPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_drInstalled)return;
    model("sprites/ef_destroyerexp.spr");sound("weapons/destroyer_exp.wav");
    g_drMap=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME));g_drBursts.clear();
}
static void DrEffect(V3 at,float scale)
{
    if(g_drMap!=String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME)))return;
    size_t n=g_sfFx.size();SfFxSpawn(at,"sprites/ef_destroyerexp.spr","weapons/destroyer_exp.wav",22.f/30);
    if(n==g_sfFx.size())return;
    auto& fx=g_sfFx.back();fx.start=Now();fx.fps=30;fx.frames=22;fx.loop=false;
    auto v=Vars(fx.edict);F<int>(v,SF_EV_RENDERMODE)=5;F<float>(v,SF_EV_RENDERAMT)=255;
    for(int off:{0x154,0x158,0x15c})F<float>(v,off)=scale;
}
static void DrFrame()
{
    for(size_t i=0;i<g_drBursts.size();)
    {
        DrBurst burst=g_drBursts[i];
        if(!FvValid(burst.owner)){g_drBursts.erase(g_drBursts.begin()+i);continue;}
        if(Now()<burst.when){++i;continue;}
        g_drBursts.erase(g_drBursts.begin()+i);
        V3 at=FvValid(burst.target)?Origin(burst.target.edict)+burst.offset:burst.at;
        DrEffect(at,burst.scale);
        ForEntitiesNear(at,burst.radius,[&](void* enemy){
            if(!SfDamageTarget(enemy,burst.owner.edict)||!FvSight(at,enemy,burst.owner.edict))return;
            FvDeal(enemy,burst.owner.edict,burst.damage,false,FvValid(burst.weapon)?burst.weapon.priv:nullptr);
            if(Alive(enemy)&&(burst.kickSide>0||burst.kickUp>0))SfKnock(enemy,at,burst.kickSide,burst.kickUp);
        });
    }
}
static void FixDestroyer(DWORD delta)
{
    if(g_drInstalled)return;
    auto trace=(TraceLineFn*)(0x121d3adc+delta);
    if(!Readable(trace,4)||!*trace||!Readable((void*)*trace,1))return;
    int count=0;
    for(DWORD a:DR_TABLES)
    {
        auto vt=(void**)(a+delta);if(!Readable(vt,168*4)||vt[167]!=(void*)(0x10c652f0+delta))continue;
        DWORD old;if(!VirtualProtect(vt+167,4,PAGE_READWRITE,&old))continue;
        g_drPrimary=(WeaponFn)vt[167];vt[167]=(void*)DrPrimary;VirtualProtect(vt+167,4,old,&old);++count;
    }
    if(!count)return;
    // The engine pointer is writable mp.dll data; chain any existing wrapper.
    g_drTrace=*trace;InterlockedExchangePointer((PVOID volatile*)trace,(void*)DrTrace);
    g_drInstalled=true;Log("Destroyer / Refined: native-impact delayed explosions restored on %d tables; firing and property data retained",count);
}
