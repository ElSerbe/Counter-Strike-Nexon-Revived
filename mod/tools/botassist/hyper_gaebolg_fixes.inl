// Hyper Gaebolg / Black Dragon: native primary consumes ammunition and emits
// its event, but omits the spear; secondary only starts charging; reload is
// empty. Values and timing are SPEARGUNEX_prop, shared by the 17th variant.
static WeaponFn g_ghPrimary=nullptr,g_ghSecondary=nullptr,g_ghPostFrame=nullptr;
static int g_ghTrail=0;
struct GhPlayer {FvIdentity owner,weapon;bool held=false,charging=false,ready=false,loop=false;float started=0,reloadAt=0;};
struct GhSpear {FvIdentity owner,weapon,effect,target;V3 at,direction,offset;int charge=0;bool stuck=false;float last,until,explodeAt=0,hookUntil=0;};
static GhPlayer g_gh[33];
static std::vector<GhSpear> g_ghSpears;
static bool GhWeapon(void* w)
{
    if(!w || !Readable(w,12))return false;DWORD vt=*(DWORD*)w;
    return vt==0x118a5ec8+g_mpDelta || vt==0x118a5b58+g_mpDelta || vt==0x118a69a4+g_mpDelta || vt==0x118a665c+g_mpDelta;
}
static bool GhOwns(const FvIdentity& owner,const FvIdentity& weapon)
{
    return FvValid(owner) && FvValid(weapon) && Alive(owner.edict) && GhWeapon(weapon.priv) && TmOwner(weapon.priv)==owner.edict;
}
static bool GhActive(const FvIdentity& owner,const FvIdentity& weapon)
{
    if(!GhOwns(owner,weapon))return false;void* active=nullptr;SfActiveClass(owner.edict,&active);return active==weapon.priv;
}
static void GhPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_ghPrimary)return;
    for(const char* m:{"models/speargunex_spear.mdl","models/speargunex_spear2.mdl","sprites/ef_speargun_explo.spr"})model(m);
    g_ghTrail=model("sprites/smoke.spr");
    for(const char* s:{"weapons/speargunex_exp.wav","weapons/speargunex_exp2.wav","weapons/speargunex-2.wav","weapons/speargunex_charge_shoot.wav",
        "weapons/speargunex_charge_start.wav","weapons/speargunex_reload.wav",
        "weapons/speargun_stone1.wav","weapons/speargun_stone2.wav"})sound(s);
    g_ghSpears.clear();for(auto& s:g_gh)s=GhPlayer();
}
static void GhCancel(GhPlayer& s)
{
    if(FvValid(s.weapon)){
        unsigned char* w=(unsigned char*)s.weapon.priv;F<float>(w,544)=0;F<float>(w,556)=-1;F<float>(w,560)=-1;
        if(s.charging){ImTimer(w,0x134,0);ImTimer(w,0x13c,0);}
    }
    s.charging=s.ready=s.loop=false;s.reloadAt=0;
}
static GhPlayer* GhState(void* weapon)
{
    if(!GhWeapon(weapon))return nullptr;void* owner=TmOwner(weapon);int i=owner?SfIndex(owner):0;if(!i || !Alive(owner))return nullptr;
    GhPlayer& s=g_gh[i];if(!FvValid(s.owner) || !FvValid(s.weapon) || s.owner.edict!=owner || s.weapon.priv!=weapon){
        GhCancel(s);s=GhPlayer();s.owner=FvId(owner);s.weapon=TmWeaponId(weapon);
    }
    return &s;
}
static void GhRecock(GhPlayer& s)
{
    if(!GhActive(s.owner,s.weapon) || s.charging)return;
    // The shipped JSON maxClip is 150 for both variants. Their single-shot
    // appearance is a recocking animation, not a one-round magazine reload.
    // Never invoke DefaultReload here: it would move reserve ammo into the
    // 150-round clip on completion. This must also play after the final bolt.
    if(g_sendWeaponAnim)g_sendWeaponAnim(s.weapon.priv,nullptr,2,0);
    ImTimer(s.weapon.priv,0x144,SfProp(s.weapon.priv,1064,1.4f));
}
static void GhDirect(GhSpear& p,TraceResult& tr)
{
    if(!tr.pHit || !SfDamageTarget(tr.pHit,p.owner.edict))return;void* victim=PrivateOf(tr.pHit);if(!victim)return;
    int off=p.charge==2?4424:p.charge==1?3528:112;
    float damage=ElMode(p.weapon.priv,off,p.charge==2?110:p.charge==1?100:95,p.charge==2?5000:p.charge==1?3000:2500,p.charge==2?18000:p.charge==1?16500:13500);
    if(SfObstacle(tr.pHit,p.owner.edict)){SfHurt(tr.pHit,p.owner.edict,damage,2);return;}
    ((void(__cdecl*)())(0x11523bc0+g_mpDelta))();
    typedef int(__fastcall* NativeTraceFn)(void*,void*,void*,float,V3,TraceResult*,int,int);
    ((NativeTraceFn)(0x10c25980+g_mpDelta))(victim,nullptr,Vars(p.owner.edict),damage,p.direction,&tr,0x1002,0);
    ((int(__cdecl*)(void*,void*))(0x11522ae0+g_mpDelta))(Vars(p.owner.edict),Vars(p.owner.edict));
}
static void GhExplosion(const GhSpear& p)
{
    if(!GhOwns(p.owner,p.weapon))return;void* w=p.weapon.priv;bool full=p.charge==2;
    float radius=SfProp(w,full?4592:p.charge?3696:2464,full?4:p.charge?2.5f:3)*SF_METER;
    float scale=p.charge?SfProp(w,full?4648:3752,full?1.6f:.9f):1.0f;
    // 20-frame DDS explosion sprite, not the viewmodel's effect texture sheet.
    PhFx(p.at,"sprites/ef_speargun_explo.spr",20.0f/30,scale,20);
    SfSound(FvValid(p.effect)?p.effect.edict:p.owner.edict,p.charge?"weapons/speargunex_exp2.wav":"weapons/speargunex_exp.wav");
    int off=full?4704:p.charge?3808:280;
    float damage=ElMode(w,off,full?40:p.charge?20:25,full?5000:p.charge?2500:1000,full?6500:p.charge?5000:2000);
    ForEntitiesNear(p.at,radius,[&](void* enemy){
        if(!SfDamageTarget(enemy,p.owner.edict) || !FvSight(p.at,enemy,p.owner.edict))return;
        DhBlood(enemy,p.owner.edict,damage);FvDeal(enemy,p.owner.edict,damage,false,w);
        if(Alive(enemy) && p.charge)SfKnock(enemy,p.at,SfProp(w,full?4928:4032,full?2000:1500),SfProp(w,full?4984:4088,200));
    });
}
static void GhTrail(const GhSpear& p,V3 from,V3 to)
{
    if(g_ghTrail<=0 || Len(to-from)<.1f || !g_MessageBegin || !g_WriteByte || !g_WriteShort || !g_WriteCoord || !g_MessageEnd)return;
    void* w=p.weapon.priv;int c=p.charge==2?5040:p.charge?4144:1904;
    float width=SfProp(w,p.charge==2?5264:p.charge?4368:1848,p.charge==2?5:p.charge?1:3.5f);
    g_MessageBegin(0,23,nullptr,nullptr);g_WriteByte(0);
    g_WriteCoord(from.x);g_WriteCoord(from.y);g_WriteCoord(from.z);g_WriteCoord(to.x);g_WriteCoord(to.y);g_WriteCoord(to.z);
    g_WriteShort(g_ghTrail);g_WriteByte(0);g_WriteByte(20);g_WriteByte(4);g_WriteByte((int)(width*10));g_WriteByte(0);
    g_WriteByte((int)SfProp(w,c,p.charge?255:50));g_WriteByte((int)SfProp(w,c+56,p.charge?85:185));g_WriteByte((int)SfProp(w,c+112,p.charge?50:200));
    g_WriteByte((int)SfProp(w,p.charge==2?5208:p.charge?4312:2072,p.charge==2?150:p.charge?100:200));g_WriteByte(20);g_MessageEnd();
}
static V3 GhGuidance(void* owner,void* w,V3 direction)
{
    if(!ZombieMode(GameMode()) && GameMode()!=MODE_TRAINING)return direction;
    V3 eye=Eye(owner);float best=cosf(SfProp(w,56,7)/RAD);void* target=nullptr;
    ForEntitiesNear(eye,SfProp(w,2408,2000)*SfProp(w,2128,4),[&](void* enemy){
        if(!SfEnemy(enemy,owner) || !FvSight(eye,enemy,owner))return;V3 d=Center(enemy)-eye;float l=Len(d);if(l<.01f)return;d=d*(1/l);
        float dot=ElDot(direction,d);if(dot>best){best=dot;target=enemy;}
    });
    if(!target)return direction;V3 d=Center(target)-eye;return d*(1/Len(d));
}
static void GhLaunch(GhPlayer& s,int charge)
{
    if(!GhActive(s.owner,s.weapon))return;void* w=s.weapon.priv;V3 aim=J1Aim(s.owner.edict);if(!charge)aim=GhGuidance(s.owner.edict,w,aim);
    GhSpear p={};p.owner=s.owner;p.weapon=s.weapon;p.at=Eye(s.owner.edict);p.direction=aim;p.charge=charge;p.last=Now();p.until=Now()+SfProp(w,charge?3360:2128,4);
    p.effect=VdEffect(p.at,charge?"models/speargunex_spear2.mdl":"models/speargunex_spear.mdl",p.until-Now()+1,1,aim,false);
    // Collision/damage must survive a cosmetic entity allocation failure.
    g_ghSpears.push_back(p);
}
static void __fastcall GhPrimary(void* weapon,void* edx)
{
    GhPlayer* s=GhState(weapon);if(!s || s->charging || s->reloadAt>0)return;unsigned char* w=(unsigned char*)weapon;
    int before=F<int>(w,0x160);g_ghPrimary(weapon,edx);
    if(before>0 && F<int>(w,0x160)<before){
        // The native event already plays shoot1 immediately. ShootTime marks
        // the transition into recocking; delaying the projectile by it desyncs
        // the bolt from both the muzzle animation and the player's aim.
        F<float>(w,544)=0;GhLaunch(*s,0);
        s->reloadAt=Now()+SfProp(w,952,.42f);
    }
}
static void __fastcall GhSecondary(void* weapon,void* edx)
{
    GhPlayer* s=GhState(weapon);if(!s || s->charging || s->reloadAt>0)return;unsigned char* w=(unsigned char*)weapon;
    if(F<int>(w,0x160)<=0 || F<int>(w,0x174) || F<float>(w,0x134)>0 || F<float>(w,0x13c)>0)return;
    g_ghSecondary(weapon,edx);s->charging=true;s->started=Now();s->loop=s->ready=false;
}
static void GhRelease(GhPlayer& s)
{
    void* weapon=s.weapon.priv;unsigned char* w=(unsigned char*)weapon;if(F<int>(w,0x160)<=0){GhCancel(s);return;}
    int charge=Now()-s.started>=SfProp(w,3304,1.8f)?2:1;
    --F<int>(w,0x160);F<float>(w,556)=-1;F<float>(w,560)=-1;s.charging=s.ready=s.loop=false;
    if(g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,10,0);
    SfSound(s.owner.edict,"weapons/speargunex-2.wav");
    GhLaunch(s,charge);s.reloadAt=Now()+SfProp(w,952,.42f);
    float cycle=SfProp(w,1008,1.87f);ImTimer(w,0x134,cycle);ImTimer(w,0x13c,cycle);ImTimer(w,0x144,cycle);
}
static void __fastcall GhPostFrame(void* weapon,void* edx)
{
    GhPlayer* s=GhState(weapon);if(!s){g_ghPostFrame(weapon,edx);return;}
    int& buttons=F<int>(Vars(s->owner.edict),SF_EV_BUTTON);bool held=(buttons&SF_IN_ATTACK2)!=0;
    bool pressed=held&&!s->held;s->held=held;if(pressed)GhSecondary(weapon,nullptr);
    if(s->charging){
        float elapsed=Now()-s->started;
        if(!held && elapsed>=SfProp(weapon,3248,.6f))GhRelease(*s);
        else{
            if(elapsed>=SfProp(weapon,3304,1.8f)){
                if(!s->ready){s->ready=true;s->loop=false;F<float>((unsigned char*)weapon,560)=Now()+16.0f/30;if(g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,8,0);}
                else if(!s->loop && Now()>=F<float>((unsigned char*)weapon,560)){s->loop=true;if(g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,9,0);}
            }else if(!s->loop && elapsed>=.5f){s->loop=true;if(g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,7,0);}
            ImTimer(weapon,0x134,.05f);ImTimer(weapon,0x144,1);
        }
    }
    // Generic PostFrame still owns empty-click/reload completion/idle. Mask
    // charge input so holding RMB cannot retrigger it or fire a primary shot.
    int mask=s->charging?(SF_IN_ATTACK2|1|8192):SF_IN_ATTACK2,saved=buttons&mask;buttons&=~mask;
    __try{g_ghPostFrame(weapon,edx);}__finally{buttons=(buttons&~mask)|saved;}
}
static void GhFrame()
{
    if(!g_ghPrimary)return;float now=Now();
    for(auto& s:g_gh)if(s.owner.edict){
        if(!GhActive(s.owner,s.weapon)){GhCancel(s);s=GhPlayer();continue;}
        if(s.reloadAt>0 && now>=s.reloadAt){s.reloadAt=0;GhRecock(s);}
    }
    for(size_t i=0;i<g_ghSpears.size();){
        GhSpear& p=g_ghSpears[i];bool remove=false;
        if(!GhOwns(p.owner,p.weapon))remove=true;
        else if(p.stuck){
            if(FvValid(p.target)){
                p.at=Center(p.target.edict)+p.offset;PhMove(p.effect,p.at);
                if(Alive(p.target.edict) && !SfBoss(p.target.edict) && now<p.hookUntil){
                    void* w=p.weapon.priv;bool coop=CoopMode();float side=SfProp(w,coop?2968:2744,coop?800:650),up=SfProp(w,coop?3024:2800,coop?75:50);
                    F<V3>(Vars(p.target.edict),EV_VELOCITY)=p.direction*side+V3{0,0,up};
                }
            }
            if(now>=p.explodeAt){GhExplosion(p);remove=true;}
        }else{
            float dt=(std::max)(0.0f,(std::min)(now,p.until)-p.last);V3 end=p.at+p.direction*(SfProp(p.weapon.priv,p.charge?3472:2408,p.charge?1000:2000)*dt);
            TraceResult tr={};Trace(p.at,end,p.owner.edict,0,tr);
            // Charged projectile has a 10-unit radius. Offset rays preserve
            // the real contact trace/hitgroup without the 32-unit duck hull.
            if(p.charge){
                float size=SfProp(p.weapon.priv,3416,10);V3 side={-p.direction.y,p.direction.x,0};float l=Len(side);side=l>.001f?side*(1/l):V3{1,0,0};
                V3 up={p.direction.y*side.z-p.direction.z*side.y,p.direction.z*side.x-p.direction.x*side.z,p.direction.x*side.y-p.direction.y*side.x};
                for(V3 offset:{side*size,side*(-size),up*size,up*(-size)}){TraceResult r={};Trace(p.at+offset,end+offset,p.owner.edict,0,r);if(r.flFraction<tr.flFraction)tr=r;}
            }
            V3 from=p.at;p.at=Vec(tr.vecEndPos);p.last=now;PhMove(p.effect,p.at);GhTrail(p,from,p.at);
            if(tr.flFraction<1 || tr.fStartSolid || tr.fAllSolid){
                GhDirect(p,tr);
                if(p.charge){GhExplosion(p);remove=true;}
                else{
                    p.stuck=true;p.explodeAt=now+SfProp(p.weapon.priv,2184,.8f);
                    if(tr.pHit && SfEnemy(tr.pHit,p.owner.edict)){
                        p.target=FvId(tr.pHit);p.offset=p.at-Center(tr.pHit);
                        p.hookUntil=now+ElMode(p.weapon.priv,2240,0,.5f,.5f);
                    }else SfSound(FvValid(p.effect)?p.effect.edict:p.owner.edict,"weapons/speargun_stone1.wav");
                }
            }else if(now>=p.until)remove=true;
        }
        if(remove){FvKillFx(p.effect);g_ghSpears.erase(g_ghSpears.begin()+i);}else ++i;
    }
}
static void FixHyperGaebolg(DWORD delta)
{
    if(g_ghPrimary)return;int installed=0;
    for(DWORD address:{0x118a5ec8UL,0x118a5b58UL,0x118a69a4UL,0x118a665cUL}){
        void** vt=(void**)(address+delta);
        if(!Readable(vt,0x2ac) || vt[0x29c/4]!=(void*)(0x10f77c50+delta) || vt[0x2a0/4]!=(void*)(0x10f77e90+delta) ||
           vt[0x1bc/4]!=(void*)(0x10b6e160+delta) || vt[0x2a4/4]!=(void*)(0x10657440+delta))continue;
        DWORD old;if(!VirtualProtect(vt+0x1bc/4,0xec,PAGE_READWRITE,&old))continue;
        g_ghPrimary=(WeaponFn)vt[0x29c/4];g_ghSecondary=(WeaponFn)vt[0x2a0/4];g_ghPostFrame=(WeaponFn)vt[0x1bc/4];
        vt[0x29c/4]=(void*)GhPrimary;vt[0x2a0/4]=(void*)GhSecondary;vt[0x1bc/4]=(void*)GhPostFrame;
        VirtualProtect(vt+0x1bc/4,0xec,old,&old);++installed;
    }
    Log("Hyper Gaebolg / Black Dragon: normal spear, charge/release Hyper Shot, mode damage, explosions and post-shot recock restored on %d tables",installed);
}
