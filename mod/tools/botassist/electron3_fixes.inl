// Electron-III: ordinary fire/counting/deploy survive. The award callback
// and the server completion of tap/held secondary attacks are missing.
static WeaponFn g_elPostFrame=nullptr,g_elSecondary=nullptr;
struct ElPlayer {FvIdentity owner,weapon;bool held=false,charging=false,ready=false;float started=0;};
struct ElField {FvIdentity owner,weapon,effect;V3 at,globesAt[3];FvIdentity globes[3];bool spent[3]={};float start,until,nextTick;};
struct ElMissile {FvIdentity owner,weapon,effect;V3 at,direction;float last,until;};
struct ElVolley {FvIdentity owner,weapon;int left;float next;};
static ElPlayer g_el[33];
static std::vector<ElField> g_elFields;
static std::vector<ElMissile> g_elMissiles;
static std::vector<ElVolley> g_elVolleys;
static bool ElWeapon(void* w)
{
    if(!w || !Readable(w,12))return false;DWORD vt=*(DWORD*)w;
    return vt==0x1187677c+g_mpDelta || vt==0x118763e4+g_mpDelta;
}
static float ElMode(void* w,int off,float p,float z,float s)
{
    return CoopMode()?SfProp(w,off+112,s):(ZombieMode(GameMode()) || GameMode()==MODE_TRAINING)?SfProp(w,off+56,z):SfProp(w,off,p);
}
static bool ElOwns(const FvIdentity& owner,const FvIdentity& weapon)
{
    return FvValid(owner) && FvValid(weapon) && Alive(owner.edict) && ElWeapon(weapon.priv) && TmOwner(weapon.priv)==owner.edict;
}
static bool ElActive(const FvIdentity& owner,const FvIdentity& weapon)
{
    if(!ElOwns(owner,weapon))return false;void* active=nullptr;SfActiveClass(owner.edict,&active);return active==weapon.priv;
}
static void ElPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_elPostFrame)return;
    for(const char* m:{"models/ef_lightningsmg.mdl","sprites/ef_lightningsmg_missile.spr","sprites/ef_lightningsmg_explo.spr"})model(m);
    for(const char* s:{"weapons/lightningsmg-2.wav","weapons/lightningsmg-2_exp.wav",
        "weapons/lightningsmg_idle.wav","weapons/lightningsmg_idle2.wav","weapons/lightningsmg_idle3.wav"})sound(s);
    g_elFields.clear();g_elMissiles.clear();g_elVolleys.clear();for(auto& s:g_el)s=ElPlayer();
}
static void ElCancel(ElPlayer& s)
{
    if(FvValid(s.weapon)){F<float>((unsigned char*)s.weapon.priv,556)=-1;F<float>((unsigned char*)s.weapon.priv,560)=0;}
    s.charging=s.ready=false;
}
static ElPlayer* ElState(void* weapon)
{
    if(!ElWeapon(weapon))return nullptr;void* owner=TmOwner(weapon);int i=owner?SfIndex(owner):0;
    if(!i || !Alive(owner))return nullptr;ElPlayer& s=g_el[i];
    if(!FvValid(s.owner) || !FvValid(s.weapon) || s.owner.edict!=owner || s.weapon.priv!=weapon){
        ElCancel(s);s=ElPlayer();s.owner=FvId(owner);s.weapon=TmWeaponId(weapon);
    }
    return &s;
}
static void __fastcall ElCharge(void* weapon,void*,void*)
{
    // Called by the original primary only after a real shot crosses its native
    // threshold. Deploy already handles the 30-shot paired-character modifier.
    if(!ElWeapon(weapon))return;unsigned char* w=(unsigned char*)weapon;
    int cap=F<int>(w,552);if(cap<=0)cap=(int)SfProp(weapon,2068,3);
    F<int>(w,0x168)=(std::min)(cap,F<int>(w,0x168)+1);
}
static void ElDamage(V3 at,void* owner,void* weapon,int damageOff,float p,float z,float s,float radius,float duration,float speed,float gravity)
{
    ForEntitiesNear(at,radius,[&](void* enemy){
        if(!SfDamageTarget(enemy,owner) || !FvSight(at,enemy,owner))return;
        float damage=ElMode(weapon,damageOff,p,z,s);DhBlood(enemy,owner,damage);FvDeal(enemy,owner,damage,false,weapon);
        if(Alive(enemy))FvSlowEnemy(enemy,duration,speed,gravity/100.0f);
    });
}
static void ElExplosion(V3 at,const FvIdentity& owner,const FvIdentity& weapon,bool missile)
{
    if(!ElOwns(owner,weapon))return;void* w=weapon.priv;
    FvIdentity fx=PhFx(at,"sprites/ef_lightningsmg_explo.spr",.5f,SfProp(w,3356,1.5f),15);
    if(FvValid(fx))F<float>(Vars(fx.edict),SF_EV_RENDERAMT)=SfProp(w,3300,200);
    SfSound(FvValid(fx)?fx.edict:owner.edict,"weapons/lightningsmg-2_exp.wav");
    if(missile)ElDamage(at,owner.edict,w,4532,25,1800,350,ElMode(w,3972,2,3,4)*SF_METER,
        SfProp(w,4812,1),SfProp(w,4700,150),SfProp(w,4756,0));
    else ElDamage(at,owner.edict,w,2404,25,1800,350,SfProp(w,2572,3)*SF_METER,
        SfProp(w,2628,1),SfProp(w,3580,100),SfProp(w,3636,100));
}
static V3 ElGlobePosition(const ElField& f,int i,float now)
{
    float angle=((now-f.start)*SfProp(f.weapon.priv,3188,250)+120*i)/RAD;
    float radius=SfProp(f.weapon.priv,2908,6)*SF_METER;
    return f.at+V3{cosf(angle)*radius,sinf(angle)*radius,64};
}
static bool ElMakeField(const FvIdentity& owner,const FvIdentity& weapon,bool orbit)
{
    V3 at=Origin(owner.edict),floor;if(TmFloor(at+V3{0,0,8},owner.edict,floor))at=floor;
    float life=SfProp(weapon.priv,2852,6);
    FvIdentity fx=PhFx(at,"models/ef_lightningsmg.mdl",life,SfProp(weapon.priv,3020,1.25f));
    if(!FvValid(fx))return false;
    F<float>(Vars(fx.edict),SF_EV_RENDERAMT)=SfProp(weapon.priv,2964,100);
    // Studio models use normalized 0..255 animation frames, unlike sprites.
    for(auto& f:g_sfFx)if(f.edict==fx.edict){f.start=Now();f.fps=256*SfProp(weapon.priv,3076,.33f);f.frames=256;f.loop=true;break;}
    ElField field={};field.owner=owner;field.weapon=weapon;field.effect=fx;field.at=at;
    field.start=Now();field.until=Now()+life;field.nextTick=Now();
    int count=(std::max)(0,(std::min)(3,(int)SfProp(weapon.priv,3132,3)));
    for(int i=0;i<3;++i){
        field.spent[i]=!orbit || i>=count;
        if(field.spent[i])continue;
        field.globesAt[i]=ElGlobePosition(field,i,Now());
        field.globes[i]=PhFx(field.globesAt[i],"sprites/ef_lightningsmg_missile.spr",life,SfProp(weapon.priv,3412,.3f),10,true);
        if(FvValid(field.globes[i]))F<float>(Vars(field.globes[i].edict),SF_EV_RENDERAMT)=SfProp(weapon.priv,3244,200);
    }
    g_elFields.push_back(field);return true;
}
static bool ElRelease(ElPlayer& s)
{
    void* w=s.weapon.priv;bool aimed=Now()-s.started>=SfProp(w,2180,.5f);
    if(F<int>((unsigned char*)w,0x168)<=0 || !ElMakeField(s.owner,s.weapon,!aimed)){ElCancel(s);return false;}
    --F<int>((unsigned char*)w,0x168);ElCancel(s);
    if(g_sendWeaponAnim)g_sendWeaponAnim(w,nullptr,aimed?9:7,0);
    SfSound(s.owner.edict,"weapons/lightningsmg-2.wav");
    if(aimed)g_elVolleys.push_back({s.owner,s.weapon,(std::max)(1,(std::min)(3,(int)SfProp(w,3132,3))),Now()});
    float cycle=SfProp(w,2124,.7f);ImTimer(w,0x134,cycle);ImTimer(w,0x13c,cycle);ImTimer(w,0x144,aimed?.87f:.5f);
    return true;
}
static void __fastcall ElSecondary(void* weapon,void* edx)
{
    ElPlayer* s=ElState(weapon);if(!s || s->charging)return;unsigned char* w=(unsigned char*)weapon;
    if(F<int>(w,0x168)<=0 || F<int>(w,0x174) || F<float>(w,0x134)>0 || F<float>(w,0x13c)>0)return;
    g_elSecondary(weapon,edx);s->charging=true;s->ready=false;s->started=Now();
}
static void __fastcall ElPostFrame(void* weapon,void* edx)
{
    ElPlayer* s=ElState(weapon);if(!s){g_elPostFrame(weapon,edx);return;}
    int& buttons=F<int>(Vars(s->owner.edict),SF_EV_BUTTON);bool held=(buttons&SF_IN_ATTACK2)!=0;
    s->held=held;
    if(held&&!s->charging)ElSecondary(weapon,nullptr);
    bool wasCharging=s->charging;
    if(s->charging){
        if(!held)ElRelease(*s);
        else{
            ImTimer(weapon,0x134,.05f);ImTimer(weapon,0x144,1);
            if(!s->ready && Now()-s->started>=SfProp(weapon,2180,.5f)){
                s->ready=true;if(g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,8,0);
            }
        }
    }
    int mask=SF_IN_ATTACK2|((held||wasCharging)?(1|8192):0);
    auto masked=RepairMaskButtons(s->owner.priv,false,mask);
    __try{g_elPostFrame(weapon,edx);}
    __finally{RepairRestoreButtons(masked);}
}
static float ElDot(V3 a,V3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static V3 ElTurn(V3 from,V3 to,float degrees)
{
    float length=Len(to);if(length<.001f)return from;to=to*(1/length);
    float dot=(std::max)(-1.0f,(std::min)(1.0f,ElDot(from,to))),angle=acosf(dot);
    if(angle<=degrees/RAD || angle<.001f)return to;
    V3 axis=to-from*dot;length=Len(axis);
    if(length<.001f){axis=fabsf(from.z)<.9f?V3{-from.y,from.x,0}:V3{1,0,0};length=Len(axis);}
    axis=axis*(1/length);float step=degrees/RAD;
    return from*cosf(step)+axis*sinf(step);
}
static void ElLaunch(const ElVolley& volley)
{
    void* w=volley.weapon.priv,*owner=volley.owner.edict;V3 direction=J1Aim(owner),eye=Eye(owner),at=eye+direction*SfProp(w,4868,15);
    TraceResult tr={};Trace(eye,at,owner,0,tr);at=Vec(tr.vecEndPos);
    if(tr.flFraction<1){ElExplosion(at,volley.owner,volley.weapon,true);return;}
    float life=SfProp(w,3804,3);FvIdentity fx=PhFx(at,"sprites/ef_lightningsmg_missile.spr",life,SfProp(w,3412,.3f),10,true);
    if(FvValid(fx))g_elMissiles.push_back({volley.owner,volley.weapon,fx,at,direction,Now(),Now()+life});
}
static void ElClearField(const ElField& f)
{
    FvKillFx(f.effect);for(const auto& globe:f.globes)FvKillFx(globe);
}
static void ElFrame()
{
    if(!g_elPostFrame)return;float now=Now();
    for(auto& s:g_el)if(s.owner.edict && !ElActive(s.owner,s.weapon)){ElCancel(s);s=ElPlayer();}
    for(size_t i=0;i<g_elVolleys.size();){
        ElVolley& v=g_elVolleys[i];
        if(!ElActive(v.owner,v.weapon)){g_elVolleys.erase(g_elVolleys.begin()+i);continue;}
        if(now<v.next){++i;continue;}ElLaunch(v);--v.left;
        if(!v.left)g_elVolleys.erase(g_elVolleys.begin()+i);
        else{v.next=now+(std::max)(.01f,SfProp(v.weapon.priv,3748,.3f));++i;}
    }
    for(size_t i=0;i<g_elFields.size();){
        ElField& f=g_elFields[i];
        if(!ElOwns(f.owner,f.weapon) || now>=f.until){ElClearField(f);g_elFields.erase(g_elFields.begin()+i);continue;}
        void* w=f.weapon.priv;
        if(FvValid(f.effect))F<float>(Vars(f.effect.edict),SF_EV_RENDERAMT)=SfProp(w,2964,100)*(std::min)(1.0f,(f.until-now)/(std::max)(.01f,SfProp(w,3524,1.25f)));
        if(now>=f.nextTick){
            ElDamage(f.at,f.owner.edict,w,2236,9,300,45,SfProp(w,2908,6)*SF_METER,
                SfProp(w,2684,.3f),SfProp(w,2740,150),SfProp(w,2796,0));
            f.nextTick=now+(std::max)(.01f,SfProp(w,2684,.3f));
        }
        for(int k=0;k<3;++k)if(!f.spent[k]){
            V3 at=ElGlobePosition(f,k,now);TraceResult tr={};Trace(f.globesAt[k],at,f.owner.edict,0,tr);
            f.globesAt[k]=at;PhMove(f.globes[k],at);
            if(tr.flFraction<1 && tr.pHit && SfDamageTarget(tr.pHit,f.owner.edict)){
                f.spent[k]=true;FvKillFx(f.globes[k]);ElExplosion(Vec(tr.vecEndPos),f.owner,f.weapon,false);
            }
        }
        ++i;
    }
    for(size_t i=0;i<g_elMissiles.size();){
        ElMissile& m=g_elMissiles[i];
        if(!ElOwns(m.owner,m.weapon)){FvKillFx(m.effect);g_elMissiles.erase(g_elMissiles.begin()+i);continue;}
        void* w=m.weapon.priv;float dt=(std::max)(0.0f,(std::min)(now,m.until)-m.last);
        float nearest=ElMode(w,4308,3,4,5)*SF_METER;void* target=nullptr;
        ForEntitiesNear(m.at,nearest,[&](void* enemy){
            float distance=Len(Center(enemy)-m.at);
            if(distance<nearest && SfEnemy(enemy,m.owner.edict) && FvSight(m.at,enemy,m.owner.edict)){nearest=distance;target=enemy;}
        });
        if(target)m.direction=ElTurn(m.direction,Center(target)-m.at,SfProp(w,4476,360)*dt);
        float speed=SfProp(w,target?3916:3860,1000);V3 end=m.at+m.direction*(speed*dt);
        TraceResult tr={};Trace(m.at,end,m.owner.edict,0,tr);m.at=Vec(tr.vecEndPos);m.last=now;PhMove(m.effect,m.at);
        bool close=target && Len(Center(target)-m.at)<=ElMode(w,4140,1,1,1)*SF_METER;
        if(tr.flFraction<1 || tr.fStartSolid || tr.fAllSolid || close || now>=m.until){
            ElMissile copy=m;g_elMissiles.erase(g_elMissiles.begin()+i);FvKillFx(copy.effect);ElExplosion(copy.at,copy.owner,copy.weapon,true);
        }else ++i;
    }
}
static void FixElectronIII(DWORD delta)
{
    if(g_elPostFrame)return;int installed=0;
    for(DWORD address:{0x1187677cUL,0x118763e4UL}){
        void** vt=(void**)(address+delta);
        if(!Readable(vt,0x2a4) || vt[0x29c/4]!=(void*)(0x10e7b140+delta) || vt[0x2a0/4]!=(void*)(0x10e7b200+delta) ||
           vt[0x1bc/4]!=(void*)(0x10b6e160+delta) || vt[0x288/4]!=(void*)(0x10657840+delta))continue;
        DWORD old;if(!VirtualProtect(vt+0x1bc/4,0xe8,PAGE_READWRITE,&old))continue;
        g_elPostFrame=(WeaponFn)vt[0x1bc/4];g_elSecondary=(WeaponFn)vt[0x2a0/4];
        vt[0x1bc/4]=(void*)ElPostFrame;vt[0x288/4]=(void*)ElCharge;vt[0x2a0/4]=(void*)ElSecondary;
        VirtualProtect(vt+0x1bc/4,0xe8,old,&old);++installed;
    }
    Log("Electron-III: native shot-count SP award, tap lightning field/orbiting globes and charged homing volley restored on %d tables",installed);
}

// Give RMB priority in client prediction, including remote clients.
static WeaponFn g_elClientPost;
static DWORD g_elClientDelta;
static void __fastcall ElClientPost(void* weapon,void* edx)
{
    auto p=F<unsigned char*>((unsigned char*)weapon,0xd0);
    int mask=(RepairPredictedButtons(weapon)&SF_IN_ATTACK2)?1:0;
    auto masked=RepairMaskButtons(p,true,mask);
    __try{g_elClientPost(weapon,edx);}__finally{RepairRestoreButtons(masked);}
}
static void FixElectronIIIClient(HMODULE client)
{
    DWORD delta=(DWORD)client-0x1900000;
    if(g_elClientPost&&g_elClientDelta==delta)return;
    for(DWORD address:{0x301cee4UL,0x301cb4cUL}){
        auto vt=(void**)(address+delta);
        if(!Readable(vt,169*4)||vt[111]!=(void*)(0x21bd310+delta)||vt[167]!=(void*)(0x21bd150+delta)||vt[168]!=(void*)(0x21bd220+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,4,PAGE_READWRITE,&old))continue;
        g_elClientDelta=delta;g_elClientPost=(WeaponFn)vt[111];vt[111]=(void*)ElClientPost;
        VirtualProtect(vt+111,4,old,&old);
    }
}
