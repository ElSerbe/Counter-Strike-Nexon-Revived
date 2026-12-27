// Photon Launcher (linkattacksg): its primary shotgun survives, while RMB
// only handles an empty clip. Restore the projectile, sphere and link attack.
static WeaponFn g_phPrimary=nullptr,g_phPostFrame=nullptr;
struct PhPlayer {FvIdentity owner,weapon;float next=0;int lastAmmo=0;bool held=false;};
struct PhOrb {FvIdentity owner,weapon,effect;V3 at,velocity;float last,until;};
struct PhZone {FvIdentity owner,weapon,effect;V3 at;float until,nextSlow,start;};
static PhPlayer g_ph[33];
static std::vector<PhOrb> g_phOrbs;
static std::vector<PhZone> g_phZones;
static bool PhWeapon(void* w)
{
    if(!w || !Readable(w,12))return false;DWORD vt=*(DWORD*)w;
    return vt==0x118770e0+g_mpDelta || vt==0x11876d6c+g_mpDelta;
}
static float PhMode(void* w,int off,float p,float z,float s)
{
    return CoopMode()?SfProp(w,off+112,s):(ZombieMode(GameMode()) || GameMode()==MODE_TRAINING)?SfProp(w,off+56,z):SfProp(w,off,p);
}
static void PhPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_phPrimary)return;
    for(const char* m:{"models/ef_linkattacksg_field.mdl","sprites/ef_linkattacksg_projectile.spr",
        "sprites/ef_linkattacksg_exp.spr","sprites/ef_linkattacksg_sphere01.spr",
        "sprites/ef_linkattacksg_sphere02.spr","sprites/ef_linkattacksg_sphere03.spr"})model(m);
    for(const char* s:{"weapons/linkattacksg-2_1.wav","weapons/linkattacksg-2_2.wav"})sound(s);
    // A map load invalidates all old projectile/field identities.
    g_phOrbs.clear();g_phZones.clear();for(auto& s:g_ph)s=PhPlayer();
}
static FvIdentity PhFx(V3 at,const char* model,float life,float scale,int frames=0,bool loop=false)
{
    size_t before=g_sfFx.size();SfFxSpawn(at,model,nullptr,life);
    if(g_sfFx.size()==before)return FvIdentity();
    SfFx& f=g_sfFx.back();unsigned char* v=Vars(f.edict);
    F<int>(v,SF_EV_RENDERMODE)=5;F<float>(v,SF_EV_RENDERAMT)=255;
    F<float>(v,SF_EV_SCALE)=scale;
    if(frames){f.start=Now();f.fps=30;f.frames=frames;f.loop=loop;}
    return FvId(f.edict);
}
static void PhMove(const FvIdentity& fx,V3 at)
{
    if(FvValid(fx))((void(__cdecl*)(void*,const V3*))(0x11519ec0+g_mpDelta))(Vars(fx.edict),&at);
}
static PhPlayer* PhState(void* weapon)
{
    if(!PhWeapon(weapon))return nullptr;void* owner=TmOwner(weapon);
    int i=owner?SfIndex(owner):0;if(!i || !Alive(owner))return nullptr;
    PhPlayer& s=g_ph[i];
    if(!FvValid(s.owner) || !FvValid(s.weapon) || s.owner.edict!=owner || s.weapon.priv!=weapon){
        s=PhPlayer();s.owner=FvId(owner);s.weapon=TmWeaponId(weapon);
        s.next=Now()+PhMode(weapon,952,30,8,8);s.lastAmmo=F<int>((unsigned char*)weapon,0x168);
    }
    return &s;
}
static bool PhOwns(const FvIdentity& owner,const FvIdentity& weapon)
{
    return FvValid(owner) && FvValid(weapon) && Alive(owner.edict) && PhWeapon(weapon.priv) && TmOwner(weapon.priv)==owner.edict;
}
static bool PhInside(const PhZone& zone,void* enemy)
{
    if(!SfDamageTarget(enemy,zone.owner.edict))return false;
    // Large scenario monsters can intersect the sphere while their center is
    // outside it; test the nearest point on the real collision bounds.
    unsigned char* v=Vars(enemy);V3 lo=Vec((float*)(v+EV_ABSMIN)),hi=Vec((float*)(v+EV_ABSMAX));
    V3 point={(std::max)(lo.x,(std::min)(zone.at.x,hi.x)),
              (std::max)(lo.y,(std::min)(zone.at.y,hi.y)),
              (std::max)(lo.z,(std::min)(zone.at.z,hi.z))};
    return Len(point-zone.at)<=SfProp(zone.weapon.priv,1344,5)*SF_METER && FvSight(zone.at,enemy,zone.owner.edict);
}
static void PhBurst(PhOrb orb)
{
    FvKillFx(orb.effect);
    if(!PhOwns(orb.owner,orb.weapon))return;
    void* w=orb.weapon.priv;float life=SfProp(w,1232,3),radius=SfProp(w,1344,5)*SF_METER;
    // The authored field has radius 123.66, matching the 256-wide opening
    // burst at scale 1. SphereRadius is the damage query, not a mesh scale.
    FvIdentity field=PhFx(orb.at,"models/ef_linkattacksg_field.mdl",life,1.0f);
    if(FvValid(field)){F<int>(Vars(field.edict),SF_EV_RENDERMODE)=2;F<float>(Vars(field.edict),SF_EV_RENDERAMT)=SfProp(w,2072,128);}
    PhFx(orb.at,"sprites/ef_linkattacksg_exp.spr",26.0f/30,1.0f,26);
    // sphere01/02/03 are rectangular texture sheets; never spawn them as billboards.
    SfSound(FvValid(field)?field.edict:orb.owner.edict,"weapons/linkattacksg-2_2.wav");
    PhZone zone={orb.owner,orb.weapon,field,orb.at,Now()+life,Now(),Now()};g_phZones.push_back(zone);
    ForEntitiesNear(orb.at,radius,[&](void* enemy){
        if(!PhInside(zone,enemy))return;
        float damage=PhMode(w,1568,57,2500,5681);DhBlood(enemy,orb.owner.edict,damage);FvDeal(enemy,orb.owner.edict,damage,false,w);
        if(Alive(enemy))FvSlowEnemy(enemy,SfProp(w,1736,.1f),SfProp(w,1792,100),SfProp(w,1848,100)/100.0f);
    });
}
static bool PhRemote(void* weapon)
{
    for(size_t i=0;i<g_phOrbs.size();++i)if(g_phOrbs[i].weapon.priv==weapon && FvValid(g_phOrbs[i].weapon)){
        PhOrb orb=g_phOrbs[i];g_phOrbs.erase(g_phOrbs.begin()+i);PhBurst(orb);return true;
    }
    return false;
}
static void __fastcall PhSecondary(void* weapon,void*)
{
    PhPlayer* s=PhState(weapon);if(!s)return;
    // A new RMB press can detonate the flying round even during launch cooldown.
    if(PhRemote(weapon))return;
    unsigned char* w=(unsigned char*)weapon;
    if(F<int>(w,0x168)<=0 || F<float>(w,0x134)>0 || F<float>(w,0x13c)>0)return;
    void* owner=s->owner.edict;V3 eye=Eye(owner),aim=J1Aim(owner),at=eye+aim*20;
    TraceResult tr={};Trace(eye,at,owner,0,tr);at=Vec(tr.vecEndPos);
    FvIdentity effect=PhFx(at,"sprites/ef_linkattacksg_projectile.spr",5,1.0f,36,true);
    if(!FvValid(effect))return; // Failed creation must not spend special ammo.
    float speed=(std::max)(1.0f,SfProp(w,1176,2000));
    g_phOrbs.push_back({s->owner,s->weapon,effect,at,aim*speed,Now(),Now()+SfProp(w,280,8000)/speed});
    --F<int>(w,0x168);
    // Native clip capacity includes the mode's existing magazine modifiers.
    int cap=((int(__fastcall*)(void*,void*))(*(void***)weapon)[0x2e4/4])(weapon,nullptr);
    if(cap>0)F<int>(w,0x160)=cap;
    F<int>(w,0x174)=0;F<int>(w,0x178)=0;
    // Cancel the pending segmented reload completion when RMB refills the clip.
    F<float>((unsigned char*)PrivateOf(owner),0x174)=0;
    if(g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,7,0);
    SfSound(owner,"weapons/linkattacksg-2_1.wav");
    float cycle=SfProp(w,1120,.75f);ImTimer(w,0x134,cycle);ImTimer(w,0x13c,cycle);ImTimer(w,0x144,1.53f);
    // An immediately blocked launch explodes at the collision point.
    if(tr.flFraction<1)PhRemote(weapon);
}
static void __fastcall PhPostFrame(void* weapon,void* edx)
{
    PhPlayer* s=PhState(weapon);if(!s){g_phPostFrame(weapon,edx);return;}
    unsigned char* v=Vars(s->owner.edict);int& buttons=F<int>(v,SF_EV_BUTTON);
    bool held=(buttons&SF_IN_ATTACK2)!=0,pressed=held&&!s->held;s->held=held;
    if(pressed)PhSecondary(weapon,nullptr);
    // Process RMB once per press; the native held-button path would otherwise
    // detonate and launch repeatedly. Preserve every other input/reload action.
    buttons&=~SF_IN_ATTACK2;
    __try{g_phPostFrame(weapon,edx);}
    __finally{if(held)buttons|=SF_IN_ATTACK2;}
}
static void __fastcall PhPrimary(void* weapon,void* edx)
{
    int clip=F<int>((unsigned char*)weapon,0x160);g_phPrimary(weapon,edx);
    if(F<int>((unsigned char*)weapon,0x160)>=clip)return;
    void* owner=TmOwner(weapon);if(!owner || !Alive(owner))return;
    std::vector<void*> damaged;
    for(const PhZone& zone:g_phZones){
        if(zone.owner.edict!=owner || zone.weapon.priv!=weapon || !PhOwns(zone.owner,zone.weapon) || Now()>=zone.until)continue;
        float radius=SfProp(weapon,1344,5)*SF_METER;
        ForEntitiesNear(zone.at,radius,[&](void* enemy){
            if(!PhInside(zone,enemy) || std::find(damaged.begin(),damaged.end(),enemy)!=damaged.end())return;
            damaged.push_back(enemy);float damage=PhMode(weapon,1904,24,1594,1146);
            DhBlood(enemy,owner,damage);FvDeal(enemy,owner,damage,false,weapon);
        });
    }
}
static void PhotonLauncherFrame()
{
    if(!g_phPrimary)return;float now=Now();
    for(int i=1;i<=32;++i){
        void* owner=SfPlayerAt(i),*weapon=nullptr;
        if(owner && !*(int*)owner && PrivateOf(owner) && Alive(owner))weapon=SfOwnedWeapon(owner,PhWeapon);
        if(!PhWeapon(weapon)){g_ph[i]=PhPlayer();continue;}
        PhPlayer* state=PhState(weapon);if(!state)continue;PhPlayer& s=*state;
        int& ammo=F<int>((unsigned char*)weapon,0x168);int cap=(std::max)(0,(int)SfProp(weapon,840,3));
        ammo=(std::max)(0,(std::min)(ammo,cap));float interval=(std::max)(.01f,PhMode(weapon,952,30,8,8));
        if(ammo>=cap || ammo>s.lastAmmo)s.next=now+interval;
        else if(now>=s.next){int n=(int)((now-s.next)/interval)+1;ammo=(std::min)(cap,ammo+n);s.next+=n*interval;}
        s.lastAmmo=ammo;
    }
    for(size_t i=0;i<g_phOrbs.size();){
        PhOrb& orb=g_phOrbs[i];
        if(!PhOwns(orb.owner,orb.weapon)){FvKillFx(orb.effect);g_phOrbs.erase(g_phOrbs.begin()+i);continue;}
        // Sweep the entire elapsed path, so low frame rates cannot tunnel through walls.
        V3 end=orb.at+orb.velocity*((std::max)(0.0f,(std::min)(now,orb.until)-orb.last));
        TraceResult tr={};Trace(orb.at,end,orb.owner.edict,0,tr);
        orb.at=Vec(tr.vecEndPos);orb.last=now;PhMove(orb.effect,orb.at);
        if(tr.flFraction<1 || tr.fStartSolid || tr.fAllSolid || now>=orb.until){
            PhOrb copy=orb;g_phOrbs.erase(g_phOrbs.begin()+i);PhBurst(copy);
        }else ++i;
    }
    for(size_t i=0;i<g_phZones.size();){
        PhZone& zone=g_phZones[i];
        if(!PhOwns(zone.owner,zone.weapon) || now>=zone.until){FvKillFx(zone.effect);g_phZones.erase(g_phZones.begin()+i);continue;}
        if(FvValid(zone.effect))F<int>(Vars(zone.effect.edict),288)=((int)((now-zone.start)*10))%3; // entvars.skin
        if(now>=zone.nextSlow){
            void* w=zone.weapon.priv;ForEntitiesNear(zone.at,SfProp(w,1344,5)*SF_METER,[&](void* enemy){
                if(PhInside(zone,enemy))FvSlowEnemy(enemy,SfProp(w,1400,.3f),SfProp(w,1456,150),SfProp(w,1512,0)/100.0f);
            });zone.nextSlow=now+.1f;
        }
        ++i;
    }
}
static void FixPhotonLauncher(DWORD delta)
{
    if(g_phPrimary)return;int installed=0;
    for(DWORD address:{0x118770e0UL,0x11876d6cUL}){
        void** vt=(void**)(address+delta);
        if(!Readable(vt,0x2a4) || vt[0x29c/4]!=(void*)(0x10e7f3f0+delta) ||
           vt[0x2a0/4]!=(void*)(0x10e7fbb0+delta) || vt[0x1bc/4]!=(void*)(0x11528830+delta))continue;
        DWORD old;if(!VirtualProtect(vt+0x1bc/4,0xe8,PAGE_READWRITE,&old))continue;
        g_phPrimary=(WeaponFn)vt[0x29c/4];g_phPostFrame=(WeaponFn)vt[0x1bc/4];
        vt[0x29c/4]=(void*)PhPrimary;vt[0x2a0/4]=(void*)PhSecondary;vt[0x1bc/4]=(void*)PhPostFrame;
        VirtualProtect(vt+0x1bc/4,0xe8,old,&old);++installed;
    }
    Log("Photon Launcher: special-ammo recharge, flying/remote-detonated photon spheres, magazine refill and linked primary damage restored on %d tables",installed);
}
