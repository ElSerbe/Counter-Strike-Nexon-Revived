// Murasame I..VI. Native helpers preserve combo/charge animations and sounds;
// missing combat callbacks are restored using each tier's original properties.
static const DWORD MRA_OBJECTS[]={0x11c0faa4,0x11c0fa98,0x11c0fa8c,0x11c0fa80,0x11c0fa74,0x11c0fa68};
static const DWORD MRA_TABLES[]={0x11863678,0x118635d4,0x11863530,0x1186348c,0x118633e8,0x11863344};
static bool g_mraInstalled=false;static void* g_mraTables[6][40];
struct MraUser {FvIdentity owner,weapon;void* helper=nullptr;int tier=0,anim=0;float animUntil=0,charge=0,parryUntil=0,immuneUntil=0;unsigned serial=0,played=0;bool rightBlocked=false;};
struct MraHit {FvIdentity owner,weapon;void* helper;int combo;float at;};
struct MraWave {FvIdentity owner,weapon,fx;void* helper;V3 at,aim;float last,remaining,damage,radius;std::vector<FvIdentity> hit;};
struct MraSkill {FvIdentity owner,weapon;void* helper;V3 origin,aim;float start,next;bool struck=false,slashed=false;FvIdentity shadow,orb;};
static std::vector<MraUser> g_mraUsers;static std::vector<MraHit> g_mraHits;static std::vector<MraWave> g_mraWaves;static std::vector<MraSkill> g_mraSkills;
static const char* MraModel(int tier,int n)
{
 static const char* normal[]={"models/ef_murasame_Bmode_thired_trail.mdl","models/ef_murasame_Bmode_thired2.mdl","models/ef_murasameB02.mdl","models/ef_murasame_Cmode_thiredhit1ks.mdl","models/ef_murasame_Cmode_thiredhit1.mdl","models/ef_murasame_Cmode_thired_range.mdl","models/ef_murasame_Cmode_thiredhit1x.mdl","models/ef_murasame_Cmode_thiredhit1xx.mdl"};
 static const char* ex[]={"models/ef_murasame_DG_B01.mdl","models/ef_murasameexB02_1.mdl","models/ef_murasameexB02.mdl","models/ef_murasameex_Cmode_thired_hit01ks.mdl","models/ef_murasameex_Cmode_thired_hit01.mdl","models/ef_murasameex_Cmode_thired_range.mdl","models/ef_murasameex_Cmode_thiredhit1x.mdl","models/ef_murasameex_Cmode_thiredhit1xx.mdl"};
 return tier==5?ex[n]:normal[n];
}
static int MraTier(void* helper){for(int i=0;i<6;++i)if(helper==(void*)(MRA_OBJECTS[i]+g_mpDelta))return i;return -1;}
static float MraProp(void* helper,void* weapon,int offset,float fallback=0)
{
 auto prop=F<unsigned char*>((unsigned char*)helper,4),v=prop?prop+offset:nullptr;
 if(!v||!Readable(v,56)||F<DWORD>(v,28)==F<DWORD>(v,32))return fallback;
 using Getter=float(__fastcall*)(void*,void*,void*,int);
 float value=((Getter)(0x106452d0+g_mpDelta))(prop,nullptr,v,F<int>((unsigned char*)weapon,0x130));return value==value?value:fallback;
}
// The running speed with a knife in hand is the weapon's field +0x188 (its GetMaxSpeed, 0x11036000). The game's own knives set
// it from their table's MaxSpeed when they are drawn; the ones whose drawing was rebuilt have to do it too: left at 0 the
// engine sets no limit at all, and with any bonus added the player crawls (#287)
static void KnifeRunSpeed(void* helper,void* weapon,int offset)
{
 float speed=MraProp(helper,weapon,offset,250);
 F<float>((unsigned char*)weapon,0x188)=speed>=100&&speed<=400?speed:250;
}
static float MraMode(void* h,void* w,int offset,float fallback=0)
{return MraProp(h,w,offset+(CoopMode()?112:(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?56:0),fallback);}
static float MraPairMode(void* h,void* w,int offset,float fallback=0)
{return MraProp(h,w,offset+(CoopMode()?224:(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?112:0),fallback);}
static bool MraActive(const FvIdentity& owner,const FvIdentity& weapon)
{return FvValid(owner)&&FvValid(weapon)&&F<int>((unsigned char*)weapon.priv,0xe4)==29&&Alive(owner.edict)&&TmOwner(weapon.priv)==owner.edict&&CustomActiveItem((unsigned char*)owner.priv)==weapon.priv;}
static MraUser* MraState(void* h,void* w)
{
 if(!w||!Readable(w,0xe8)||F<int>((unsigned char*)w,0xe4)!=29)return nullptr;
 int tier=MraTier(h);void* owner=TmOwner(w);if(tier<0||!owner||!Alive(owner))return nullptr;
 for(size_t i=0;i<g_mraUsers.size();++i){auto& s=g_mraUsers[i];if(s.weapon.priv==w&&FvValid(s.weapon)&&FvValid(s.owner)&&s.owner.edict==owner){
  if(s.helper==h&&s.tier==tier)return &s;
  g_mraUsers.erase(g_mraUsers.begin()+i);break; // generic knife object reused for another tier
 }}
 MraUser s;s.owner=FvId(owner);s.weapon=TmWeaponId(w);s.helper=h;s.tier=tier;s.charge=Now()+MraMode(h,w,7616,40);
 F<int>((unsigned char*)w,0x160)=(int)MraMode(h,w,7112);g_mraUsers.push_back(s);return &g_mraUsers.back();
}
static void MraAnim(MraUser& s,int seq,float life)
{s.anim=seq;s.animUntil=Now()+life;++s.serial;F<int>(Vars(s.owner.edict),EV_WEAPONANIM)=seq;}
static int __fastcall MraDeploy(void* h,void* edx,void* w)
{
 int result=((int(__fastcall*)(void*,void*,void*))(0x10d88430+g_mpDelta))(h,edx,w);
 if(auto s=MraState(h,w)){s->rightBlocked=false;F<float>((unsigned char*)w,0x24c)=0;F<float>((unsigned char*)w,0x250)=0;MraAnim(*s,1,31/30.f);}
 return result;
}
static FvIdentity MraFx(V3 at,const char* model,float life,V3 aim,float scale=1,bool additive=true)
{
 size_t before=g_sfFx.size();SfFxSpawn(at,model,nullptr,life);if(g_sfFx.size()==before)return {};
 void* e=g_sfFx.back().edict;auto v=Vars(e);F<V3>(v,EV_ANGLES)={PitchOf(aim),YawOf(aim),0};F<int>(v,SF_EV_RENDERMODE)=additive?5:0;F<float>(v,SF_EV_RENDERAMT)=255;F<float>(v,SF_EV_SCALE)=scale;return FvId(e);
}
static void MraDeal(void* enemy,void* owner,void* weapon,float damage,TraceResult* traced=nullptr)
{
 if(!SfDamageTarget(enemy,owner)||damage<=0)return;
 ((void(__stdcall*)(void*,float*))(0x110b0f40+g_mpDelta))(weapon,&damage);
 if(SfObstacle(enemy,owner)){SfHurt(enemy,owner,damage,2);return;}
 if(traced&&traced->pHit==enemy)DehTraceDamage(enemy,owner,damage,J1Aim(owner),*traced,false);
 else {DhBlood(enemy,owner,damage);FvDeal(enemy,owner,damage);}
 if(DhIndex(weapon)>=109)SboNativeHit(owner);
}
static void MraDeterrence(void* h,void* w,void* owner,void* enemy,int combo)
{
 if(!SfActor(enemy)||!Alive(enemy)||SfBoss(enemy))return;
 if(combo==2){
  float force=MraPairMode(h,w,4480),up=MraPairMode(h,w,4536);
  if(force>0||up>0)SfKnock(enemy,Eye(owner),force,up);
  FvSlowEnemy(enemy,MraPairMode(h,w,4816),MraPairMode(h,w,4872));return;
 }
 int mode=CoopMode()?784:(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?392:0;
 int shift=combo*1792+mode,flags=F<int>(Vars(enemy),EV_FLAGS);int off=flags&SF_FL_ONGROUND?(flags&0x4000?1064:896):952;
 if(!(flags&SF_FL_ONGROUND)){V3 v=F<V3>(Vars(enemy),EV_VELOCITY);if(v.x*v.x+v.y*v.y>1)off=1008;}
 float force=MraProp(h,w,off+shift);if(force>0)SfKnock(enemy,Eye(owner),force,MraProp(h,w,1120+shift));
 float modifier=MraProp(h,w,1176+shift,1),stun=MraProp(h,w,1232+shift),speed=F<float>(Vars(enemy),EV_MAXSPEED);
 if(stun>0&&speed>0&&modifier<1)FvSlowEnemy(enemy,stun,speed*modifier);
 else if(modifier<1)F<V3>(Vars(enemy),EV_VELOCITY)=F<V3>(Vars(enemy),EV_VELOCITY)*modifier;
}
static const char* MraPrimarySprite(int combo)
{
    static const char* sprites[]={"sprites/ef_murasame_dg02_1.spr","sprites/ef_murasame_dg02_2.spr","sprites/ef_murasame_dg02_3.spr"};
    return sprites[(std::max)(0,(std::min)(2,combo))];
}
static void MraPrimaryVisual(const MraHit& a)
{
    int tier=MraTier(a.helper);void* owner=a.owner.edict;
    V3 aim=J1Aim(owner),at=Eye(owner)+aim*32;
    int frames=tier==5?(a.combo==0?18:a.combo==1?27:19):31;
    float life=frames/30.f;
    auto fx=MraFx(at,tier==5?MraPrimarySprite(a.combo):MraModel(tier,1),life,aim,tier==5?.65f:.5f);
    if(!FvValid(fx))return;
    auto v=Vars(fx.edict);
    // Primary world effects are identified by their owner's player slot;
    // the first-person sword animation already contains the slash.
    F<int>(v,0x124)=SfIndex(owner);
    if(tier==5){
        auto& f=g_sfFx.back();f.start=Now();f.frames=frames;f.fps=30;f.loop=false;
        F<float>(v,SF_EV_FRAMERATE)=0;
    }
}
static void MraPrimaryHit(const MraHit& a)
{
 if(!MraActive(a.owner,a.weapon))return;MraPrimaryVisual(a);void* owner=a.owner.edict,*w=a.weapon.priv,*h=a.helper;int shift=a.combo*1792;
 float range=MraProp(h,w,728+shift),angle=MraProp(h,w,784+shift),damage=MraMode(h,w,560+shift);
 ((void(__fastcall*)(void*,void*,float*))(0x110a6f50+g_mpDelta))(w,nullptr,&range);
 V3 eye=Eye(owner),aim=J1Aim(owner);TraceResult forward={};KdTrace(eye,eye+aim*range,owner,forward);void* first=nullptr;
 auto dealt=[&](void* e){float result=damage;V3 d=Center(e)-eye;float n=Len(d);float yaw=F<float>(Vars(e),(F<int>(Vars(e),EV_FLAGS)&FL_CLIENT)?EV_VANGLE+4:EV_ANGLES+4)/RAD;if(n>0&&(d.x*cosf(yaw)+d.y*sinf(yaw))/n>.8f)result*=MraProp(h,w,840+shift,1);return result;};
 if(forward.flFraction<1&&forward.pHit&&SfDamageTarget(forward.pHit,owner)){first=forward.pHit;MraDeal(first,owner,w,dealt(first),&forward);MraDeterrence(h,w,owner,first,a.combo);}
 ForEntitiesNear(eye,range+32,[&](void* e){if(e==first||!SfDamageTarget(e,owner)||!TmInSwing(eye,aim,SfDamagePoint(e,eye,owner),range,angle)||!FvSight(eye,e,owner))return;
  V3 d=Center(e)-eye;float n=Len(d);if(n<.001f)return;TraceResult tr={};KdTrace(eye,eye+d*(range/n),owner,tr);if(tr.pHit==e){MraDeal(e,owner,w,dealt(e),&tr);MraDeterrence(h,w,owner,e,a.combo);}
 });
 if(!first&&forward.flFraction<1&&(!forward.pHit||!SfDamageTarget(forward.pHit,owner)))DhWallSound(w);
}
static void __fastcall MraPrimary(void* h,void* edx,void* w)
{
 auto s=MraState(h,w);if(!s)return;((TmHelperFn)(0x10d887a0+g_mpDelta))(h,edx,w);
 int combos=s->tier?3:2,combo=F<int>((unsigned char*)w,0x64)%combos;if(combo<0)combo=0;
 MraAnim(*s,2+combo,46/30.f);g_mraHits.push_back({s->owner,s->weapon,h,combo,Now()+MraProp(h,w,280+combo*1792,.2f)});
}
static void __fastcall MraSecondary(void* h,void* edx,void* w)
{
 auto s=MraState(h,w);if(!s||s->tier<1||s->rightBlocked||((s->anim==1||s->anim==8)&&Now()<s->animUntil)||F<float>((unsigned char*)w,0x24c)>0)return;((TmHelperFn)(0x10d88af0+g_mpDelta))(h,edx,w);MraAnim(*s,5,.7f);
}
static void MraRelease(MraUser& s,float charged)
{
 auto w=s.weapon.priv;auto h=s.helper;float min=MraProp(h,w,5152,.5f),max=MraProp(h,w,5208,3),count=MraProp(h,w,5264,5);
 int intervals=(int)(count*(std::max)(0.f,(std::min)(1.f,(charged-min)/(std::max)(.01f,max-min)))+.0001f);
 float damage=MraPairMode(h,w,5376)+intervals*MraPairMode(h,w,5432);V3 aim=J1Aim(s.owner.edict),eye=Eye(s.owner.edict);
 const char* sound=s.tier==5?"weapons/murasameex_bmode_slash.wav":"weapons/murasame_bmode_slash.wav";SfSound(s.owner.edict,sound);
 auto fx=MraFx(eye,MraModel(s.tier,0),MraProp(h,w,5936,6)*SF_METER/(std::max)(1.f,MraProp(h,w,6720,900))+.3f,aim,MraProp(h,w,6776,1.1f));
 MraFx(eye,MraModel(s.tier,1),31/30.f,aim,MraProp(h,w,6944,1));
 g_mraWaves.push_back({s.owner,s.weapon,fx,h,eye,aim,Now()+MraProp(h,w,5712,.1f),MraProp(h,w,5936,6)*SF_METER,damage,MraProp(h,w,5992,2.5f)*SF_METER,{}});
 if(s.tier>=3&&charged>=MraProp(h,w,5320,2)){
  s.parryUntil=Now()+MraProp(h,w,6608,1.5f);
  MraFx(Origin(s.owner.edict)+V3{0,0,MraProp(h,w,7056)},MraModel(s.tier,2),MraProp(h,w,6608,1.5f),aim,MraProp(h,w,7000,1));
 }
 MraAnim(s,8,1);
}
static void __fastcall MraPost(void* h,void* edx,void* w)
{
 auto s=MraState(h,w);if(!s)return;bool right=(F<int>(Vars(s->owner.edict),SF_EV_BUTTON)&SF_IN_ATTACK2)!=0;
 if(!right)s->rightBlocked=false;float before=F<float>((unsigned char*)w,0x24c);
 ((TmHelperFn)(0x10d891b0+g_mpDelta))(h,edx,w);
 if(before>0&&F<float>((unsigned char*)w,0x24c)==0){s->rightBlocked=right;MraRelease(*s,F<float>((unsigned char*)w,0x250));}
 else if(before>0){float elapsed=Now()-before;int seq=elapsed>=2.37f?7:elapsed>=.7f?6:5;if(seq!=s->anim)MraAnim(*s,seq,seq==6?50/30.f:seq==5?.7f:20/30.f);}
}
static V3 MraCastFloor(void* owner)
{
 V3 at=Origin(owner);TraceResult floor={};Trace(at+V3{0,0,4},at-V3{0,0,256},owner,1,floor);
 if(floor.flFraction<1&&!floor.fStartSolid&&!floor.fAllSolid)return Vec(floor.vecEndPos);
 return BpFeet(owner);
}
static bool MraFemaleShadow(void* owner)
{
 auto player=(unsigned char*)PrivateOf(owner);if(!player||!Readable(player,0xcd8))return false;
 int sex=ClassSex(F<int>(player,0xcd4));if(sex>=0)return sex==0;
 // Active appearance's native male flag, also used for character sounds.
 return Readable(player,0x2156)&&player[0x2155]==0;
}
static void __fastcall MraSpecial(void* h,void* edx,void* w)
{
 auto s=MraState(h,w);if(!s||s->tier<3)return;int cost=(int)MraProp(h,w,7784,1);auto v=(unsigned char*)w;
 if(F<int>(v,0x160)<cost||Now()<s->animUntil&&s->anim==9)return;
 ((TmHelperFn)(0x10d894a0+g_mpDelta))(h,edx,w);F<int>(v,0x160)-=cost;s->charge=Now()+MraMode(h,w,7616,40);
 s->immuneUntil=Now()+MraMode(h,w,11032);MraAnim(*s,9,s->tier==5?81/30.f:46/30.f);
 V3 at=Origin(s->owner.edict),aim=J1Aim(s->owner.edict);g_mraSkills.push_back({s->owner,s->weapon,h,at,aim,Now(),Now(),false,false});
 // Shadow models are authored with their feet near local z=0, while a
 // player origin is at hull centre. Ground the cast once, never attach it.
 V3 floor=MraCastFloor(s->owner.edict),flat=aim;flat.z=0;float n=Len(flat);flat=n>.001f?flat*(1/n):V3{1,0,0};
 bool female=MraFemaleShadow(s->owner.edict);float footOffset=female?.97898436f:2.4672213f;
 float scale=MraProp(h,w,10864,.9f);V3 shadow=floor+flat*MraProp(h,w,10976,28)+V3{0,0,MraProp(h,w,10920)+footOffset*scale};
 g_mraSkills.back().shadow=MraFx(shadow,female?"models/ef_murasame_shadow_w.mdl":"models/ef_murasame_shadow_m.mdl",26/30.f,flat,scale,false);
 MraFx(shadow-V3{0,0,footOffset*scale}+V3{0,0,MraProp(h,w,10416)},MraModel(s->tier,4),21/30.f,flat,MraProp(h,w,10360,.85f));
 g_mraSkills.back().orb=MraFx(floor+V3{0,0,MraProp(h,w,10528)},MraModel(s->tier,5),46/30.f,flat,MraProp(h,w,10472,1.1f));
}
static void MraFrame()
{
 if(!g_mraInstalled)return;
 for(int i=1;i<=32;++i){void* e=SfPlayerAt(i),*w=nullptr;if(!e||!Alive(e))continue;SfActiveClass(e,&w);if(!w||F<int>((unsigned char*)w,0xe4)!=29)continue;int index=DhIndex(w);if(index>=106&&index<=111)MraState((void*)(MRA_OBJECTS[index-106]+g_mpDelta),w);}
 float now=Now();
 for(size_t i=0;i<g_mraUsers.size();){auto& s=g_mraUsers[i];if(!FvValid(s.owner)||!FvValid(s.weapon)||!Alive(s.owner.edict)||TmOwner(s.weapon.priv)!=s.owner.edict){g_mraUsers.erase(g_mraUsers.begin()+i);continue;}
  if(s.tier>=3){int& clip=F<int>((unsigned char*)s.weapon.priv,0x160);int cap=(int)MraMode(s.helper,s.weapon.priv,7280,1);float interval=(std::max)(.01f,MraMode(s.helper,s.weapon.priv,7616,40));if(clip>=cap)s.charge=now+interval;else if(now>=s.charge){clip=(std::min)(cap,clip+(int)MraMode(s.helper,s.weapon.priv,7448,1));s.charge=now+interval;}}else s.charge=now+MraMode(s.helper,s.weapon.priv,7616,40);
  ++i;
 }
 for(size_t i=0;i<g_mraHits.size();){auto a=g_mraHits[i];if(!MraActive(a.owner,a.weapon)){g_mraHits.erase(g_mraHits.begin()+i);continue;}if(now<a.at){++i;continue;}g_mraHits.erase(g_mraHits.begin()+i);MraPrimaryHit(a);}
 for(size_t i=0;i<g_mraWaves.size();){auto& a=g_mraWaves[i];if(!FvValid(a.owner)||!FvValid(a.weapon)){FvKillFx(a.fx);g_mraWaves.erase(g_mraWaves.begin()+i);continue;}
  if(now<a.last){++i;continue;}
  float step=(std::min)(a.remaining,(std::max)(0.f,now-a.last)*MraProp(a.helper,a.weapon.priv,6720,900));a.last=now;V3 next=a.at+a.aim*step;TraceResult wall={};Trace(a.at,next,a.owner.edict,1,wall);next=Vec(wall.vecEndPos);
  ForEntitiesNear((a.at+next)*.5f,step*.5f+a.radius,[&](void* e){if(!SfDamageTarget(e,a.owner.edict)||HgDistance(SfDamagePoint(e,next,a.owner.edict),a.at,next)>a.radius||!FvSight(a.at,e,a.owner.edict))return;for(auto& hit:a.hit)if(hit.edict==e&&FvValid(hit))return;a.hit.push_back(FvId(e));MraDeal(e,a.owner.edict,a.weapon.priv,a.damage);
   MraFx(Center(e),MraModel(MraTier(a.helper),2),MraTier(a.helper)==5?51/30.f:31/30.f,a.aim);FvSlowEnemy(e,MraPairMode(a.helper,a.weapon.priv,6048),MraPairMode(a.helper,a.weapon.priv,6104));
  });a.at=next;a.remaining-=step;if(FvValid(a.fx))PhMove(a.fx,a.at);
  if(a.remaining<=0||wall.flFraction<1){FvKillFx(a.fx);g_mraWaves.erase(g_mraWaves.begin()+i);}else ++i;
 }
 for(size_t i=0;i<g_mraSkills.size();){auto& a=g_mraSkills[i];if(!FvValid(a.owner)||!FvValid(a.weapon)||!Alive(a.owner.edict)){FvKillFx(a.shadow);FvKillFx(a.orb);g_mraSkills.erase(g_mraSkills.begin()+i);continue;}auto h=a.helper;auto w=a.weapon.priv;int tier=MraTier(h);float elapsed=now-a.start;
  // Cast position and direction remain fixed for this remnant.
  float delay=MraProp(h,w,9072,.6f),range=MraProp(h,w,9128,8)*SF_METER,radius=MraProp(h,w,9184,2.5f)*SF_METER;
  if(!a.struck&&elapsed>=MraProp(h,w,8512,.1f)){a.struck=true;ForEntitiesNear(a.origin,MraProp(h,w,7896,4)*SF_METER,[&](void* e){if(!SfDamageTarget(e,a.owner.edict)||!FvSight(a.origin+V3{0,0,30},e,a.owner.edict))return;MraDeal(e,a.owner.edict,w,MraMode(h,w,8568));if(!TmInSwing(a.origin,a.aim,Center(e),range,MraProp(h,w,7952,240)))SfKnock(e,a.origin,MraPairMode(h,w,8736),MraPairMode(h,w,8792));});MraFx(a.origin,MraModel(tier,3),51/30.f,a.aim,MraProp(h,w,10248,.8f));}
  if(elapsed<delay&&now>=a.next){a.next=now+(std::max)(.01f,MraProp(h,w,8064,.1f));V3 gather=a.origin+a.aim*MraProp(h,w,8456,60);
   ForEntitiesNear(a.origin,MraProp(h,w,7840,7)*SF_METER,[&](void* e){if(!SfEnemy(e,a.owner.edict)||!TmInSwing(a.origin,a.aim,Center(e),MraProp(h,w,7840,7)*SF_METER,MraProp(h,w,7952,240))||!FvSight(a.origin+V3{0,0,30},e,a.owner.edict))return;V3 d=gather-Origin(e);float n=Len(d);if(n>20&&!SfBoss(e)){float force=(std::max)(MraMode(h,w,8120),(std::min)(MraMode(h,w,8288),n*5));F<V3>(Vars(e),EV_VELOCITY)=d*(force/n);}});
  }
  if(!a.slashed&&elapsed>=delay){a.slashed=true;V3 end=a.origin+a.aim*range;TraceResult wall={};Trace(a.origin+V3{0,0,30},end+V3{0,0,30},a.owner.edict,1,wall);end=Vec(wall.vecEndPos)-V3{0,0,30};
   MraFx(a.origin+a.aim*MraProp(h,w,10696)+V3{0,0,MraProp(h,w,10640)},MraModel(tier,6),21/30.f,a.aim,MraProp(h,w,10584,.3f));MraFx(end,MraModel(tier,7),21/30.f,a.aim,MraProp(h,w,10752,.7f));
   ForEntitiesNear((a.origin+end)*.5f,range*.5f+radius,[&](void* e){if(!SfDamageTarget(e,a.owner.edict)||HgDistance(SfDamagePoint(e,end,a.owner.edict),a.origin,end)>radius||!FvSight(a.origin+V3{0,0,30},e,a.owner.edict))return;MraDeal(e,a.owner.edict,w,MraMode(h,w,9240));MraFx(Center(e),MraModel(tier,4),21/30.f,a.aim,MraProp(h,w,10752,.7f));SfKnock(e,a.origin,MraPairMode(h,w,9408),MraPairMode(h,w,9464));FvSlowEnemy(e,MraPairMode(h,w,9744),MraPairMode(h,w,9800));});if(tier==5)SfSound(a.owner.edict,"weapons/murasameex_cmode_exp.wav");
  }
  if(elapsed>=delay+.8f)g_mraSkills.erase(g_mraSkills.begin()+i);else ++i;
 }
}
static float MraOnDamage(void* victim,float damage)
{for(auto& s:g_mraUsers)if(s.owner.priv==victim&&MraActive(s.owner,s.weapon)&&(Now()<s.parryUntil||Now()<s.immuneUntil))return 0;return damage;}
static float SafeMraBeforeDamage(void* victim,float damage){__try{return MraOnDamage(victim,damage);}__except(EXCEPTION_EXECUTE_HANDLER){return damage;}}
static void MraPrecache(PrecacheFn model,PrecacheFn sound)
{
 if(!g_mraInstalled)return;
 for(int combo=0;combo<3;++combo)model(MraPrimarySprite(combo));
 for(int tier:{0,5})for(int n=0;n<8;++n)model(MraModel(tier,n));model("models/ef_murasame_shadow_m.mdl");model("models/ef_murasame_shadow_w.mdl");
 for(const char* n:{"weapons/murasame_bmode_slash.wav","weapons/murasameex_bmode_slash.wav","weapons/murasameex_cmode_exp.wav"})sound(n);
 g_mraUsers.clear();g_mraHits.clear();g_mraWaves.clear();g_mraSkills.clear();
}
static void FixMurasame(DWORD delta)
{
 if(g_mraInstalled)return;int count=0;
 for(int i=0;i<6;++i){auto object=(DWORD*)(MRA_OBJECTS[i]+delta);auto vt=(void**)(MRA_TABLES[i]+delta);
  if(!Readable(object,8)||*object!=MRA_TABLES[i]+delta||!Readable(vt,160)||vt[7]!=(void*)(0x10d887a0+delta)||vt[8]!=(void*)(0x10d88af0+delta))continue;
  memcpy(g_mraTables[i],vt,160);g_mraTables[i][2]=(void*)MraDeploy;g_mraTables[i][7]=(void*)MraPrimary;g_mraTables[i][8]=(void*)MraSecondary;g_mraTables[i][25]=(void*)MraPost;g_mraTables[i][35]=(void*)MraSpecial;
  InterlockedExchangePointer((PVOID volatile*)object,g_mraTables[i]);++count;
 }
 g_mraInstalled=count>0;Log("Murasame I-VI revision6: tier-native combo hits, charged Unsheathe, parry, Massacre pull/slash and recharge on %d helpers",count);
}
// Keep the original predicted charging HUD, but supply authoritative gauge,
// combo/charge state and one animation transition after the empty post slot.
static DWORD g_mracDelta=0;static TmHelperFn g_mracPost=nullptr;
static void __fastcall MraClientPost(void* h,void* edx,void* w)
{
 if(!w||!Readable(w,0xe8)||F<int>((unsigned char*)w,0xe4)!=29){if(g_mracPost)g_mracPost(h,edx,w);return;}
 auto get=*(CqcEntityFn*)(0x3a83a68+g_mracDelta);auto local=get?get():nullptr;int index=local&&Readable(local,4)?F<int>(local,0):0;
 MraUser* state=nullptr;for(auto& s:g_mraUsers)if(MraActive(s.owner,s.weapon)&&SfIndex(s.owner.edict)==index){state=&s;break;}
 if(state)for(int off:{0x160,0x220,0x248,0x24c,0x250})F<int>((unsigned char*)w,off)=F<int>((unsigned char*)state->weapon.priv,off);
 if(!state){if(g_mracPost)g_mracPost(h,edx,w);return;}
 // The host already processed the native charge helper. Keep its animation
 // until the next transition, including the held looping charge.
 if(!*(int*)(0x3b636f4+g_mracDelta)||state->serial==state->played)return;
 state->played=state->serial;int desired=state->anim;
 if(*(int*)(0x3b6371c+g_mracDelta)!=desired){using AnimFn=void(__fastcall*)(void*,void*,int,int);auto vt=*(void***)w;if(Readable(vt+165,4)&&vt[165])((AnimFn)vt[165])(w,nullptr,desired,1);}
}
static TmHelperFn g_mracSecondary=nullptr;
static void __fastcall MraClientSecondary(void* h,void* edx,void* w)
{
 if(!w||!Readable(w,0xe8)||F<int>((unsigned char*)w,0xe4)!=29)return;
 auto get=*(CqcEntityFn*)(0x3a83a68+g_mracDelta);auto local=get?get():nullptr;int index=local&&Readable(local,4)?F<int>(local,0):0;
 for(auto& s:g_mraUsers)if(MraActive(s.owner,s.weapon)&&SfIndex(s.owner.edict)==index){
  return; // server helper owns the host's deploy and charge transitions
 }
 if(*(int*)(0x3b6371c+g_mracDelta)==1&&F<float>((unsigned char*)w,0x144)>0)return;
 if(g_mracSecondary)g_mracSecondary(h,edx,w);
}
static void FixMurasameClient(HMODULE client)
{
 DWORD delta=(DWORD)client-0x1900000;if(g_mracPost&&delta==g_mracDelta)return;int count=0;
 for(DWORD a:{0x3011ea0UL,0x3011dfcUL,0x3011d58UL,0x3011cb4UL,0x3011c10UL,0x3011b6cUL}){auto vt=(void**)(a+delta);
  if(!Readable(vt,160)||vt[7]!=(void*)(0x2118270+delta)||vt[20]!=(void*)(0x20bfad0+delta))continue;
  DWORD old;if(!VirtualProtect(vt,160,PAGE_READWRITE,&old))continue;g_mracDelta=delta;g_mracPost=(TmHelperFn)vt[20];g_mracSecondary=(TmHelperFn)vt[8];vt[20]=(void*)MraClientPost;vt[8]=(void*)MraClientSecondary;VirtualProtect(vt,160,old,&old);++count;
 }
 Log("Murasame I-VI revision6: native charge HUD, server gauge and animation transitions on %d client helpers",count);
}
