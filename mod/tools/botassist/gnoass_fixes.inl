// Gnoass: preserve the native primary attack. Restore missing Spirit Energy
// Burst/Vortex paths using the existing per-tier/modification properties.
static const DWORD GNO_TABLES[]={0x118498e4,0x11849c30,0x11849f80,0x1184a2d0,0x1184a620,0x1184a970};
static const DWORD GNO_TEMPLATE_TABLES[]={0x1184945c,0x118490f0,0x11848da0,0x11848a50,0x11848700,0x118483b0};
static const DWORD GNO_CLIENT_TEMPLATES[]={0x3003900,0x3003578,0x300320c,0x3002ebc,0x3002b50,0x3002800};
static const DWORD GNO_CLIENT_TABLES[]={0x3003c84,0x3003fd0,0x3004320,0x3004670,0x30049c0,0x3004d10};
static WeaponFn g_gnoPrimary[6]={},g_gnoPost[6]={};static bool g_gnoInstalled=false;
struct GnoUser{FvIdentity owner,weapon;int tier=0,seq=-1;float charge=0,started=0,next=0,animUntil=0,buffUntil=0,immuneUntil=0,baseSpeed=0;bool charging=false,airJump=false,ground=true,rightWasDown=false;int buttons=0;};
struct GnoRock{FvIdentity owner,weapon,fx;int tier;V3 at,velocity;float last,until,remaining;};
struct GnoPull{FvIdentity owner,weapon;V3 at;float until,next;};
static std::vector<GnoUser> g_gnoUsers;static std::vector<GnoRock> g_gnoRocks;static std::vector<GnoPull> g_gnoPulls;
static int GnoTier(void* w){if(!w||!Readable(w,0x234))return -1;for(int i=0;i<6;++i)if(*(DWORD*)w==GNO_TABLES[i]+g_mpDelta||*(DWORD*)w==GNO_TEMPLATE_TABLES[i]+g_mpDelta)return i;return -1;}
static float GnoProp(void* w,int off,float fallback=0){
 auto prop=F<unsigned char*>((unsigned char*)w,0x204),value=prop?prop+off:nullptr;
 if(!value||!Readable(value,56)||F<DWORD>(value,28)==F<DWORD>(value,32))return fallback;
 using Getter=float(__fastcall*)(void*,void*,void*,int);float result=((Getter)(0x106452d0+g_mpDelta))(prop,nullptr,value,F<int>((unsigned char*)w,0x130));return result==result?result:fallback;
}
static float GnoMode(void* w,int off,float fallback=0){return GnoProp(w,off+(CoopMode()?112:(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?56:0),fallback);}
static bool GnoOwns(const GnoUser& s){return FvValid(s.owner)&&FvValid(s.weapon)&&Alive(s.owner.edict)&&GnoTier(s.weapon.priv)==s.tier&&TmOwner(s.weapon.priv)==s.owner.edict;}
static bool GnoActive(const GnoUser& s){return GnoOwns(s)&&CustomActiveItem((unsigned char*)s.owner.priv)==s.weapon.priv;}
static GnoUser* GnoState(void* w){int tier=GnoTier(w);if(tier<0)return nullptr;void* owner=TmOwner(w);if(!owner||!Alive(owner))return nullptr;for(auto& s:g_gnoUsers)if(s.weapon.priv==w&&GnoOwns(s))return &s;
 GnoUser s;s.owner=FvId(owner);s.weapon=TmWeaponId(w);s.tier=tier;s.charge=tier?Now()+GnoMode(w,2964,30):0;s.ground=(F<int>(Vars(owner),EV_FLAGS)&SF_FL_ONGROUND)!=0;static int reports=0;if(reports++<12)Log("Gnoass active instance: tier=%d table=%p SP=%d cap=%d recharge=%.2f",tier+1,*(void**)w,F<int>((unsigned char*)w,0x168),tier?(int)GnoMode(w,2628):0,tier?GnoMode(w,2964,30):0);g_gnoUsers.push_back(s);return &g_gnoUsers.back();}
static void GnoAnim(GnoUser& s,int seq,float life,int state){s.seq=seq;s.animUntil=Now()+life;F<int>((unsigned char*)s.weapon.priv,0x1c0)=state;F<int>(Vars(s.owner.edict),EV_WEAPONANIM)=seq;if(g_sendWeaponAnim)g_sendWeaponAnim(s.weapon.priv,nullptr,seq,0);ImTimer(s.weapon.priv,0x144,life);}
static void GnoLoop(GnoUser& s,const char* sample,bool stop=false){if(FvValid(s.owner))((EmitSoundFn)(MP_EMIT_SOUND+g_mpDelta))(s.owner.edict,0,sample,stop?0.f:1.f,stop?0.f:.8f,stop?32:0,100);}
static void GnoStopCharge(GnoUser& s){if(s.charging){GnoLoop(s,s.tier==5?"weapons/gnomepistol6_charging.wav":"weapons/gnomepistol_charging.wav",true);GnoLoop(s,"weapons/gnomepistol6_spin.wav",true);}s.charging=false;
 // Tiers I–III store deploy configuration here; only IV–VI have charge timers.
 if(s.tier>=3&&GnoTier(s.weapon.priv)==s.tier)F<float>((unsigned char*)s.weapon.priv,0x22c)=-1;}
static void GnoBuff(GnoUser& s){void* w=s.weapon.priv;if(s.tier==5)SyClearSlow(s.owner.edict);if(Now()>=s.buffUntil)s.baseSpeed=F<float>(Vars(s.owner.edict),EV_MAXSPEED);s.buffUntil=Now()+GnoMode(w,5204,2);s.immuneUntil=Now()+(s.tier==5?GnoMode(w,8996):0);s.airJump=false;}
static void GnoHit(void* e,const FvIdentity& owner,void* w,float damage,int tier){if(!SfDamageTarget(e,owner.edict)||damage<=0)return;if(SfObstacle(e,owner.edict)){SfHurt(e,owner.edict,damage,2);return;}float before=F<float>(Vars(e),EV_HEALTH);DhBlood(e,owner.edict,damage);FvDeal(e,owner.edict,damage,false,w);if(tier>=3&&F<float>(Vars(e),EV_HEALTH)<before)SboNativeHit(owner.edict);}
static FvIdentity GnoBanIcon(void* e,float duration);
struct GnoBan{FvIdentity target;float until;FvIdentity fx;};static std::vector<GnoBan> g_gnoBans;
static void GnoBanSkills(void* e,float duration){if(duration<=0||!SfActor(e)||SfBoss(e))return;for(auto& b:g_gnoBans)if(b.target.edict==e&&FvValid(b.target)){b.until=(std::max)(b.until,Now()+duration);FvKillFx(b.fx);b.fx=GnoBanIcon(e,b.until-Now());return;}g_gnoBans.push_back({FvId(e),Now()+duration,GnoBanIcon(e,duration)});}
static bool GnoBlocksCommand(void* e,const char* command){if(!command||strlen(command)!=9||strncmp(command,"zb_skill",8)||command[8]<'0'||command[8]>'3')return false;for(auto& b:g_gnoBans)if(b.target.edict==e&&FvValid(b.target)&&Now()<b.until)return true;return false;}
// Studio models use a normalized 0..255 frame value; sprites use frame indices.
static FvIdentity GnoFx(V3 at,const char* model,float scale,float life,int frames,bool loop=false){
 auto fx=AsuFx(at,model,scale,life,frames,loop);
 if(FvValid(fx)&&strstr(model,".mdl"))for(auto& f:g_sfFx)if(f.edict==fx.edict){f.frames=256;f.fps=30.f*256/(std::max)(1,frames-1);break;}
 return fx;
}
// Original overhead marker, following the affected target for the ban duration.
static FvIdentity GnoBanIcon(void* e,float duration){return GnoFx(Center(e)+V3{0,0,48},"sprites/skillban_head.spr",.5f,duration,1,true);}
// Physical fragments are opaque Studio body variants, not additive sprites.
struct GnoDebris{FvIdentity fx;V3 at,velocity,angles,spin;float last,until,gravity;bool blast=false;float soundAt=0;};
static std::vector<GnoDebris> g_gnoDebris;
static float g_gnoDebrisSoundAt=0;
static unsigned g_gnoSeed=0x619ac31;
static float GnoRandom(float low,float high){g_gnoSeed=1664525*g_gnoSeed+1013904223;return low+(high-low)*float((g_gnoSeed>>8)&65535)/65535.f;}
static void GnoFragments(V3 at,void* w,bool burst){
 bool base=GnoTier(w)==0;auto property=[&](int offset,float fallback){return base?fallback:GnoProp(w,offset,fallback);};
 // Replacement-entity tuning from compare8: native temporary gibs and these
 // entities have different scale/lifetime semantics. Keep A and B independent.
 int count=burst?(int)property(5428,50):(int)ceilf(property(2068,35)*.25f);
 count=(std::max)(0,(std::min)(count,(burst?128:64)-(int)g_gnoDebris.size()));
 float size=property(burst?5372:2012,burst?120:55);
 float speed=property(burst?5484:2124,burst?5:3.5f)*(burst?55:50);
 float gravity=property(burst?5540:2180,burst?2:1)*(burst?.25f:1.f);
 for(int i=0;i<count&&g_sfFx.size()<360;++i){
  float angle=GnoRandom(0,6.2831853f),r=GnoRandom(burst?.8f:.05f,burst?1.2f:.3f)*size;
  V3 radial={cosf(angle),sinf(angle),0},position=at+radial*r+V3{0,0,GnoRandom(4,burst?16.f:12.f)};
  float life=.375f*GnoRandom(burst?3.5f:1.6f,burst?5.f:2.6f);
  auto fx=GnoFx(position,burst?"models/gibs_gnomepistol6_B01.mdl":"models/rockgibs.mdl",burst?size/100.f:1.f,life,burst?51:50,true);if(!FvValid(fx))break;
  F<int>(Vars(fx.edict),0x124)=i%(burst?11:3);
  V3 angles={GnoRandom(0,360),GnoRandom(0,360),GnoRandom(0,360)};F<V3>(Vars(fx.edict),EV_ANGLES)=angles;
  V3 velocity=radial*(speed*GnoRandom(.5f,1.f))+V3{0,0,speed*GnoRandom(burst?1.1f:.5f,burst?1.8f:1.3f)};
  g_gnoDebris.push_back({fx,position,velocity,angles,{GnoRandom(-240,240),GnoRandom(-240,240),GnoRandom(-240,240)},Now(),Now()+life,gravity,burst,0});
 }
}
// Observe the actual native bullet trace only inside this weapon's primary call.
// The original damage, spread and endpoint remain native.
struct GnoImpact{V3 at,normal;};
struct GnoShot{void* owner;V3 eye;int count;GnoImpact hits[4];};
static thread_local GnoShot* g_gnoShot=nullptr;
static TraceLineFn g_gnoTraceOriginal=nullptr;
static void GnoTraceLine(const float* from,const float* to,int flags,void* skip,TraceResult* tr){
 g_gnoTraceOriginal(from,to,flags,skip,tr);
 auto shot=g_gnoShot;if(!shot||skip!=shot->owner||flags!=0||!tr||tr->flFraction>=1||tr->fStartSolid||tr->fAllSolid||Len(Vec(from)-shot->eye)>32||Len(Vec(to)-Vec(from))<128)return;
 V3 at=Vec(tr->vecEndPos);for(int i=0;i<shot->count;++i)if(Len(at-shot->hits[i].at)<4)return;
 if(shot->count<4)shot->hits[shot->count++]={at,Vec(tr->vecPlaneNormal)};
}
static void GnoPrimaryImpact(const GnoUser& s,const GnoImpact& impact){
 void* w=s.weapon.priv;V3 at=impact.at+impact.normal*2;
 GnoFragments(at,w,false);
 if(s.tier==0)return;
 float radius=GnoMode(w,1564,2)*SF_METER,damage=GnoMode(w,1396);
 ForEntitiesNear(at,radius+64,[&](void* e){if(SfDamageTarget(e,s.owner.edict)&&RvInRadius(e,at,radius)&&FvSight(at,e,s.owner.edict))GnoHit(e,s.owner,w,damage,s.tier);});
}
static void GnoFeedback(V3 at,int tier,void* w,bool vortex){
 const char* mdl=vortex?(tier==5?"models/ef_gnomepistol6C_absorb.mdl":"models/ef_gnomepistolC_absorb.mdl"):(tier==5?"models/ef_gnomepistol6_B01.mdl":"models/ef_gnomepistol_B01.mdl");
 GnoFx(at,mdl,vortex?GnoMode(w,6708,.48f):GnoMode(w,3692,1),vortex?GnoMode(w,6540,1):36/30.f,vortex?30:36);
 if(vortex)GnoFx(at+V3{0,0,GnoProp(w,7268)},tier==5?"sprites/ef_gnomepistol6Chit02.spr":"sprites/ef_gnomepistolChit02.spr",GnoMode(w,7100,1),GnoMode(w,6932,1),30);
 if(!vortex)GnoFragments(at,w,true);
 AsuSound(at,vortex?"weapons/gnomepistol6_exp2.wav":"weapons/gnomepistol6_exp1.wav",vortex?4.3f:6.f);
}
static void GnoBurst(GnoUser& s){void* w=s.weapon.priv;if(F<int>((unsigned char*)w,0x168)<=0)return;--F<int>((unsigned char*)w,0x168);GnoStopCharge(s);s.next=Now()+GnoMode(w,2460,1);s.charge=Now()+GnoProp(w,3132,.6f)+GnoMode(w,2964,30);GnoAnim(s,4,25/30.f,2);GnoBuff(s);V3 at=Origin(s.owner.edict);GnoFeedback(BpFeet(s.owner.edict),s.tier,w,false);
 float radius=GnoMode(w,3524,4)*SF_METER;ForEntitiesNear(at,radius+64,[&](void* e){if(!SfDamageTarget(e,s.owner.edict)||!RvInRadius(e,at,radius)||!FvSight(Eye(s.owner.edict),e,s.owner.edict))return;GnoHit(e,s.owner,w,GnoMode(w,2292),s.tier);GnoBanSkills(e,GnoMode(w,4700));SfKnock(e,at,GnoMode(w,3188)*1.5f,GnoMode(w,3356));FvSlowEnemy(e,GnoMode(w,3860),GnoMode(w,4028),GnoMode(w,4196));});
 ImTimer(w,0x134,.83f);ImTimer(w,0x13c,GnoMode(w,2460,1));}
static void GnoLaunch(GnoUser& s){void* w=s.weapon.priv;if(F<int>((unsigned char*)w,0x168)<=0){GnoStopCharge(s);return;}--F<int>((unsigned char*)w,0x168);GnoStopCharge(s);s.next=Now()+GnoMode(w,2460,1);s.charge=Now()+GnoProp(w,3132,.6f)+GnoMode(w,2964,30);GnoAnim(s,8,27/30.f,1);GnoBuff(s);V3 aim=J1Aim(s.owner.edict),eye=Eye(s.owner.edict),at=eye+aim*48;TraceResult launchTrace={};Trace(eye,at,s.owner.edict,0,launchTrace);at=Vec(launchTrace.vecEndPos);auto fx=GnoFx(at,s.tier==5?"models/ef_gnomepistol6C_trail.mdl":"models/ef_gnomepistolC_trail.mdl",.25f,GnoProp(w,6260,3),51,true);
 if(FvValid(fx))F<V3>(Vars(fx.edict),EV_ANGLES)={-PitchOf(aim),YawOf(aim),0};
 g_gnoRocks.push_back({s.owner,s.weapon,fx,s.tier,at,aim*GnoProp(w,6148,950),Now(),Now()+GnoProp(w,6260,3),GnoProp(w,6316,50)*SF_METER});SfSound(s.owner.edict,"weapons/gnomepistol6_2.wav");ImTimer(w,0x134,.9f);ImTimer(w,0x13c,GnoMode(w,2460,1));}
static void __fastcall GnoSecondary(void* w,void*){auto s=GnoState(w);if(!s||s->tier==0||!GnoActive(*s)||F<int>((unsigned char*)w,0x174)||F<int>((unsigned char*)w,0x168)<=0||Now()<s->next)return;if(s->tier<3){GnoBurst(*s);return;}if(s->charging)return;s->charging=true;s->started=Now();GnoAnim(*s,5,25/30.f,3);F<float>((unsigned char*)w,0x22c)=Now();F<float>((unsigned char*)w,0x230)=Now()+25/30.f;if(s->tier==5)GnoLoop(*s,"weapons/gnomepistol6_spin.wav");}
static void __fastcall GnoPrimary(void* w,void* edx){
 auto s=GnoState(w);if(!s)return;if(s->charging){GnoStopCharge(*s);s->seq=-1;F<int>((unsigned char*)w,0x1c0)=0;}
 GnoShot shot={s->owner.edict,Eye(s->owner.edict),0,{}};auto previous=g_gnoShot;int clip=F<int>((unsigned char*)w,0x160);int tier=s->tier;
 g_gnoShot=&shot;
 __try{g_gnoPrimary[tier](w,edx);}__finally{g_gnoShot=previous;}
 // Empty clicks, reloads and cooldown checks must not emit hits or extra damage.
 if(clip<=F<int>((unsigned char*)w,0x160))return;
 s=GnoState(w);if(!s)return;for(int i=0;i<shot.count;++i)GnoPrimaryImpact(*s,shot.hits[i]);
}
static void GnoInput(GnoUser& s,int buttons)
{
 bool right=(buttons&SF_IN_ATTACK2)!=0;
 if(!GnoActive(s)||F<int>((unsigned char*)s.weapon.priv,0x174)){GnoStopCharge(s);s.seq=-1;s.rightWasDown=right;return;}
 if((buttons&1)&&s.charging){GnoStopCharge(s);s.seq=-1;}
 if(right&&!(buttons&1)&&!s.charging&&(!s.rightWasDown||s.tier<3))GnoSecondary(s.weapon.priv,nullptr);
if(s.charging){float elapsed=Now()-s.started,hold=GnoMode(s.weapon.priv,5756,1.5f);if(!(buttons&SF_IN_ATTACK2)){if(elapsed>=hold)GnoLaunch(s);else GnoBurst(s);}else if(elapsed>=hold&&s.seq!=7){GnoAnim(s,7,1,5);GnoLoop(s,"weapons/gnomepistol6_spin.wav",true);if(s.tier==5)GnoLoop(s,"weapons/gnomepistol6_charging_start.wav");GnoLoop(s,s.tier==5?"weapons/gnomepistol6_charging.wav":"weapons/gnomepistol_charging.wav");}else if(elapsed>=25/30.f&&elapsed<hold&&s.seq==5)GnoAnim(s,6,1,4);}
 if(s.charging)ImTimer(s.weapon.priv,0x144,1.1f);
 s.rightWasDown=right;
}
static void __fastcall GnoPost(void* w,void* edx)
{
 auto s=GnoState(w);if(!s)return;auto v=Vars(s->owner.edict);int right=F<int>(v,SF_EV_BUTTON)&SF_IN_ATTACK2;
 GnoInput(*s,F<int>(v,SF_EV_BUTTON));
 // Own RMB before the generic ItemPostFrame can consume its button bit.
 F<int>(v,SF_EV_BUTTON)&=~SF_IN_ATTACK2;
 __try{g_gnoPost[s->tier](w,edx);}__finally{F<int>(v,SF_EV_BUTTON)|=right;}
}
static void GnoExplode(const GnoRock& a){void* w=a.weapon.priv;GnoFeedback(a.at,a.tier,w,true);float radius=GnoMode(w,6372,5)*SF_METER;ForEntitiesNear(a.at,radius+64,[&](void* e){if(!SfDamageTarget(e,a.owner.edict)||!RvInRadius(e,a.at,radius)||!FvSight(a.at,e,a.owner.edict))return;GnoHit(e,a.owner,w,GnoMode(w,5924),a.tier);GnoBanSkills(e,GnoMode(w,8724));FvSlowEnemy(e,GnoMode(w,7884),GnoMode(w,8052),GnoMode(w,8220));});g_gnoPulls.push_back({a.owner,a.weapon,a.at,Now()+GnoMode(w,7324,1),Now()});}
static void GnoFrame(){if(!g_gnoInstalled)return;float now=Now();g_gnoBans.erase(std::remove_if(g_gnoBans.begin(),g_gnoBans.end(),[&](const GnoBan& b){if(!FvValid(b.target)||!Alive(b.target.edict)||now>=b.until){FvKillFx(b.fx);return true;}if(FvValid(b.fx))PhMove(b.fx,Center(b.target.edict)+V3{0,0,48});return false;}),g_gnoBans.end());for(int i=1;i<=32;++i){void* e=SfPlayerAt(i),*w=nullptr;if(!e||!Alive(e))continue;SfActiveClass(e,&w);if(GnoTier(w)>=0)GnoState(w);}
 for(size_t i=0;i<g_gnoUsers.size();){auto& s=g_gnoUsers[i];if(!GnoOwns(s)){if(FvValid(s.weapon))GnoStopCharge(s);g_gnoUsers.erase(g_gnoUsers.begin()+i);continue;}auto w=(unsigned char*)s.weapon.priv,v=Vars(s.owner.edict);int buttons=F<int>(v,SF_EV_BUTTON);
  if(s.tier>0){int& sp=F<int>(w,0x168);int cap=(int)GnoMode(w,2628);sp=(std::max)(0,(std::min)(sp,cap));if(sp>=cap)s.charge=now+GnoMode(w,2964,30);else if(now>=s.charge){sp=(std::min)(cap,sp+(int)GnoMode(w,2796,1));static int reports=0;if(reports++<16)Log("Gnoass recharge: tier=%d SP=%d/%d",s.tier+1,sp,cap);s.charge=now+GnoMode(w,2964,30);}}
  if(!GnoActive(s)||F<int>(w,0x174)){GnoStopCharge(s);s.seq=-1;}
  if(!s.charging&&s.seq>=0&&now>=s.animUntil){GnoAnim(s,0,1.8f,0);s.seq=-1;}
  bool ground=(F<int>(v,EV_FLAGS)&SF_FL_ONGROUND)!=0;if(ground)s.airJump=false;
  if(now<s.buffUntil){float speed=s.baseSpeed+GnoMode(w,5036,20);if(F<float>(v,EV_MAXSPEED)<=speed)F<float>(v,EV_MAXSPEED)=speed;if((buttons&2)&&!(s.buttons&2)&&!ground&&!s.ground&&!s.airJump&&GnoMode(w,4868,1)>0){F<float>(v,EV_VELOCITY+8)=268.328f;s.airJump=true;}}else if(s.buffUntil){float speed=s.baseSpeed+GnoMode(w,5036,20);if(fabsf(F<float>(v,EV_MAXSPEED)-speed)<.1f)F<float>(v,EV_MAXSPEED)=s.baseSpeed;s.buffUntil=0;}
  s.ground=ground;s.buttons=buttons;++i;
 }
 for(size_t i=0;i<g_gnoDebris.size();){auto& d=g_gnoDebris[i];if(!FvValid(d.fx)||now>=d.until){FvKillFx(d.fx);g_gnoDebris.erase(g_gnoDebris.begin()+i);continue;}
  float dt=(std::max)(0.f,(std::min)(.1f,now-d.last));d.last=now;V3 next=d.at+d.velocity*dt;TraceResult tr={};Trace(d.at,next,d.fx.edict,1,tr);d.at=Vec(tr.vecEndPos);
  if(tr.flFraction<1){V3 normal=Vec(tr.vecPlaneNormal);float dot=d.velocity.x*normal.x+d.velocity.y*normal.y+d.velocity.z*normal.z;
   if(d.blast&&dot< -60&&now>=d.soundAt&&now>=g_gnoDebrisSoundAt){
    static const char* samples[]={"debris/concrete1.wav","debris/concrete2.wav","debris/concrete3.wav"};
    int sample=(int)GnoRandom(0,2.999f);float volume=(std::max)(.15f,(std::min)(.6f,-dot/600));
    ((EmitSoundFn)(MP_EMIT_SOUND+g_mpDelta))(d.fx.edict,4,samples[sample],volume,.8f,0,100);
    d.soundAt=now+.12f;g_gnoDebrisSoundAt=now+.035f;
   }
   d.velocity=(d.velocity-normal*(2*dot))*.35f;d.at=d.at+normal;}
  d.velocity.z-=800*d.gravity*dt;d.angles=d.angles+d.spin*dt;PhMove(d.fx,d.at);F<V3>(Vars(d.fx.edict),EV_ANGLES)=d.angles;
  float fade=(d.until-now)/.15f;if(fade<1){F<int>(Vars(d.fx.edict),SF_EV_RENDERMODE)=2;F<float>(Vars(d.fx.edict),SF_EV_RENDERAMT)=255*(std::max)(0.f,fade);}++i;
 }
 for(size_t i=0;i<g_gnoRocks.size();){auto& a=g_gnoRocks[i];if(!FvValid(a.owner)||!FvValid(a.weapon)){FvKillFx(a.fx);g_gnoRocks.erase(g_gnoRocks.begin()+i);continue;}float dt=(std::max)(0.f,(std::min)(.1f,now-a.last));a.last=now;V3 next=a.at+a.velocity*dt;TraceResult tr={};Trace(a.at,next,a.owner.edict,0,tr);a.remaining-=Len(next-a.at);a.at=Vec(tr.vecEndPos);a.velocity.z-=800*GnoProp(a.weapon.priv,6204,.0001f)*dt;if(FvValid(a.fx)){PhMove(a.fx,a.at);F<V3>(Vars(a.fx.edict),EV_ANGLES)={-PitchOf(a.velocity),YawOf(a.velocity),0};}
  if(tr.flFraction<1||now>=a.until||a.remaining<=0){GnoExplode(a);FvKillFx(a.fx);g_gnoRocks.erase(g_gnoRocks.begin()+i);}else ++i;
 }
 for(size_t i=0;i<g_gnoPulls.size();){auto& a=g_gnoPulls[i];if(!FvValid(a.owner)||!FvValid(a.weapon)||now>=a.until){g_gnoPulls.erase(g_gnoPulls.begin()+i);continue;}if(now<a.next){++i;continue;}void* w=a.weapon.priv;a.next=now+GnoMode(w,7492,.1f);float radius=GnoMode(w,6372,5)*SF_METER;ForEntitiesNear(a.at,radius+64,[&](void* e){if(!SfEnemy(e,a.owner.edict)||!RvInRadius(e,a.at,radius)||!FvSight(a.at,e,a.owner.edict))return;V3 d=a.at-Center(e);float n=Len(d);if(n>8&&!SfBoss(e)){V3 velocity=d*GnoMode(w,7660);F<V3>(Vars(e),EV_VELOCITY)=velocity;}});++i;}
}
static float SafeGnoBeforeDamage(void* victim,float damage){__try{for(auto& s:g_gnoUsers)if(s.owner.priv==victim&&GnoOwns(s)&&Now()<s.immuneUntil)return 0;return damage;}__except(EXCEPTION_EXECUTE_HANDLER){return damage;}}
static void GnoPrecache(PrecacheFn model,PrecacheFn sound){if(!g_gnoInstalled)return;for(const char* m:{"models/ef_gnomepistol_B01.mdl","models/ef_gnomepistol6_B01.mdl","models/gibs_gnomepistol6_B01.mdl","models/rockgibs.mdl","models/ef_gnomepistolC_trail.mdl","models/ef_gnomepistolC_absorb.mdl","models/ef_gnomepistol6C_trail.mdl","models/ef_gnomepistol6C_absorb.mdl","sprites/ef_gnomepistolChit02.spr","sprites/ef_gnomepistol6Chit02.spr","sprites/skillban_head.spr"})model(m);for(const char* s:{"weapons/gnomepistol_charging.wav","weapons/gnomepistol6_charging.wav","weapons/gnomepistol6_charging_start.wav","weapons/gnomepistol6_spin.wav","weapons/gnomepistol6_2.wav","weapons/gnomepistol6_exp1.wav","weapons/gnomepistol6_exp2.wav","debris/concrete1.wav","debris/concrete2.wav","debris/concrete3.wav"})sound(s);g_gnoDebrisSoundAt=0;g_gnoDebris.clear();g_gnoUsers.clear();g_gnoRocks.clear();g_gnoPulls.clear();g_gnoBans.clear();}
static void FixGnoass(DWORD delta){if(g_gnoInstalled)return;int count=0;for(int variant=0;variant<2;++variant)for(int i=0;i<6;++i){auto vt=(void**)((variant?GNO_TEMPLATE_TABLES[i]:GNO_TABLES[i])+delta);if(!Readable(vt,210*4)||vt[167]!=(void*)((i<3?0x10ca86d0:0x10ca9410)+delta))continue;DWORD old;if(!VirtualProtect(vt,210*4,PAGE_READWRITE,&old))continue;g_gnoPrimary[i]=(WeaponFn)vt[167];g_gnoPost[i]=(WeaponFn)vt[111];vt[111]=(void*)GnoPost;vt[167]=(void*)GnoPrimary;vt[168]=(void*)GnoSecondary;VirtualProtect(vt,210*4,old,&old);++count;}g_gnoInstalled=count==12;
 if(g_gnoInstalled){auto traceSlot=&((void**)(MP_ENGFUNCS+delta))[ENG_TRACELINE];DWORD old;
  if(Readable(traceSlot,4)&&*traceSlot&&VirtualProtect(traceSlot,4,PAGE_READWRITE,&old)){g_gnoTraceOriginal=(TraceLineFn)*traceSlot;InterlockedExchangePointer(traceSlot,(void*)GnoTraceLine);VirtualProtect(traceSlot,4,old,&old);}
  else Log("Gnoass primary impact capture unavailable");}
 Log("Gnoass I-VI revision10: native primary + impact splash/debris; Burst/Vortex debris, marker, SP recharge, movement and VI protection on %d tables",count);}
static DWORD g_gnocDelta=0;static WeaponFn g_gnocPost[6]={};
static int GnoClientTier(void* w){if(!w||!Readable(w,4))return -1;for(int i=0;i<6;++i)if(*(DWORD*)w==GNO_CLIENT_TABLES[i]+g_gnocDelta||*(DWORD*)w==GNO_CLIENT_TEMPLATES[i]+g_gnocDelta)return i;return -1;}
static void __fastcall GnoClientSecondary(void*,void*){}
static void GnoSyncClientState(void* w,const GnoUser& s){
 auto dst=(unsigned char*)w,src=(unsigned char*)s.weapon.priv;
 for(int off:{0x168,0x1c0})F<int>(dst,off)=F<int>(src,off);
 // Lower tiers use these offsets for native model paths and deploy data.
 if(s.tier>=3)for(int off:{0x228,0x22c,0x230})F<int>(dst,off)=F<int>(src,off);
}
static void __fastcall GnoClientPost(void* w,void* edx){int tier=GnoClientTier(w);if(tier<0)return;auto get=*(CqcEntityFn*)(0x3a83a68+g_gnocDelta);auto local=get?get():nullptr;int index=local&&Readable(local,4)?F<int>(local,0):0;GnoUser* s=nullptr;for(auto& a:g_gnoUsers)if(a.tier==tier&&GnoActive(a)&&SfIndex(a.owner.edict)==index){s=&a;break;}
 if(s)GnoSyncClientState(w,*s);if(!s){g_gnocPost[tier](w,edx);return;}auto v=Vars(s->owner.edict);int right=F<int>(v,SF_EV_BUTTON)&SF_IN_ATTACK2;F<int>(v,SF_EV_BUTTON)&=~SF_IN_ATTACK2;
 __try{g_gnocPost[tier](w,edx);}__finally{F<int>(v,SF_EV_BUTTON)|=right;}GnoSyncClientState(w,*s);
 if(s->seq>=0&&*(int*)(0x3b636f4+g_gnocDelta)&&*(int*)(0x3b6371c+g_gnocDelta)!=s->seq){auto vt=*(void***)w;((void(__fastcall*)(void*,void*,int,int))vt[165])(w,nullptr,s->seq,1);}
}
static void FixGnoassClient(HMODULE client){DWORD delta=(DWORD)client-0x1900000;if(g_gnocPost[0]&&delta==g_gnocDelta)return;int count=0;for(int variant=0;variant<2;++variant)for(int i=0;i<6;++i){auto vt=(void**)((variant?GNO_CLIENT_TEMPLATES[i]:GNO_CLIENT_TABLES[i])+delta);DWORD primary=i==0?0x20680d0:i<3?0x2068bb0:0x2069010;if(!Readable(vt,209*4)||vt[167]!=(void*)(primary+delta))continue;DWORD old;if(!VirtualProtect(vt,209*4,PAGE_READWRITE,&old))continue;g_gnocDelta=delta;g_gnocPost[i]=(WeaponFn)vt[111];vt[111]=(void*)GnoClientPost;vt[168]=(void*)GnoClientSecondary;VirtualProtect(vt,209*4,old,&old);++count;}Log("Gnoass revision10: authoritative Spirit Energy, B/C animation sync on %d client tables",count);}
