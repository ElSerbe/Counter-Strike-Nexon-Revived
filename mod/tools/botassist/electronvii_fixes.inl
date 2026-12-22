// Electron-VII: native primary/deploy retain the 45/paired-35 shot counter.
// Restore its omitted award callback and tap/charge/release projectile path.
static const DWORD EL7_TABLES[]={0x11874d28,0x11874624};
static const DWORD EL7_CLIENT_TABLES[]={0x301b75c,0x301b074};
static WeaponFn g_el7Post=nullptr,g_el7Secondary=nullptr;
struct El7User{FvIdentity owner,weapon;bool held=false,charging=false;float started=0,next=0,animUntil=0;int seq=-1;};
struct El7Ball{FvIdentity owner,weapon,fx;V3 at,velocity;float last,until,nextMini;bool charged;};
struct El7Field{FvIdentity owner,weapon,fx;V3 at;float until,nextTick;bool mini;float damageScale;};
static El7User g_el7[33];
static std::vector<El7Ball> g_el7Balls;
static std::vector<El7Field> g_el7Fields;
static bool El7Weapon(void* w){return w&&Readable(w,0x238)&&(*(DWORD*)w==EL7_TABLES[0]+g_mpDelta||*(DWORD*)w==EL7_TABLES[1]+g_mpDelta);}
static bool El7Owns(const FvIdentity& owner,const FvIdentity& weapon){return FvValid(owner)&&Alive(owner.edict)&&FvValid(weapon)&&El7Weapon(weapon.priv)&&TmOwner(weapon.priv)==owner.edict;}
static bool El7Active(const El7User& s){return El7Owns(s.owner,s.weapon)&&CustomActiveItem((unsigned char*)s.owner.priv)==s.weapon.priv;}
static void El7Cancel(El7User& s){if(FvValid(s.weapon)){F<float>((unsigned char*)s.weapon.priv,0x230)=-1;F<float>((unsigned char*)s.weapon.priv,0x234)=0;}s.charging=false;s.seq=-1;s.animUntil=0;}
static El7User* El7State(void* w){
 if(!El7Weapon(w))return nullptr;auto owner=TmOwner(w);int index=owner?SfIndex(owner):0;if(index<1||index>32||!Alive(owner))return nullptr;
 auto& s=g_el7[index];if(!El7Owns(s.owner,s.weapon)||s.owner.edict!=owner||s.weapon.priv!=w){El7Cancel(s);s=El7User();s.owner=FvId(owner);s.weapon=TmWeaponId(w);}return &s;
}
static void El7Anim(El7User& s,int seq,float life){s.seq=seq;s.animUntil=Now()+life;if(g_sendWeaponAnim)g_sendWeaponAnim(s.weapon.priv,nullptr,seq,0);F<int>(Vars(s.owner.edict),EV_WEAPONANIM)=seq;ImTimer(s.weapon.priv,0x144,life);}
static void __fastcall El7Award(void* w,void*,void*){
 if(!El7Weapon(w))return;int cap=F<int>((unsigned char*)w,0x22c);if(cap<=0)cap=(int)KraProp(w,2572,3);
 int& sp=F<int>((unsigned char*)w,0x168);sp=(std::max)(0,(std::min)(cap,sp+1));
}
static void El7FieldAt(const FvIdentity& owner,const FvIdentity& weapon,V3 at,bool mini,bool charged=false){
 if(!El7Owns(owner,weapon)||g_el7Fields.size()>=128)return;V3 floor;if(TmFloor(at,owner.edict,floor))at=floor;
 void* w=weapon.priv;float life=KraProp(w,mini?4308:3076,mini?1.7f:5.f);
 auto fx=PhFx(at,mini?"models/ef_lightningmg36_l1.mdl":"models/ef_lightningmg36_l2.mdl",life,KraProp(w,mini?4532:3300,1));
 KraFxAnim(fx,0,mini?21:109,true,KraProp(w,mini?4588:3356,1));
 if(FvValid(fx))F<float>(Vars(fx.edict),SF_EV_RENDERAMT)=KraProp(w,mini?4476:3244,200);
 if(mini){static const char* samples[]={"weapons/lightningmg36_lightning1.wav","weapons/lightningmg36_lightning2.wav","weapons/lightningmg36_lightning3.wav","weapons/lightningmg36_lightning4.wav"};AsuSound(at,samples[rand()%4],4.5f);}
 else AsuSound(at,"weapons/lightningmg36_lightning_all.wav",10.8f);
 g_el7Fields.push_back({owner,weapon,fx,at,Now()+life,Now(),mini,!mini&&charged?3.f:1.f});
}
static void El7Impact(const El7Ball& b){
 if(!El7Owns(b.owner,b.weapon))return;auto fx=PhFx(b.at,"sprites/ef_lightningmg36_explo.spr",14/30.f,KraProp(b.weapon.priv,3860,1.5f),14);
 if(FvValid(fx))F<float>(Vars(fx.edict),SF_EV_RENDERAMT)=KraProp(b.weapon.priv,3804,200);El7FieldAt(b.owner,b.weapon,b.at,false,b.charged);
}
static void El7Launch(El7User& s){
 auto w=(unsigned char*)s.weapon.priv;int& sp=F<int>(w,0x168);if(sp<=0){El7Cancel(s);return;}
 bool charged=Now()-s.started>=KraProp(w,2684,.5f);V3 eye=Eye(s.owner.edict),aim=J1Aim(s.owner.edict);TraceResult tr={};Trace(eye,eye+aim*24,s.owner.edict,0,tr);
 float life=KraProp(w,3748,3);El7Ball b={s.owner,s.weapon,{},Vec(tr.vecEndPos),aim*KraProp(w,3524,1000),Now(),Now()+life,Now()+KraProp(w,3916,.2f),charged};
 --sp;El7Cancel(s);s.next=Now()+KraProp(w,2628,.7f);El7Anim(s,4,26/30.f);
 SfSound(s.owner.edict,"weapons/lightningmg36-2.wav");ImTimer(w,0x134,KraProp(w,2628,.7f));ImTimer(w,0x13c,KraProp(w,2628,.7f));
 if(tr.flFraction<1||tr.fStartSolid||tr.fAllSolid){El7Impact(b);return;}
 b.fx=PhFx(b.at,"sprites/ef_lightningmg36_missile.spr",life,KraProp(w,3636,.35f),18,true);
 if(FvValid(b.fx))F<float>(Vars(b.fx.edict),SF_EV_RENDERAMT)=KraProp(w,3580,200);
 for(auto& fx:g_sfFx)if(fx.edict==b.fx.edict){fx.fps=30*KraProp(w,3692,2);break;}
 g_el7Balls.push_back(b);
}
static void __fastcall El7Secondary(void* w,void* edx){
 auto s=El7State(w);if(!s||!El7Active(*s)||s->charging||Now()<s->next||F<int>((unsigned char*)w,0x168)<=0||F<int>((unsigned char*)w,0x174)||F<float>((unsigned char*)w,0x134)>0||F<float>((unsigned char*)w,0x13c)>0)return;
 F<float>((unsigned char*)w,0x230)=-1;g_el7Secondary(w,edx);s->charging=true;s->started=Now();s->seq=5;s->animUntil=Now()+KraProp(w,2684,.5f);ImTimer(w,0x134,.05f);
}
static void __fastcall El7Post(void* w,void* edx){
 auto s=El7State(w);if(!s){g_el7Post(w,edx);return;}int& buttons=F<int>(Vars(s->owner.edict),SF_EV_BUTTON);bool held=(buttons&SF_IN_ATTACK2)!=0;s->held=held;
 if(held&&!s->charging)El7Secondary(w,edx);
 bool wasCharging=s->charging;
 if(s->charging){
  if(F<int>((unsigned char*)w,0x174))El7Cancel(*s);
  else if(!held)El7Launch(*s);
  else{float age=Now()-s->started,hold=KraProp(w,2684,.5f);if(age>=hold&&s->seq==5)El7Anim(*s,6,16/30.f);else if(age>=hold+16/30.f&&s->seq==6)El7Anim(*s,7,31/30.f);else if(s->seq==7&&Now()>=s->animUntil)El7Anim(*s,7,31/30.f);ImTimer(w,0x134,.05f);ImTimer(w,0x144,1);}
 }
 int mask=SF_IN_ATTACK2|((held||wasCharging)?(1|8192):0),clip=F<int>((unsigned char*)w,0x160);
 auto masked=RepairMaskButtons(s->owner.priv,false,mask);
 __try{g_el7Post(w,edx);}__finally{RepairRestoreButtons(masked);}
 if(F<int>((unsigned char*)w,0x160)<clip||F<int>((unsigned char*)w,0x174)){s->seq=-1;s->animUntil=0;}
}
static void El7Frame(){
 if(!g_el7Post)return;float now=Now();for(auto& s:g_el7)if(s.owner.edict){if(!El7Active(s)){El7Cancel(s);s=El7User();}else if(!s.charging&&s.seq>=0&&now>=s.animUntil){s.seq=-1;if(g_sendWeaponAnim)g_sendWeaponAnim(s.weapon.priv,nullptr,0,0);}}
 for(size_t i=0;i<g_el7Balls.size();){auto& b=g_el7Balls[i];if(!El7Owns(b.owner,b.weapon)){FvKillFx(b.fx);g_el7Balls.erase(g_el7Balls.begin()+i);continue;}
  float end=(std::min)(now,b.until);bool hit=false;int steps=0;
  // Fixed small sweeps keep path fields evenly spaced and stop at the first hit,
  // including a slow server frame that crosses a mini-field deadline.
  while(b.last<end&&steps++<160){float next=(std::min)(end,b.last+.02f);if(b.charged&&b.nextMini>b.last)next=(std::min)(next,b.nextMini);
   V3 to=b.at+b.velocity*(next-b.last);TraceResult best={};Trace(b.at,to,b.owner.edict,0,best);
   float radius=KraProp(b.weapon.priv,3468,.4f);V3 side={-b.velocity.y,b.velocity.x,0};float len=Len(side);side=len>.01f?side*(radius/len):V3{radius,0,0};
   for(V3 offset:{side,side*-1,V3{0,0,radius},V3{0,0,-radius}}){TraceResult tr={};Trace(b.at+offset,to+offset,b.owner.edict,0,tr);if(!tr.fStartSolid&&!tr.fAllSolid&&tr.flFraction<best.flFraction){best=tr;V3 center=Vec(tr.vecEndPos)-offset;best.vecEndPos[0]=center.x;best.vecEndPos[1]=center.y;best.vecEndPos[2]=center.z;}}
   b.at=Vec(best.vecEndPos);b.last=next;if(best.flFraction<1||best.fStartSolid||best.fAllSolid){hit=true;break;}
   if(b.charged&&next>=b.nextMini){El7FieldAt(b.owner,b.weapon,b.at,true);b.nextMini+= (std::max)(.02f,KraProp(b.weapon.priv,3916,.2f));}
  }
  PhMove(b.fx,b.at);if(hit){El7Impact(b);FvKillFx(b.fx);g_el7Balls.erase(g_el7Balls.begin()+i);}else if(now>=b.until){FvKillFx(b.fx);g_el7Balls.erase(g_el7Balls.begin()+i);}else ++i;
 }
 for(size_t i=0;i<g_el7Fields.size();){auto& f=g_el7Fields[i];if(!El7Owns(f.owner,f.weapon)||now>=f.until){FvKillFx(f.fx);g_el7Fields.erase(g_el7Fields.begin()+i);continue;}
  void* w=f.weapon.priv;float fade=KraProp(w,f.mini?4644:3412,.125f);if(FvValid(f.fx))F<float>(Vars(f.fx.edict),SF_EV_RENDERAMT)=KraProp(w,f.mini?4476:3244,200)*(std::min)(1.f,(f.until-now)/(std::max)(.01f,fade));
  if(now>=f.nextTick){float tick=(std::max)(.01f,KraProp(w,f.mini?4140:2908,.3f));f.nextTick=now+tick;float radius=KraProp(w,f.mini?4420:3188,f.mini?2.f:6.f)*SF_METER,height=KraProp(w,f.mini?4364:3132,6)*SF_METER;
   ForEntitiesNear(f.at,radius+height+64,[&](void* enemy){if(!SfDamageTarget(enemy,f.owner.edict))return;V3 d=Center(enemy)-f.at;float flat=sqrtf(d.x*d.x+d.y*d.y);if(flat>radius||d.z< -16||d.z>height||!FvSight(f.at+V3{0,0,12},enemy,f.owner.edict))return;
    float damage=KraMode(w,f.mini?3972:2740)*f.damageScale;DhBlood(enemy,f.owner.edict,damage);FvDeal(enemy,f.owner.edict,damage,false,w);if(Alive(enemy))FvSlowEnemy(enemy,tick+.05f,KraProp(w,f.mini?4196:2964,150),KraProp(w,f.mini?4252:3020,1));
   });
  }++i;
 }
}
static void El7Precache(PrecacheFn model,PrecacheFn sound){
 if(!g_el7Post)return;for(auto m:{"models/ef_lightningmg36_l1.mdl","models/ef_lightningmg36_l2.mdl","sprites/ef_lightningmg36_missile.spr","sprites/ef_lightningmg36_explo.spr"})model(m);
 for(auto s:{"weapons/lightningmg36-2.wav","weapons/lightningmg36_idle1.wav","weapons/lightningmg36_idle2.wav","weapons/lightningmg36_idle3.wav","weapons/lightningmg36_lightning1.wav","weapons/lightningmg36_lightning2.wav","weapons/lightningmg36_lightning3.wav","weapons/lightningmg36_lightning4.wav","weapons/lightningmg36_lightning_all.wav"})sound(s);
 for(auto& s:g_el7)s=El7User();g_el7Balls.clear();g_el7Fields.clear();
}
static void FixElectronVII(DWORD delta){
 if(g_el7Post)return;int count=0;for(auto address:EL7_TABLES){auto vt=(void**)(address+delta);if(!Readable(vt,210*4)||vt[111]!=(void*)(0x10e6d870+delta)||vt[162]!=(void*)(0x10657840+delta)||vt[168]!=(void*)(0x10e6d7a0+delta))continue;
  DWORD old;if(!VirtualProtect(vt,210*4,PAGE_READWRITE,&old))continue;g_el7Post=(WeaponFn)vt[111];g_el7Secondary=(WeaponFn)vt[168];vt[111]=(void*)El7Post;vt[162]=(void*)El7Award;vt[168]=(void*)El7Secondary;VirtualProtect(vt,210*4,old,&old);++count;
 }Log("Electron-VII revision2: charged impact zone deals 3x tap damage; native primary/45-or-35 shot charge retained on %d tables",count);
}
static DWORD g_el7cDelta=0;static WeaponFn g_el7cPost=nullptr;
static void __fastcall El7ClientSecondary(void*,void*){}
static void __fastcall El7ClientPost(void* w,void* edx){
 auto get=*(CqcEntityFn*)(0x3a83a68+g_el7cDelta);auto local=get?get():nullptr;int index=local&&Readable(local,4)?F<int>(local,0):0;El7User* s=index>=1&&index<=32&&El7Active(g_el7[index])?&g_el7[index]:nullptr;
 auto player=F<unsigned char*>((unsigned char*)w,0xd0);bool right=(RepairPredictedButtons(w)&SF_IN_ATTACK2)!=0;
 if(!s){auto masked=RepairMaskButtons(player,true,right?1:0);__try{g_el7cPost(w,edx);}__finally{RepairRestoreButtons(masked);}return;}for(int off:{0x168,0x224,0x228,0x22c,0x230,0x234})F<int>((unsigned char*)w,off)=F<int>((unsigned char*)s->weapon.priv,off);
 int mask=SF_IN_ATTACK2|((right||s->charging)?(1|8192):0);auto masked=RepairMaskButtons(player,true,mask);
 __try{g_el7cPost(w,edx);}__finally{RepairRestoreButtons(masked);}
 for(int off:{0x168,0x224,0x228,0x22c,0x230,0x234})F<int>((unsigned char*)w,off)=F<int>((unsigned char*)s->weapon.priv,off);
 if(s->seq>=0&&*(int*)(0x3b636f4+g_el7cDelta)&&*(int*)(0x3b6371c+g_el7cDelta)!=s->seq){auto vt=*(void***)w;((void(__fastcall*)(void*,void*,int,int))vt[165])(w,nullptr,s->seq,1);}
}
static void FixElectronVIIClient(HMODULE client){DWORD delta=(DWORD)client-0x1900000;if(g_el7cPost&&g_el7cDelta==delta)return;int count=0;
 for(auto address:EL7_CLIENT_TABLES){auto vt=(void**)(address+delta);if(!Readable(vt,210*4)||vt[111]!=(void*)(0x21aeab0+delta)||vt[168]!=(void*)(0x21ae9c0+delta))continue;DWORD old;if(!VirtualProtect(vt,210*4,PAGE_READWRITE,&old))continue;
  g_el7cDelta=delta;g_el7cPost=(WeaponFn)vt[111];vt[111]=(void*)El7ClientPost;vt[168]=(void*)El7ClientSecondary;VirtualProtect(vt,210*4,old,&old);++count;
 }Log("Electron-VII revision2: predicted SP/charge animations synchronized; original charge sound observer retained on %d tables",count);
}
