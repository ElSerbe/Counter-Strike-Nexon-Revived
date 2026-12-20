// Keep the native DDS frames and change only the orientation of flat weapon effects.
using WpLoadSpriteFn=void(__cdecl*)(void*,unsigned char*);
static WpLoadSpriteFn g_wpLoadSprite=nullptr;
static bool WpGroundSprite(const char* name)
{return name&&memchr(name,0,64)&&(!_stricmp(name,"sprites/ef_wolfpack_range.spr")||!_stricmp(name,"sprites/ef_wolfpack_range2.spr"));}
static bool LsgGroundSprite(const char* name)
{
    if (!name || !memchr(name, 0, 64)) return false;
    for (int variant = 0; variant < 2; ++variant)
        if (!_stricmp(name, kLsgPulse[variant]) || !_stricmp(name, kLsgHoverRing[variant])) return true;
    return false;
}
static void __cdecl WpLoadSprite(void* model,unsigned char* original)
{
    g_wpLoadSprite(model,original);
    if(!model||!Readable(model,0x204)||(!WpGroundSprite((const char*)model) && !LsgGroundSprite((const char*)model))||
       !original||!Readable(original,32)||memcmp(original,"IDSP",4)||F<int>(original,4)!=3)return;
    auto cache=F<unsigned char*>((unsigned char*)model,0x200);
    if(!Readable(cache,28)||F<unsigned short>(cache,0)!=2)return;
    F<unsigned short>(cache,0)=3; // SPR_ORIENTED: entity angles define the plane.
    Log("Animated ground sprite oriented: %s",(const char*)model);
}
static void WpInstallSpriteLoader()
{
    if(g_wpLoadSprite)return;HMODULE hw=GetModuleHandleA("hw.dll");if(!hw)return;
    auto fn=(unsigned char*)((DWORD)hw-0x1d00000+0x23f9f50);
    const unsigned char expected[]={0x55,0x8b,0xec,0x51,0x57,0x8b,0x7d,0x0c};
    if(!Readable(fn,8)||memcmp(fn,expected,8)){Log("Lycaon sprite loader: unexpected native loader; skipped");return;}
    g_wpLoadSprite=(WpLoadSpriteFn)DetourCdecl(fn,8,(void*)WpLoadSprite);
    Log("Lycaon ground sprite loader: %s",g_wpLoadSprite?"installed":"failed");
}
