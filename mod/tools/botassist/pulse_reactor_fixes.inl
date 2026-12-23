// Pulse Reactor: preserve native ammo conversion, cooldowns and C-mode event.
// The shipped server omits Pulse Nova's event/hits and Pulse Blast's hits.
static void CgSettingsOn(void* weapon,bool on); // custom_guns_game.inl
static WeaponFn g_prSecondary=nullptr,g_prReload=nullptr,g_prPostFrame=nullptr;
struct PrPlayer { FvIdentity owner,weapon; float next=0; int gauge=0; };
static PrPlayer g_pr[33];
static bool PulseReactorWeapon(void* w)
{
    if(!w||!Readable(w,12))return false;DWORD vt=*(DWORD*)w;
    return vt==0x11816848+g_mpDelta||vt==0x11816414+g_mpDelta;
}
static PrPlayer* PrState(void* w)
{
    if(!PulseReactorWeapon(w))return nullptr;void* owner=TmOwner(w);int i=owner?SfIndex(owner):0;
    if(!i||!Alive(owner))return nullptr;PrPlayer& s=g_pr[i];
    if(!FvValid(s.owner)||!FvValid(s.weapon)||s.owner.edict!=owner||s.weapon.priv!=w){
        s=PrPlayer();s.owner=FvId(owner);s.weapon=TmWeaponId(w);s.next=Now();
    }
    return &s;
}
static bool PrMoving(void* owner)
{
    V3 v=F<V3>(Vars(owner),EV_VELOCITY);return v.x*v.x+v.y*v.y>25;
}
static void PrUpdate(PrPlayer& s,void* w)
{
    float now=Now(),interval=(std::max)(.01f,SfProp(w,1400,.12f));
    if(now<s.next)return;
    int steps=(std::min)(100,1+(int)((now-s.next)/interval));s.next=now+interval;
    bool firing=(F<int>(Vars(s.owner.edict),SF_EV_BUTTON)&SF_IN_ATTACK2)&&F<int>((unsigned char*)w,0x168)>0;
    int change=firing&&PrMoving(s.owner.edict)?steps:-steps;
    s.gauge=(std::max)(0,(std::min)((int)SfProp(w,1512,10),s.gauge+change));
    F<int>((unsigned char*)w,536)=s.gauge;
}
static void PrShape(void* w,int gauge,float& radius,float& halfAngle)
{
    int variant=TmVariant(w);float base=SfProp(w,1568,16);
    radius=(std::max)(0.0f,base-(variant==2?0:SfProp(w,variant==1?1792:1736,variant==1?.6f:1)*gauge))*SF_METER;
    halfAngle=(std::min)(180.0f,SfProp(w,variant==1?1680:1624,variant==1?35:30)+SfProp(w,1848,33)*gauge);
}
static void PrNovaEvent(void* owner,int gauge)
{
    PlaybackEventFn fn=*(PlaybackEventFn*)(MP_PLAYBACK_EVENT+g_mpDelta);
    unsigned short ev=*(unsigned short*)(0x11f0dea4+g_mpDelta);float zero[3]={};
    // Neither native secondary (server nor prediction) emits this event.
    // Include the local client; bparam2=1 selects the authored Nova renderer.
    if(fn&&ev)fn(0,owner,ev,0,zero,zero,0,0,0,gauge,0,1);
}
static void PrHit(void* w,void* owner,bool blast,int gauge)
{
    float radius,halfAngle=180;V3 at=Origin(owner),eye=Eye(owner),aim=J1Aim(owner);
    if(blast)radius=SfProp(w,2688,6)*SF_METER;else PrShape(w,gauge,radius,halfAngle);
    aim.z=0;float length=Len(aim);aim=length>.001f?aim*(1/length):V3{1,0,0};
    int variant=TmVariant(w);
    float damage=blast?PhMode(w,2744,33,1820,7070):PhMode(w,variant==2?2072:1904,4,variant==2?636:604,variant==2?1753:1670);
    ForEntitiesNear(at,radius,[&](void* enemy){
        if(!SfDamageTarget(enemy,owner)||!RvInRadius(enemy,at,radius)||!FvSight(eye,enemy,owner))return;
        V3 d=Center(enemy)-at;d.z=0;float distance=Len(d);
        if(!blast&&distance>.001f&&(d.x*aim.x+d.y*aim.y)/distance<cosf(halfAngle/RAD))return;
        if(blast){
            float up=PhMode(w,2912,0,200,150),side=PhMode(w,2968,0,1300,800);
            if(side>0||up>0)SfKnock(enemy,at,side,up);
        }else{
            unsigned char* pev=Vars(enemy);int flags=F<int>(pev,EV_FLAGS);
            V3 velocity=F<V3>(pev,EV_VELOCITY);
            int off=(flags&2)?2408:(flags&SF_FL_ONGROUND)?2240:(velocity.x*aim.x+velocity.y*aim.y>0)?2352:2296;
            float force=SfProp(w,off,off==2408?200:off==2240?500:off==2352?450:350);
            // Nova pushes horizontally without erasing an enemy's vertical motion.
            SfKnock(enemy,at,force,0);
            unsigned char* p=(unsigned char*)PrivateOf(enemy);
            if((flags&FL_CLIENT)&&p&&Readable(p,0xc90))F<float>(p,0xc8c)=SfProp(w,2464,.7f);
        }
        DhBlood(enemy,owner,damage);FvDeal(enemy,owner,damage,false,w);
    });
}
static void __fastcall PrSecondary(void* w,void* edx)
{
    PrPlayer* s=PrState(w);int before=F<int>((unsigned char*)w,0x168);
    g_prSecondary(w,edx);
    if(!s||F<int>((unsigned char*)w,0x168)>=before)return;
    PrNovaEvent(s->owner.edict,s->gauge);PrHit(w,s->owner.edict,false,s->gauge);
}
static void __fastcall PrReload(void* w,void* edx)
{
    PrPlayer* s=PrState(w);int before=F<int>((unsigned char*)w,0x168);
    CgSettingsOn(w,true);g_prReload(w,edx);CgSettingsOn(w,false); // (what it costs is read by the game's own code)
    if(s&&F<int>((unsigned char*)w,0x168)<before)PrHit(w,s->owner.edict,true,0);
}
static void __fastcall PrPostFrame(void* w,void* edx)
{
    PrPlayer* s=PrState(w);if(s)PrUpdate(*s,w);g_prPostFrame(w,edx);
}
static void FixPulseReactor(DWORD delta)
{
    if(g_prSecondary)return;int installed=0;
    for(DWORD a:{0x11816848UL,0x11816414UL}){
        void** vt=(void**)(a+delta);
        if(!Readable(vt,170*4)||vt[111]!=(void*)(0x10b6e160+delta)||vt[167]!=(void*)(0x10b842b0+delta)||vt[168]!=(void*)(0x10b84c40+delta)||vt[169]!=(void*)(0x10b84900+delta))continue;
        DWORD old;if(!VirtualProtect(vt+111,59*4,PAGE_READWRITE,&old))continue;
        g_prPostFrame=(WeaponFn)vt[111];g_prSecondary=(WeaponFn)vt[168];g_prReload=(WeaponFn)vt[169];
        vt[111]=(void*)PrPostFrame;vt[168]=(void*)PrSecondary;vt[169]=(void*)PrReload;
        VirtualProtect(vt+111,59*4,old,&old);++installed;
    }
    Log("Pulse Reactor: Nova damage/event/movement range and Blast damage/knockback restored on %d tables",installed);
}
