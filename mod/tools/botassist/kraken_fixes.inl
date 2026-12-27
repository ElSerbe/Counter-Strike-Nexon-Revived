// UTS-15 Kraken: retain the native shotgun and shell reload. Restore the
// omitted vortex/field/tentacle path using its own models and native properties.
static const DWORD KRA_TABLES[]={0x11937fec,0x11938388};
static const DWORD KRA_CLIENT_TABLES[]={0x30a3f54,0x30a42bc};
static WeaponFn g_kraSecondary=nullptr,g_kraPost=nullptr;
static bool g_kraInstalled=false;
struct KraUser{FvIdentity owner,weapon;float charge=0,next=0,animUntil=0;};
struct KraBall{FvIdentity owner,weapon,fx;V3 at,velocity;float last,until;};
struct KraField{FvIdentity owner,weapon,target,fx;V3 at,normal,aim;float born,until,nextTick,nextWave,loopAt;int phase=0;};
struct KraWave{FvIdentity owner,weapon;V3 at,normal,directions[6];int count=0;float hitAt=0;};
static std::vector<KraUser> g_kraUsers;
static std::vector<KraBall> g_kraBalls;
static std::vector<KraField> g_kraFields;
static std::vector<KraWave> g_kraWaves;
static float g_kraScanAt=0;
static bool KraWeapon(void* w){return w&&Readable(w,0x238)&&(*(DWORD*)w==KRA_TABLES[0]+g_mpDelta||*(DWORD*)w==KRA_TABLES[1]+g_mpDelta);}
static float KraProp(void* w,int offset,float fallback=0){
 auto prop=F<unsigned char*>((unsigned char*)w,0x204),v=prop?prop+offset:nullptr;
 if(!v||!Readable(v,56)||F<DWORD>(v,28)==F<DWORD>(v,32))return fallback;
 using Getter=float(__fastcall*)(void*,void*,void*,int);
 float n=((Getter)(0x106452d0+g_mpDelta))(prop,nullptr,v,F<int>((unsigned char*)w,0x130));return n==n?n:fallback;
}
static float KraMode(void* w,int offset){return KraProp(w,offset+(CoopMode()?112:(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?56:0));}
static bool KraSource(const FvIdentity& owner,const FvIdentity& weapon){return FvValid(owner)&&Alive(owner.edict)&&FvValid(weapon)&&KraWeapon(weapon.priv);}
static bool KraOwns(const KraUser& s){return KraSource(s.owner,s.weapon)&&TmOwner(s.weapon.priv)==s.owner.edict;}
static bool KraActive(const KraUser& s){return KraOwns(s)&&CustomActiveItem((unsigned char*)s.owner.priv)==s.weapon.priv;}
static KraUser* KraState(void* w){
 if(!KraWeapon(w))return nullptr;void* owner=TmOwner(w);if(!owner||!Alive(owner))return nullptr;
 for(auto& s:g_kraUsers)if(s.weapon.priv==w&&KraOwns(s))return &s;
 KraUser s;s.owner=FvId(owner);s.weapon=TmWeaponId(w);s.charge=Now()+KraProp(w,1452,15);g_kraUsers.push_back(s);return &g_kraUsers.back();
}
static void KraFxAnim(const FvIdentity& fx,int seq,int frames,bool loop,float rate=1){
 if(!FvValid(fx))return;F<int>(Vars(fx.edict),SF_EV_SEQUENCE)=seq;F<float>(Vars(fx.edict),SF_EV_FRAME)=0;
 for(auto& f:g_sfFx)if(f.edict==fx.edict){f.start=Now();f.frames=256;f.fps=30*rate*256/(std::max)(1,frames-1);f.loop=loop;break;}
}
static FvIdentity KraFx(V3 at,const char* model,float scale,float life,int frames,bool loop=false){auto fx=AsuFx(at,model,scale,life,frames,loop);KraFxAnim(fx,0,frames,loop);return fx;}
static void KraSound(const FvIdentity& fx,const char* sample,bool stop=false){
 if(FvValid(fx))((EmitSoundFn)(MP_EMIT_SOUND+g_mpDelta))(fx.edict,4,sample,stop?0.f:1.f,stop?0.f:.8f,stop?32:0,100);
}
static V3 KraSurfaceAngles(V3 n){return {90+PitchOf(n),YawOf(n),0};}
static float KraDot(V3 a,V3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static V3 KraCross(V3 a,V3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
static V3 KraTangent(V3 d,V3 n){d=d-n*KraDot(d,n);float length=Len(d);if(length<.01f){d=KraCross(n,fabsf(n.z)>.9f?V3{0,1,0}:V3{0,0,1});length=Len(d);}return d*(1/(std::max)(.01f,length));}
static V3 KraLegAngles(V3 aim,V3 normal){float pitch=PitchOf(aim),yaw=YawOf(aim),p=pitch/RAD,y=yaw/RAD;V3 up={sinf(p)*cosf(y),sinf(p)*sinf(y),cosf(p)},right={sinf(y),-cosf(y),0};return {pitch,yaw,atan2f(KraDot(normal,right),KraDot(normal,up))*RAD};}

static void KraHit(void* e,const FvIdentity& owner,float damage, void* weapon){if(SfDamageTarget(e,owner.edict)&&damage>0){DhBlood(e,owner.edict,damage);FvDeal(e,owner.edict,damage,false,weapon);}}
static void KraMakeField(const KraBall& ball,const TraceResult& tr){
 void* w=ball.weapon.priv;V3 n=Vec(tr.vecPlaneNormal);if(Len(n)<.1f)n={0,0,1};
 KraField f;f.owner=ball.owner;f.weapon=ball.weapon;f.normal=n;f.aim=ball.velocity;float length=Len(f.aim);if(length>0)f.aim=f.aim*(1/length);
 if(tr.pHit&&SfEnemy(tr.pHit,ball.owner.edict)){f.target=FvId(tr.pHit);f.at=BpFeet(tr.pHit);f.normal={0,0,1};}
 else f.at=Vec(tr.vecEndPos)+n*1.f;
 f.born=Now();f.until=Now()+KraProp(w,1844,4.5f);f.nextTick=f.nextWave=Now();f.loopAt=Now()+12/30.f;
 f.fx=KraFx(f.at,"models/ef_y25s4uts15_leg_range.mdl",KraProp(w,2068,1),f.until-Now(),13);
 if(FvValid(f.fx)){F<V3>(Vars(f.fx.edict),EV_ANGLES)=KraSurfaceAngles(f.normal);F<float>(Vars(f.fx.edict),SF_EV_RENDERAMT)=KraProp(w,1900,255);}
 KraSound(f.fx,"weapons/y25s4uts15_water_start.wav");g_kraFields.push_back(f);
}
static void KraFireEvent(KraUser& s){
 void* w=s.weapon.priv;auto fn=*(PlaybackEventFn*)(MP_PLAYBACK_EVENT+g_mpDelta);unsigned short ev=F<unsigned short>((unsigned char*)w,0x228);
 V3 at=Eye(s.owner.edict),angles=F<V3>(Vars(s.owner.edict),EV_ANGLES);
 if(fn&&ev)fn(0,s.owner.edict,ev,0,&at.x,&angles.x,0,0,0,0,0,7);
 else{if(g_sendWeaponAnim)g_sendWeaponAnim(w,nullptr,7,0);SfSound(s.owner.edict,"weapons/y25s4uts15-2.wav");}
 F<int>(Vars(s.owner.edict),EV_WEAPONANIM)=7;s.animUntil=Now()+20/30.f;ImTimer(w,0x144,20/30.f);F<unsigned char>((unsigned char*)w,0x234)=1;
}
static void __fastcall KraSecondary(void* w,void* edx){
 auto s=KraState(w);if(!s||!KraActive(*s)||Now()<s->next||F<int>((unsigned char*)w,0x174)||F<int>((unsigned char*)w,0x178))return;
 int before=F<int>((unsigned char*)w,0x168);if(before<=0)return;g_kraSecondary(w,edx);int after=F<int>((unsigned char*)w,0x168);if(after>=before)return;
 s=KraState(w);if(!s)return;s->next=Now()+KraProp(w,1732,1);if(before>=(int)KraProp(w,1508,3))s->charge=Now()+KraProp(w,1452,15);
 KraFireEvent(*s);V3 aim=J1Aim(s->owner.edict),eye=Eye(s->owner.edict),at=eye+aim*24;TraceResult tr={};Trace(eye,at,s->owner.edict,0,tr);
 KraBall ball={s->owner,s->weapon,{},Vec(tr.vecEndPos),aim*KraProp(w,1564,1100),Now(),Now()+KraProp(w,1788,3)};
 if(tr.flFraction<1){KraMakeField(ball,tr);return;}
 ball.fx=KraFx(at,"models/ef_y25s4uts15_btrail.mdl",KraProp(w,1676,.33f),KraProp(w,1788,3),21,true);
 if(FvValid(ball.fx))F<V3>(Vars(ball.fx.edict),EV_ANGLES)={-PitchOf(aim),YawOf(aim),0};
 g_kraBalls.push_back(ball);
}
static void __fastcall KraPost(void* w,void* edx){KraState(w);int clip=F<int>((unsigned char*)w,0x160);g_kraPost(w,edx);auto s=KraState(w);if(s&&(F<int>((unsigned char*)w,0x160)<clip||F<int>((unsigned char*)w,0x174)||F<int>((unsigned char*)w,0x178)))s->animUntil=0;}
static void KraSpawnWave(KraField& f){
 void* w=f.weapon.priv;float radius=KraProp(w,3300,7)*SF_METER;std::vector<void*> candidates;
 ForEntitiesNear(f.at,radius+64,[&](void* e){if(SfDamageTarget(e,f.owner.edict)&&RvInRadius(e,f.at,radius)&&FvSight(f.at+f.normal*12,e,f.owner.edict))candidates.push_back(e);});
 std::sort(candidates.begin(),candidates.end(),[&](void* a,void* b){if(SfActor(a)!=SfActor(b))return SfActor(a);return Len(Center(a)-f.at)<Len(Center(b)-f.at);});
 KraWave wave;wave.owner=f.owner;wave.weapon=f.weapon;wave.at=f.at;wave.normal=f.normal;wave.hitAt=Now()+.5f;
 int cap=(std::max)(0,(std::min)(6,(int)KraProp(w,3020,6)));
 for(auto e:candidates){if(wave.count>=cap)break;V3 d=Center(e)-f.at;if(Len(d-f.normal*KraDot(d,f.normal))<1)d=f.aim;d=KraTangent(d,f.normal);
  wave.directions[wave.count++]=d;auto fx=KraFx(f.at,"models/ef_y25s4uts15_leg.mdl",KraProp(w,3524,1.7f),32/30.f,33);if(FvValid(fx))F<V3>(Vars(fx.edict),EV_ANGLES)=KraLegAngles(d,f.normal);
 }
 if(wave.count)g_kraWaves.push_back(wave);
}
static void KraWaveHit(const KraWave& wave){
 void* w=wave.weapon.priv;float width=KraProp(w,3188,180)*.5f,length=KraProp(w,3244,270),height=KraProp(w,2236,3.5f)*SF_METER;
 bool hit=false;ForEntitiesNear(wave.at,length+width+64,[&](void* e){if(!SfDamageTarget(e,wave.owner.edict))return;V3 d=Center(e)-wave.at;float depth=KraDot(d,wave.normal);if(depth< -16||depth>height||!FvSight(wave.at+wave.normal*12,e,wave.owner.edict))return;
  for(int i=0;i<wave.count;++i){V3 aim=wave.directions[i];float along=KraDot(d,aim),across=KraDot(d,KraCross(wave.normal,aim));if(along>=-width&&along<=length&&fabsf(across)<=width){KraHit(e,wave.owner,KraMode(w,3356),w);FvSlowEnemy(e,KraMode(w,2684),KraMode(w,2348),KraMode(w,2516));hit=true;break;}}
 });if(hit)AsuSound(wave.at,"weapons/y25s4uts15_exp.wav",3.1f);
}
static void KraEndField(KraField& f){KraSound(f.fx,"weapons/y25s4uts15_water_loop.wav",true);FvKillFx(f.fx);}
static void KraFrame(){
 if(!g_kraInstalled)return;float now=Now();
 if(now>=g_kraScanAt){g_kraScanAt=now+.5f;ForEntitiesNear({0,0,0},1e6f,[&](void* e){auto w=PrivateOf(e);if(KraWeapon(w))KraState(w);});}
 for(int i=1;i<=32;++i){auto e=SfPlayerAt(i);if(!e||!Alive(e))continue;void* w=nullptr;SfActiveClass(e,&w);if(KraWeapon(w))KraState(w);}
 for(size_t i=0;i<g_kraUsers.size();){auto& s=g_kraUsers[i];if(!KraOwns(s)){g_kraUsers.erase(g_kraUsers.begin()+i);continue;}
  auto w=(unsigned char*)s.weapon.priv;int cap=(std::max)(0,(int)KraProp(w,1508,3)),&sp=F<int>(w,0x168);sp=(std::max)(0,(std::min)(sp,cap));
  if(sp>=cap)s.charge=now+KraProp(w,1452,15);else if(now>=s.charge){++sp;s.charge=now+KraProp(w,1452,15);}
  if(!KraActive(s))s.animUntil=0;else if(s.animUntil&&now>=s.animUntil){s.animUntil=0;if(g_sendWeaponAnim)g_sendWeaponAnim(w,nullptr,0,0);}
  ++i;
 }
 for(size_t i=0;i<g_kraBalls.size();){auto& b=g_kraBalls[i];if(!KraSource(b.owner,b.weapon)||now>=b.until){FvKillFx(b.fx);g_kraBalls.erase(g_kraBalls.begin()+i);continue;}
  float dt=(std::max)(0.f,(std::min)(.1f,now-b.last));b.last=now;V3 next=b.at+b.velocity*dt;TraceResult best={};Trace(b.at,next,b.owner.edict,0,best);
  float radius=KraProp(b.weapon.priv,1676,.33f)*SF_METER;V3 right={-b.velocity.y,b.velocity.x,0};float rlen=Len(right);right=rlen>0?right*(radius/rlen):V3{radius,0,0};
  for(V3 offset:{right,right*-1,V3{0,0,radius},V3{0,0,-radius}}){TraceResult tr={};Trace(b.at+offset,next+offset,b.owner.edict,0,tr);if(!tr.fStartSolid&&!tr.fAllSolid&&tr.flFraction<best.flFraction)best=tr;}
  b.at=Vec(best.vecEndPos);if(FvValid(b.fx))PhMove(b.fx,b.at);
  if(best.flFraction<1){KraMakeField(b,best);FvKillFx(b.fx);g_kraBalls.erase(g_kraBalls.begin()+i);}else ++i;
 }
 for(size_t i=0;i<g_kraFields.size();){auto& f=g_kraFields[i];if(!KraSource(f.owner,f.weapon)||now>=f.until){KraEndField(f);g_kraFields.erase(g_kraFields.begin()+i);continue;}
  void* w=f.weapon.priv;if(FvValid(f.target)&&Alive(f.target.edict)){f.at=BpFeet(f.target.edict);PhMove(f.fx,f.at);}
  float fade=KraProp(w,2012,.5f),age=now-f.born;
  if(now>=f.until-fade&&f.phase!=2){f.phase=2;KraFxAnim(f.fx,2,10,false,KraProp(w,1956,1));KraSound(f.fx,"weapons/y25s4uts15_water_loop.wav",true);AsuSound(f.at,"weapons/y25s4uts15_water_end.wav",3.2f);}
  else if(f.phase==0&&age>=12/30.f){f.phase=1;KraFxAnim(f.fx,1,48,true,KraProp(w,1956,1));KraSound(f.fx,"weapons/y25s4uts15_water_loop.wav");f.loopAt=now+3.2f;}
  else if(f.phase==1&&now>=f.loopAt){KraSound(f.fx,"weapons/y25s4uts15_water_loop.wav");f.loopAt=now+3.2f;}
  if(f.phase==2&&FvValid(f.fx)){F<int>(Vars(f.fx.edict),SF_EV_RENDERMODE)=2;F<float>(Vars(f.fx.edict),SF_EV_RENDERAMT)=KraProp(w,1900,255)*(std::max)(0.f,(f.until-now)/(std::max)(.01f,fade));}
  if(age<KraProp(w,2124,4)&&now>=f.nextTick){f.nextTick=now+KraProp(w,2292,.5f);float radius=KraProp(w,2180,3)*SF_METER,height=KraProp(w,2236,3.5f)*SF_METER;
   ForEntitiesNear(f.at,radius+height+64,[&](void* e){if(!SfDamageTarget(e,f.owner.edict)||!FvSight(f.at+f.normal*12,e,f.owner.edict))return;V3 d=Center(e)-f.at;float h=d.x*f.normal.x+d.y*f.normal.y+d.z*f.normal.z;if(h< -16||h>height||Len(d-f.normal*h)>radius)return;
    KraHit(e,f.owner,KraMode(w,2852),w);FvSlowEnemy(e,KraProp(w,2292,.5f)+.1f,KraMode(w,2348),KraMode(w,2516));
   });
  }
  if(age<KraProp(w,3076,4.5f)&&now>=f.nextWave){f.nextWave=now+KraProp(w,3132,1.5f);KraSpawnWave(f);}
  ++i;
 }
 for(size_t i=0;i<g_kraWaves.size();){auto& wave=g_kraWaves[i];if(!KraSource(wave.owner,wave.weapon)){g_kraWaves.erase(g_kraWaves.begin()+i);continue;}if(now<wave.hitAt){++i;continue;}KraWaveHit(wave);g_kraWaves.erase(g_kraWaves.begin()+i);}
}
static void KraPrecache(PrecacheFn model,PrecacheFn sound){
 if(!g_kraInstalled)return;for(auto name:{"models/ef_y25s4uts15_btrail.mdl","models/ef_y25s4uts15_leg.mdl","models/ef_y25s4uts15_leg_range.mdl"})model(name);
 for(auto name:{"weapons/y25s4uts15-2.wav","weapons/y25s4uts15_water_start.wav","weapons/y25s4uts15_water_loop.wav","weapons/y25s4uts15_water_end.wav","weapons/y25s4uts15_exp.wav"})sound(name);
 g_kraUsers.clear();g_kraBalls.clear();g_kraFields.clear();g_kraWaves.clear();g_kraScanAt=0;
}
static void FixKraken(DWORD delta){
 if(g_kraInstalled)return;int count=0;for(auto address:KRA_TABLES){auto vt=(void**)(address+delta);if(!Readable(vt,210*4)||vt[168]!=(void*)(0x112e85b0+delta)||vt[111]!=(void*)(0x11528830+delta))continue;
  DWORD old;if(!VirtualProtect(vt,210*4,PAGE_READWRITE,&old))continue;g_kraSecondary=(WeaponFn)vt[168];g_kraPost=(WeaponFn)vt[111];vt[168]=(void*)KraSecondary;vt[111]=(void*)KraPost;VirtualProtect(vt,210*4,old,&old);++count;}
 g_kraInstalled=count==2;Log("UTS-15 Kraken revision1: native primary/reload retained; vortex, attached/surface fields, tentacle waves and SP recharge on %d tables",count);
}
static DWORD g_kracDelta=0;static WeaponFn g_kracPost=nullptr;
static bool KraClientWeapon(void* w){return w&&Readable(w,4)&&(*(DWORD*)w==KRA_CLIENT_TABLES[0]+g_kracDelta||*(DWORD*)w==KRA_CLIENT_TABLES[1]+g_kracDelta);}
static void __fastcall KraClientPost(void* w,void* edx){
 if(!KraClientWeapon(w))return;auto get=*(CqcEntityFn*)(0x3a83a68+g_kracDelta);auto local=get?get():nullptr;int index=local&&Readable(local,4)?F<int>(local,0):0;
 g_kracPost(w,edx);for(auto& s:g_kraUsers)if(KraActive(s)&&SfIndex(s.owner.edict)==index){F<int>((unsigned char*)w,0x168)=F<int>((unsigned char*)s.weapon.priv,0x168);
  if(Now()<s.animUntil&&*(int*)(0x3b636f4+g_kracDelta)&&*(int*)(0x3b6371c+g_kracDelta)!=7){auto vt=*(void***)w;((void(__fastcall*)(void*,void*,int,int))vt[165])(w,nullptr,7,1);}break;}
}
static void FixKrakenClient(HMODULE client){DWORD delta=(DWORD)client-0x1900000;if(g_kracPost&&g_kracDelta==delta)return;int count=0;for(auto address:KRA_CLIENT_TABLES){auto vt=(void**)(address+delta);if(!Readable(vt,210*4)||vt[168]!=(void*)(0x2507f70+delta)||vt[111]!=(void*)(0x25cfe00+delta))continue;DWORD old;if(!VirtualProtect(vt,210*4,PAGE_READWRITE,&old))continue;
  g_kracDelta=delta;g_kracPost=(WeaponFn)vt[111];vt[111]=(void*)KraClientPost;VirtualProtect(vt,210*4,old,&old);++count;}Log("UTS-15 Kraken revision1: predicted SP and special animation sync on %d tables",count);
}
