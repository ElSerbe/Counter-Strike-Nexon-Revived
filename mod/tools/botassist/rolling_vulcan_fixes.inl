// Rolling Vulcan: native primary awards Hero Energy every five shots, and
// native PostFrame consumes it while charging. Its release branch plays the
// animation/cooldown but omits Rolling Thunder's explosion and damage.
static WeaponFn g_rvPostFrame=nullptr;
static bool RvWeapon(void* w)
{
    if(!w || !Readable(w,12))return false;DWORD vt=*(DWORD*)w;
    return vt==0x119306e0+g_mpDelta || vt==0x119302ac+g_mpDelta;
}
static void RvPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_rvPostFrame)return;
    model("sprites/ef_y24s1laserminigun_explo.spr");model("sprites/ef_y24s1laserminigun_rainbow.spr");
    sound("weapons/y24s1laserminigun-charge_exp1.wav");sound("weapons/y24s1laserminigun-charge_exp2.wav");
}
static float RvRadius(void* w,int level)
{
    // Client PostFrame 0x024df4e3..0x024df56a uses this same scale
    // for its original yellow target marker: base * (1 + level * ratio).
    return SfProp(w,2632,80)*(1+level*SfProp(w,2688,.35f));
}
static bool RvInRadius(void* enemy,V3 at,float radius)
{
    // Include a large scenario target whose collision box overlaps the blast.
    unsigned char* v=Vars(enemy);V3 lo=F<V3>(v,EV_ABSMIN),hi=F<V3>(v,EV_ABSMAX);
    if(hi.x<=lo.x || hi.y<=lo.y || hi.z<=lo.z)return Len(Center(enemy)-at)<=radius;
    V3 nearest={(std::max)(lo.x,(std::min)(hi.x,at.x)),(std::max)(lo.y,(std::min)(hi.y,at.y)),(std::max)(lo.z,(std::min)(hi.z,at.z))};
    return Len(nearest-at)<=radius;
}
static void RvBlast(void* owner,void* w,V3 at,int level)
{
    int cap=(std::max)(1,(int)SfProp(w,1736,4));level=(std::max)(0,(std::min)(cap,level));if(!level)return;
    bool full=level==cap;float radius=RvRadius(w,level);
    const char* sprite=full?"sprites/ef_y24s1laserminigun_rainbow.spr":"sprites/ef_y24s1laserminigun_explo.spr";
    float fps=(std::max)(1.0f,SfProp(w,full?3080:2856,60));
    FvIdentity effect=PhFx(at+V3{0,0,SfProp(w,full?3024:2800,full?35:38)},sprite,45/fps,
        SfProp(w,full?2968:2744,full?24:17)*.1f,45);
    if(FvValid(effect))for(auto& fx:g_sfFx)if(fx.edict==effect.edict){fx.fps=fps;break;}
    SfSound(FvValid(effect)?effect.edict:owner,full?"weapons/y24s1laserminigun-charge_exp2.wav":"weapons/y24s1laserminigun-charge_exp1.wav");
    float damage=ElMode(w,full?2128:1848,25,full?5600:2960,full?2100:1000);
    ForEntitiesNear(at,radius,[&](void* enemy){
        if(!SfDamageTarget(enemy,owner) || !RvInRadius(enemy,at,radius) || !FvSight(at,enemy,owner))return;
        DhBlood(enemy,owner,damage);FvDeal(enemy,owner,damage,false,w);
        if(!Alive(enemy))return;
        FvSlowEnemy(enemy,SfProp(w,full?2352:2072,full?2:1),SfProp(w,full?2296:2016,full?140:150));
        if(full && (CoopMode() || ZombieMode(GameMode()) || GameMode()==MODE_TRAINING)){
            SfKnock(enemy,at,SfProp(w,CoopMode()?2520:2408,CoopMode()?145:545),SfProp(w,CoopMode()?2576:2464,CoopMode()?145:345));
        }
    });
}
static void __fastcall RvPostFrame(void* weapon,void* edx)
{
    if(!RvWeapon(weapon)){g_rvPostFrame(weapon,edx);return;}
    unsigned char* w=(unsigned char*)weapon;void* owner=TmOwner(weapon);
    int state=F<int>(w,448);bool release=owner && Alive(owner) && (state==1 || state==2) && !(F<int>(Vars(owner),SF_EV_BUTTON)&SF_IN_ATTACK2);
    FvIdentity ownerId=FvId(owner),weaponId=TmWeaponId(weapon);V3 at={};bool clear=false;
    if(release){
        V3 eye=Eye(owner),aim=J1Aim(owner);TraceResult tr={};Trace(eye,eye+aim*SfProp(w,1792,1500),owner,0,tr);
        at=Vec(tr.vecEndPos)-aim;clear=!tr.fStartSolid && !tr.fAllSolid;
    }
    // Keep native counting, charging, last-frame energy consumption, marker
    // events, input handling, animation and cooldown completely intact.
    g_rvPostFrame(weapon,edx);
    if(!release || !clear || !FvValid(ownerId) || !FvValid(weaponId) || !Alive(owner) || TmOwner(weapon)!=owner || F<int>(w,448)!=0)return;
    void* active=nullptr;SfActiveClass(owner,&active);if(active!=weapon)return;
    RvBlast(owner,weapon,at,F<int>(w,576));
}
static void FixRollingVulcan(DWORD delta)
{
    if(g_rvPostFrame)return;int installed=0;
    for(DWORD address:{0x119306e0UL,0x119302acUL}){
        void** vt=(void**)(address+delta);
        if(!Readable(vt,0x2ac) || vt[0x1bc/4]!=(void*)(0x112d3430+delta) || vt[0x29c/4]!=(void*)(0x112d30f0+delta) || vt[0x2a0/4]!=(void*)(0x112d3350+delta))continue;
        DWORD old;if(!VirtualProtect(vt+0x1bc/4,4,PAGE_READWRITE,&old))continue;
        g_rvPostFrame=(WeaponFn)vt[0x1bc/4];vt[0x1bc/4]=(void*)RvPostFrame;VirtualProtect(vt+0x1bc/4,4,old,&old);++installed;
    }
    Log("Rolling Vulcan: Rolling Thunder release blast, charge-scaled marker radius, normal/full mode damage and original explosions restored on %d tables",installed);
}
