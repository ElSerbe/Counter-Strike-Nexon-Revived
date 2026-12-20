// Electron-XI: charging, primary fire and the complete CLightningSGProj
// state machine survive. SecondaryAttack only returns the special clip.
static WeaponFn g_e11Secondary=nullptr;
static bool E11Weapon(void* w)
{
    if(!w||!Readable(w,12))return false;DWORD vt=*(DWORD*)w;
    return vt==0x11875a6c+g_mpDelta||vt==0x11875390+g_mpDelta;
}
static void E11Precache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_e11Secondary)return;
    for(const char* a:{"sprites/ef_lightningsg_projectile.spr","sprites/ef_lightningsg_exp.spr","models/ef_lightningsg_field.mdl"})model(a);
    for(const char* a:{"weapons/lightningsg-2.wav","weapons/lightningsg-2_loop.wav","weapons/lightningsg-2_loop_end.wav"})sound(a);
}
static void __fastcall E11Secondary(void* w,void*)
{
    if(!E11Weapon(w))return;unsigned char* weapon=(unsigned char*)w;void* owner=TmOwner(w);void* active=nullptr;
    if(!owner||!Alive(owner))return;SfActiveClass(owner,&active);
    if(active!=w||F<int>(weapon,0x174)||F<int>(Vars(owner),0x208)==3)return; // reload / fully submerged
    if(F<int>(weapon,0x168)<=0){ImTimer(w,0x13c,.2f);return;}
    V3 aim=J1Aim(owner),right={aim.y,-aim.x,0};float flat=Len(right);if(flat>.001f)right=right*(1.0f/flat);
    V3 at=Eye(owner)+aim*16+right*8+V3{0,0,-5},angles={-PitchOf(aim),YawOf(aim),0};
    TraceResult tr={};Trace(Eye(owner),at,owner,1,tr);if(tr.flFraction<1||tr.fStartSolid)at=Eye(owner);
    typedef void*(__cdecl* Create)(const char*,const V3*,const V3*,void*,int);
    // Native Create sets owner before Spawn; Spawn resolves LIGHTNINGSG's
    // property object and installs the authored Think/Touch callbacks.
    void* projectile=((Create)(0x113e6940+g_mpDelta))((const char*)(0x11875db0+g_mpDelta),&at,&angles,owner,0);
    if(!projectile)return;
    unsigned char* pv=F<unsigned char*>((unsigned char*)projectile,8);
    F<V3>(pv,EV_VELOCITY)=aim*SfProp(w,2516,2000);
    --F<int>(weapon,0x168);
    float cycle=(std::max)(.01f,SfProp(w,1956,.5f));
    ImTimer(w,0x134,cycle);ImTimer(w,0x13c,cycle);ImTimer(w,0x144,SfProp(w,3188,.7f));
    if(g_sendWeaponAnim)g_sendWeaponAnim(w,nullptr,3,0); // authored shoot3 (secondary)
    SfSound(owner,"weapons/lightningsg-2.wav");
    unsigned char* player=F<unsigned char*>(weapon,0xd0);
    typedef void(__fastcall* PlayerAnimation)(void*,void*,int);
    if(player)((PlayerAnimation)(*(void***)player)[139])(player,nullptr,5);
}
static void FixElectronXI(DWORD delta)
{
    if(g_e11Secondary)return;int installed=0;
    for(DWORD address:{0x11875a6cUL,0x11875390UL}){
        void** vt=(void**)(address+delta);
        if(!Readable(vt,169*4)||vt[167]!=(void*)(0x10e74850+delta)||vt[168]!=(void*)(0x10e74e20+delta))continue;
        DWORD old;if(!VirtualProtect(vt+168,4,PAGE_READWRITE,&old))continue;
        g_e11Secondary=(WeaponFn)vt[168];vt[168]=(void*)E11Secondary;VirtualProtect(vt+168,4,old,&old);++installed;
    }
    Log("Electron-XI: secondary launch reconnected to native seeking/attaching electric field on %d tables",installed);
}
