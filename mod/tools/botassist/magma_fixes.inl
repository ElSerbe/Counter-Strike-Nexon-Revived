// Magma shares Dual Sword's native combo and Sword Feast entity. Its
// effect's knife-ID callback only knows original 53 and ZHC 131, so the
// native Think immediately rejects Magma 94. Repair only type 2 effects.
typedef int(__fastcall* MgKnifeIdFn)(void*,void*);
typedef void(__fastcall* MgInitFn)(void*,void*,void*,int,void*,char);
static MgKnifeIdFn g_mgKnifeId=nullptr;
static MgInitFn g_mgInit=nullptr;
static int g_mgSkillModel=0;
static void MgPrecache(PrecacheFn model,PrecacheFn)
{
    if(!g_mgInit)return;
    g_mgSkillModel=model("models/anniv24dualsword_skill.mdl");
    for(const char* a:{"models/anniv24dualswordfx.mdl","models/anniv24dualsword_skillfx1.mdl","models/anniv24dualsword_skillfx2.mdl"})model(a);
}
static int __fastcall MgKnifeId(void* self,void* edx)
{
    return F<int>((unsigned char*)self,0xc0)==2?94:g_mgKnifeId(self,edx);
}
static void __fastcall MgInit(void* self,void* edx,void* owner,int type,void* prop,char paired)
{
    g_mgInit(self,edx,owner,type,prop,paired);
    // Native Init sets owner, property data, timing and Think. The model
    // index feeds its attached Sword Feast visuals; register it at map load.
    if(owner&&type==2&&g_mgSkillModel>0)F<int>((unsigned char*)self,0xc8)=g_mgSkillModel;
}
static void FixDualSwordMagma(DWORD delta)
{
    if(g_mgInit)return;void** vt=(void**)(0x1185fa34+delta);
    if(!Readable(vt,99*4)||vt[96]!=(void*)(0x10d59750+delta)||vt[97]!=(void*)(0x10d59660+delta))return;
    DWORD old;if(!VirtualProtect(vt+96,8,PAGE_READWRITE,&old))return;
    g_mgInit=(MgInitFn)vt[96];g_mgKnifeId=(MgKnifeIdFn)vt[97];
    vt[96]=(void*)MgInit;vt[97]=(void*)MgKnifeId;VirtualProtect(vt+96,8,old,&old);
    Log("Dual Sword Magma: native Sword Feast accepts knife 94 and uses Magma skill assets; combo/damage/lifetime retained");
}
