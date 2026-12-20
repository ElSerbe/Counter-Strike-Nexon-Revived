// Restriction Pistol's working model gauge writes weapon pev->skin at +0x120
// (client 0x22102de..0x22102fb). Feed the same native appearance path for Drakar.
static DWORD g_dkcDelta=0;
static WeaponFn g_dkcThink=nullptr;
static int DkcGaugeSkin(int hits,int required)
{
    required=(std::max)(1,required);
    hits=(std::max)(0,(std::min)(hits,required));
    return hits*5/required;
}
static void DkcWeaponSkin(void* weapon,int required)
{
    if(!weapon || !Readable(weapon,0x1c4))return;
    unsigned char* w=(unsigned char*)weapon;
    unsigned char* pev=F<unsigned char*>(w,8);
    if(!pev || !Readable(pev,0x124))return;
    F<int>(pev,0x120)=DkcGaugeSkin(F<int>(w,0x1c0)&63,required);
}
static void __fastcall DkcThink(void* weapon,void* edx)
{
    g_dkcThink(weapon,edx); // preserve the original ready beep and flashing
    int required=(int)((double(__fastcall*)(void*,void*))(0x2443e90+g_dkcDelta))(weapon,nullptr);
    DkcWeaponSkin(weapon,required);
}
static void FixDrakarClientModels(HMODULE client)
{
    DWORD delta=(DWORD)client-0x1900000;
    if(g_dkcThink && delta==g_dkcDelta)return;
    int installed=0;
    for(DWORD address:{0x307b250UL,0x307b5a0UL,0x307b8f0UL,0x307bd44UL,0x307c094UL,0x307c3e4UL}){
        void** vt=(void**)(address+delta);
        if(!Readable(vt,0x350) || vt[0x24c/4]!=(void*)(0x2437bf0+delta))continue;
        DWORD old;if(!VirtualProtect(vt+0x24c/4,4,PAGE_READWRITE,&old))continue;
        g_dkcDelta=delta;g_dkcThink=(WeaponFn)vt[0x24c/4];
        vt[0x24c/4]=(void*)DkcThink;
        VirtualProtect(vt+0x24c/4,4,old,&old);++installed;
    }
    Log("Drakar viewmodels: native weapon entity skin gauge (Restriction Pistol path) restored on %d client tables",installed);
}
