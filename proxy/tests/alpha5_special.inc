/* Real Alpha frame handlers on a synthetic two-team roster. No game process. */
static float ai_axis;
static bool ai_key[10];
static unsigned downs,ups,stops;
static unsigned ai_key_index(unsigned action) {
  switch (action) {
    case A5_FIRE:return 0;
    case A5_ITEM1:return 1;
    case A5_ITEM2:return 2;
    case A5_HORSE_MELEE:return 3;
    case A5_GRENADE:return 4;
    case A5_RELOAD:return 5;
    case A5_PRONE:return 6;
    case A5_SPRINT:return 7;
    case A5_ZOOM:return 8;
    case A5_SUPPORT:return 9;
    default:assert(0);return 4;
  }
}
static float special_read(Addr input,unsigned action) {
  assert(input==repair_mod+A5_INPUTS);
  return ai_key[ai_key_index(action)] ? 1 : action==A5_FIRE ? ai_axis : 0;
}
static void special_axis(Addr input,unsigned action,float v) {
  if (action==A5_MOVE_FB || action==A5_MOVE_LR) { assert(!v);++stops;return; }
  assert(input==repair_mod+A5_INPUTS && action==A5_FIRE && (v==0 || v==1));
  ai_axis=v;
}
static void special_write(Addr input,unsigned action,BYTE v) {
  assert(input==repair_mod+A5_INPUTS && v<=1);
  if (action==A5_FIRE) { if (v) ++downs;else ++ups; }
  ai_key[ai_key_index(action)]=v!=0;
}
static unsigned engagement(unsigned ms,float distance) {
  range=distance;
  memset(ai_key,0,sizeof ai_key); ai_axis=0;
  a5_fire_at(roster[1],repair_mod+A5_INPUTS,200000+ms);
  return (ai_key[0]?1:0)|(ai_key[1]?2:0)|(ai_key[2]?4:0)|(ai_key[3]?8:0);
}

static void preheat_test(Addr cmd,Addr bot,Addr foe) {
  a5_tracks[0]=(A5Track){0};
  range=14; ai_axis=0; memset(ai_key,0,sizeof ai_key);
  LONG prev=a5_flame_hot,starts=a5_flame;
  downs=ups=0;
  for(unsigned ms=0;ms<=1600;ms+=20) {
    AT(unsigned,cmd,0x4d0)=(ms==160 || ms==180) ? 0 : 1;
    AT(float,cmd,0x4f0)=ms>=320 && ms<=380 ? 0.71f : 0;
    AT(Addr,bots,0x4e0)=ms>=440 && ms<=540 ? 0 : foe;
    a5_fire_at(bot,cmd,280000+ms);
    assert(ai_key[0] && ai_axis==1 && ups==0);
    assert(a5_flame_hot==prev+(ms>=500));
    if (ms==720) {
      T5Command shot={.fire=true};
      unsigned reason=A5_PAUSE;
      a5_flame_input(a5_tracks,bot,cmd,(Addr)bots,true,&reason,280000+ms,&shot);
      assert(reason==A5_CLEAR && shot.fire && !ups);
    }
  }
  assert(a5_flame==starts+1 && a5_flame_longest>=1600 && downs==1 && a5_flame_continued>=11);
  AT(Addr,bots,0x4e0)=0;
  for(unsigned ms=1620;ms<=1800;ms+=20) {a5_fire_at(bot,cmd,280000+ms);assert(ai_key[0]);}
  a5_fire_at(bot,cmd,281820);assert(!ai_key[0] && ups==1 && !ai_axis);
  AT(Addr,bots,0x4e0)=foe;
  a5_tracks[0]=(A5Track){0};a5_tracks[0].world=t5_epoch;
  for(unsigned ms=0;ms<=1700;ms+=20)assert(engagement(85000+ms,12)==1);
  assert(!engagement(86720,25));
  assert(a5_flame_hot==prev+2);
  /* Reproduce a long lateral sweep through ignition on the same enemy.
     A missing target or a turn past the enemy must still close the valve. */
  downs=ups=0;
  range=12;ai_axis=0;memset(ai_key,0,sizeof ai_key);
  starts=a5_flame;
  LONG sustained=a5_flame_second;
  for(unsigned ms=0;ms<=1500;ms+=20) {
    AT(float,cmd,0x4f0)=ms>=60 && ms<780 ? .72f : 0;
    a5_fire_at(bot,cmd,290000+ms);
    assert(ai_key[0] && ai_axis==1 && downs==1 && !ups);
  }
  assert(a5_flame==starts+1 && a5_flame_hot==prev+3 && a5_flame_second==sustained+1 && a5_flame_rescued>0);
  AT(float,cmd,0x4f0)=3.0f;
  a5_fire_at(bot,cmd,291520);assert(!ai_key[0] && !ai_axis && ups==1);
  AT(float,cmd,0x4f0)=0;
  a5_fire_at(bot,cmd,292000);assert(ai_key[0]);
  AT(float,cmd,0x4f0)=.72f;
  for(unsigned ms=20;ms<=840;ms+=20) {
    a5_fire_at(bot,cmd,292000+ms);assert(ai_key[0]);
  }
  a5_fire_at(bot,cmd,292860);assert(!ai_key[0]);
  AT(float,cmd,0x4f0)=0;
  puts("Flame: 720 ms lateral sweep through ignition, one continuous press, hard turn and stale alignment release OK");
  puts("Flame: 500 ms crossed twice, held through aim drift, dropped target sample, rifle pause, persistent and fresh buffers OK");
}

static void tank_hunter_test(Addr bot,Addr body,Addr primary,Addr shotgun,T5Elite *seat) {
  Addr character[16]={0},mgr[40]={0},page[40]={0},state[18]={0};
  Addr pages[2]={0,(Addr)page},rows[3]={0,0,(Addr)state},support[96]={0};
  unsigned handle=0x10002;
  AT(Addr,body,0x80)=(Addr)character;
  AT(Addr,character,0x30)=(Addr)&handle;AT(Addr,character,0x58)=(Addr)mgr;
  AT(Addr,mgr,0x118)=(Addr)pages;AT(Addr,page,0x130)=(Addr)rows;
  AT(Addr,body,0x538)=(Addr)support+0x30;
  AT(Addr,support,0x2b0)=body;support[0]=t5_host+0x2cbcec8;
  AT(unsigned,support,0x48)=A5_SUPPORT;
  AT(unsigned,state,0x78)=0;AT(BYTE,support,0x2ac)=1;
  a5_at_layout_ready=true;
  a5_tracks[0]=(A5Track){0};
  seat->kind=ELITE_KIND_ANTITANK;seat->sidearm=true;
  active_weapon=primary;stops=0;
  assert(t5_owned(bot)==0);
  AT(Addr,body,0x538)=0;
  assert(!engagement(92000,80) && ai_key[6] && stops==2);
  assert(!engagement(92100,80) && !ai_key[6]);
  AT(unsigned,state,0x78)=1; /* crouch is not prone */
  assert(!engagement(92300,80)&&!ai_key[6]);
  AT(unsigned,state,0x78)=2;
  assert(!engagement(93200,80) && !ai_key[9]);
  assert(a5_at_no_support>0 && !ai_key[6]);
  AT(Addr,body,0x538)=(Addr)support+0x30;
  assert(!engagement(93500,80) && ai_key[9]);
  AT(BYTE,support,0x2ae)=1;
  assert(!engagement(95100,80) && !ai_key[9]); /* still deploying, time alone cannot shoot */
  AT(BYTE,support,0x2ae)=0;AT(BYTE,support,0x2ad)=1;
  assert(!engagement(95200,80)&&ai_key[8]);
  assert(engagement(95560,80)==1 && ai_key[8]);
  assert(!engagement(95600,80));
  assert(!engagement(95700,7)&&ai_key[6]&&!ai_key[8]);
  AT(unsigned,state,0x78)=0;AT(BYTE,support,0x2ad)=0;
  assert(engagement(95740,7)==4);
  assert(!engagement(96000,8)); /* actual hand still primary */
  active_weapon=shotgun;
  assert(!engagement(96100,8));
  assert(engagement(96360,8)==1 && !engagement(96410,13) && engagement(96660,14)==1);
  assert(!engagement(96710,10));
  assert(!engagement(97000,10)&&ai_key[5]);
  assert(engagement(97200,18)==2);
  active_weapon=primary;
  assert(!engagement(97300,38)&&ai_key[6]);
  AT(unsigned,state,0x78)=2;AT(BYTE,support,0x2ad)=1;
  assert(!engagement(97600,36));
  assert(engagement(98900,60)==1);
  AT(Addr,support,0x2b0)=0;
  assert(!engagement(102000,60)&&a5_at_no_support);
  AT(Addr,support,0x2b0)=body;
  seat->sidearm=false;
  assert(!(engagement(102200,8)&4));
  assert(a5_at_down>=2 && a5_at_ready>=2 && a5_at_close>=2 && a5_at_shot>=2 && a5_at_wait);
  AT(Addr,body,0x538)=AT(Addr,body,0x80)=0;
  a5_tracks[0]=(A5Track){0};
  assert(!engagement(104000,42)&&ai_key[6]&&a5_at_no_pose);
  assert(!engagement(107000,42)&&!ai_key[6]);
  /* The offline Tankgewehr registers an entity, not a support component.
     Read the game acknowledgement on a later frame. Do not manufacture it. */
  bool old_server=alpha_server,old_client=alpha_client;
  Addr old_human=t5_human;
  t5_human=roster[0];
  alpha_server=alpha_client=false;
  a5_bipod_layout_ready=true;
  AT(Addr,body,0x80)=(Addr)character;
  AT(unsigned,state,0x78)=2;
  AT(Addr,body,0x538)=(Addr)support+0x58;
  memset(support,0,sizeof support);
  AT(Addr,support,0)=t5_host+0x2cc19b0;
  AT(Addr,support,0x58)=t5_host+0x2cc1ab8;
  AT(Addr,t5_host,0x2cc1ab8)=t5_host+0x1a15880;
  AT(Addr,support,0x68)=body;
  AT(unsigned,t5_host,0x34a5320)=0x180;
  Addr cmd=repair_mod+A5_INPUTS;
  BYTE *signal=(BYTE *)(((cmd+15)&~(Addr)15)+0x180+0xef);
  signal[0]=0;signal[-1]=0xa2;signal[1]=0xa3;
  seat->sidearm=true;
  a5_tracks[0]=(A5Track){0};
  LONG prior=a5_at_shot;
  assert(!engagement(110000,45)&&!*signal);
  assert(!engagement(110200,45)&&*signal&&!ai_key[9]);
  assert(!engagement(111600,45)&&*signal&&!AT(BYTE,support,0x70)&&a5_at_shot==prior);
  AT(BYTE,support,0x70)=1;
  assert(!engagement(111620,45)&&*signal&&ai_key[8]);
  AT(float,cmd,0x4f0)=.42f;
  assert(!engagement(111960,45)&&*signal&&a5_at_shot==prior);
  AT(float,cmd,0x4f0)=0;
  assert(engagement(111980,45)==1&&*signal&&a5_at_shot==prior+1);
  assert(!engagement(112020,45)&&*signal);
  /* Already prone at entry: no synthetic stand toggle before switching. */
  assert(engagement(112120,6)==4&&!*signal&&!ai_key[8]&&!ai_key[6]);
  assert(!engagement(112140,6));
  active_weapon=shotgun;assert(engagement(112820,6)==1);
  active_weapon=primary;
  AT(Addr,support,0x68)=bot;
  assert(!engagement(115000,35)&&!*signal);
  AT(Addr,support,0x68)=body;
  assert(!engagement(117000,35)&&!*signal);
  assert(!engagement(117220,35)&&*signal);
  AT(Addr,bot,0x1d18)=0;
  assert(!engagement(117230,35)&&!*signal);
  AT(Addr,bot,0x1d18)=body;
  assert(signal[-1]==0xa2&&signal[1]==0xa3&&a5_at_entity&&a5_at_requests&&!a5_at_signal_error);
  alpha_client=true;assert(!a5_bipod_input(cmd,true)&&!*signal);
  alpha_client=false;alpha_server=true;assert(!a5_bipod_input(cmd,true)&&!*signal);
  alpha_client=old_client;alpha_server=old_server;
  t5_human=old_human;
  AT(Addr,body,0x538)=AT(Addr,body,0x80)=0;
  AT(unsigned,t5_host,0x34a5320)=0;
  a5_bipod_layout_ready=false;
  puts("Tank hunter: prone, still, entity request, wait for acknowledgement, fire, sidearm, detached owner and respawn OK");
  a5_at_layout_ready=false;
  a5_tracks[0]=(A5Track){0};
  puts("Tank hunter: stand/crouch -> prone -> real support -> fire -> close shotgun x2 -> reload -> return; separate timers and ownership OK");
}
static void special_combat_test(void) {
  Addr bot=roster[1],enemy=roster[0],body=(Addr)soldiers[1],foe=(Addr)soldiers[0];
  Addr cmd=repair_mod+A5_INPUTS;
  Addr primary[]={t5_host+0x2c6e6b8},pistol[]={t5_host+0x2c6e6b8},equipment[]={(Addr)primary,(Addr)pistol};
  Addr gear[260]={t5_host+0x2c69858};
  AT(Addr,gear,0x7c0)=(Addr)equipment;AT(Addr,gear,0x7c8)=(Addr)(equipment+2);
  AT(Addr,body,0x8e0)=(Addr)gear;
  float hp[10]={[8]=100};
  AT(Addr,foe,0x210)=(Addr)hp;
  AT(Addr,bot,0x1d18)=body;
  AT(Addr,enemy,0x1d18)=foe;
  AT(Addr,bot,0x1d38)=AT(Addr,enemy,0x1d38)=0;
  AT(unsigned,bot,0x1c34)=2; AT(unsigned,enemy,0x1c34)=1;
  AT(unsigned,bot,0x1d30)=0;
  AT(Addr,bots,0x4d8)=enemy;AT(Addr,bots,0x4e0)=foe;
  AT(BYTE,bots,0x70a)=0;
  AT(unsigned,cmd,0x4d0)=1;
  AT(float,cmd,0x4f0)=AT(float,cmd,0x4f4)=0;
  a5_tracks[0]=(A5Track){0};
  a5_read_action=special_read;a5_write_button=special_write;a5_write_axis=special_axis;
  active_weapon=(Addr)primary;
  T5Elite *seat=&t5_elites[1][0];
  *seat=(T5Elite){.bot=0,.player=bot,.body=body,.spawned=true,.kind=ELITE_KIND_FLAMETHROWER};
  t5_special_life[0]=body;
  t5_aim_boost=0; sight_smoke=false; sight_reaction_ms=0;
  assert(t5_owned(bot)==0 && t5_active());
  assert(!engagement(0,27));
  for(unsigned i=1;i<=18;i++) assert(engagement(i*20,14)==1 && ai_axis==1);
  assert(!engagement(400,23));
  hp[8]=0;assert(!engagement(430,10));hp[8]=100;
  AT(unsigned,enemy,0x1c34)=2;assert(!engagement(460,7));AT(unsigned,enemy,0x1c34)=1;
  AT(float,cmd,0x4f0)=3;assert(!engagement(490,7));AT(float,cmd,0x4f0)=0;
  sight_smoke=true;a5_tracks[0].hidden_until=200600;
  assert(!engagement(510,5));sight_smoke=false;
  AT(float,cmd,0x4f0)=0; /* MSK supplies a fresh view after leaving the cloud. */
  AT(Addr,bots,0x4e0)=0;assert(!engagement(550,8));AT(Addr,bots,0x4e0)=foe;
  preheat_test(cmd,bot,foe);
  tank_hunter_test(bot,body,(Addr)primary,(Addr)pistol,seat);
  seat->kind=ELITE_KIND_RAIDER;seat->sidearm=true;
  assert(engagement(640,1.8f)==1 && !engagement(660,2.25f));
  assert(!engagement(1060,2.4f) && engagement(1270,2.4f)==1);
  assert(engagement(1310,8)==4 && !engagement(1340,8));
  active_weapon=(Addr)pistol;
  assert(engagement(1470,12)==1 && !engagement(1500,13) && engagement(1810,11)==1);
  assert(engagement(1890,1.5f)==2);
  active_weapon=(Addr)primary;
  assert(engagement(2020,1.6f)==1);
  seat->sidearm=false;assert(!engagement(2300,14));
  t5_release(seat,0,"test_left");
  assert(!engagement(2400,10)); /* ordinary infantry */
  Addr health=t5_host+0x2cd8758;
  AT(Addr,hull,0x210)=(Addr)&health;AT(Addr,bot,0x1d38)=(Addr)hull;
  assert(engagement(2500,32)==2 && engagement(2600,32)==1);
  assert(!engagement(2700,32)&&!engagement(3100,32)&&!engagement(3480,32)&&engagement(3510,31)==1);
  assert(engagement(3540,3.4f)==4 && engagement(3630,3.2f)==8 && !engagement(3660,3.1f));
  assert(engagement(4040,3)==8 && engagement(4090,5)==2 && engagement(4210,22)==1);
  AT(unsigned,bot,0x1d30)=1;assert(!engagement(5300,22));
  AT(unsigned,bot,0x1d30)=0;
  AT(Addr,hull,0x210)=0;
  AT(Addr,bot,0x1d38)=0;AT(Addr,body,0x8e0)=0;AT(Addr,foe,0x210)=0;
  a5_read_action=read_action;a5_write_button=write_button;a5_write_axis=write_axis;
  active_weapon=0;range=30; a5_tracks[0]=(A5Track){0};
  assert(a5_flame>0 && a5_club && a5_sidearm && a5_rifle && a5_blade && !a5_missed);
  puts("AI input: sustained flame, club / revolver / club, bolt cycle, saber or lance, smoke, ally, dead and stale targets OK");
}

typedef struct { char *data;char copy[64]; } BoardText;
static Addr make_board_string(Addr dest,const char *source,unsigned n) {
  BoardText *s=(BoardText *)dest;
  assert(n<sizeof s->copy && n==strlen(source));
  memcpy(s->copy,source,n);s->copy[n]=0;
  s->data=s->copy;
  return dest;
}
static void scoreboard_test(T5Roster *view,Addr ordinary,Addr recon,Addr rare) {
  Addr client[1400]={0},local[1400]={0};
  BoardText dest={0};BotIdentity *id=(BotIdentity *)(roster[1]+0x38);
  const char *start="AmberBadger";
  strcpy(id->name,start);
  a5_board_ready=true;a5_row_string=make_board_string;
  memset(t5_labels,0,sizeof t5_labels);
  alpha_server=false;alpha_client=false;
  view->bots[0].slot=5;
  AT(unsigned,client,0x1d08)=5;
  AT(unsigned,client,0x1c34)=AT(unsigned,local,0x1c34)=2;
  AT(Addr,client,0x38)=id->id;
  AT(BYTE,local,0x1dd1)=4;
  AT(Addr,roster[1],0x11a8)=ordinary;
  t5_role_names(view);
  assert(!strcmp(id->name,start)); /* server and scoreboard are independent */
  frame_gpr[CX]=(Addr)&dest;frame_gpr[DX]=(Addr)start;frame_gpr[R8]=strlen(start);
  frame_gpr[R14]=(Addr)client;frame_gpr[DI]=(Addr)local;
  RUN(a5_board_main,a5_main_label);
  assert(!strcmp(dest.data,"\xE7\x8A\xAC\xE8\xB5\xB0\xE6\xA4\x9B"));
  AT(Addr,client,0x38)=0; /* client view without the tagged server id */
  AT(Addr,roster[1],0x11a8)=recon;
  t5_role_names(view);
  frame_gpr[CX]=(Addr)&dest;frame_gpr[DX]=(Addr)start;frame_gpr[R8]=strlen(start);
  frame_gpr[R14]=(Addr)local;frame_gpr[DI]=(Addr)client;
  RUN(a5_board_extra,a5_extra_label);
  assert(!strcmp(dest.data,"jacket"));
  t5_elites[1][0]=(T5Elite){.player=roster[1],.bot=0,.body=view->bots[0].body,.kit=rare,.spawned=true};
  t5_role_names(view);
  a5_main_label((Addr)&dest,start,(unsigned)strlen(start),(Addr)client);
  assert(!strcmp(dest.data,"label") && a5_board_copied==3 && !a5_board_copy_failed);
  a5_main_label((Addr)&dest,start,(unsigned)strlen(start),(Addr)local);
  assert(!strcmp(dest.data,start)); /* never the local player */
  AT(unsigned,client,0x1c34)=1;
  a5_extra_label((Addr)&dest,start,(unsigned)strlen(start),(Addr)client);
  assert(!strcmp(dest.data,start)); /* stale row on team change */
  AT(unsigned,client,0x1c34)=2;
  for(unsigned i=0;i<2;i++){
    alpha_client=i==0;alpha_server=i==1;
    a5_extra_label((Addr)&dest,start,(unsigned)strlen(start),(Addr)client);
    assert(!strcmp(dest.data,start));
  }
  alpha_client=false;alpha_server=true;t5_elites[1][0]=(T5Elite){0};
  a5_clear_board();alpha_server=false;
  a5_main_label((Addr)&dest,start,(unsigned)strlen(start),(Addr)client);
  assert(!strcmp(dest.data,start)&&a5_board_by_id==1&&a5_board_by_label==2);
  a5_board_ready=false;alpha_server=true;
  AT(Addr,roster[1],0x11a8)=0;
  puts("Scoreboard: two distinct UI row paths, cached random name, identity, class and elite changes, world teardown and human guards OK");
}
#include "display_names.inc"
static void role_label_test(void) {
  WCHAR temp[MAX_PATH],file[MAX_PATH];
  assert(GetTempPathW(MAX_PATH,temp) && GetTempFileNameW(temp,L"bot",0,file));
  FILE *out=_wfopen(file,L"wb");assert(out);
  fputs("ukassault\t\xE7\x8A\xAC\xE8\xB5\xB0\xE6\xA4\x9B\nukscout\tjacket\nuksentrysmg_verdun\tlabel\n",out);
  fclose(out);
  assert(t5_load_roles(file)&&t5_role_count==3);
  Addr ordinary[3]={[2]=(Addr)"Gameplay/Kits/UKAssault"};
  Addr recon[3]={[2]=(Addr)"Gameplay/Kits/UKScout"};
  Addr rare[3]={[2]=(Addr)"Gameplay/Kits/UKSentrySMG_Verdun"};
  Addr player=roster[1],body=(Addr)soldiers[1];
  BotIdentity *id=(BotIdentity *)(player+0x38);
  strcpy(id->name,"Bot_001");
  T5Roster view={.n=1,.bots={{.team=2,.body=body,.player=player}}};
  AT(Addr,player,0x11a8)=(Addr)ordinary;
  t5_role_names(&view);assert(!strcmp(id->name,"\xE7\x8A\xAC\xE8\xB5\xB0\xE6\xA4\x9B"));
  AT(Addr,player,0x11a8)=(Addr)recon;
  t5_role_names(&view);assert(!strcmp(id->name,"jacket"));
  t5_elites[1][0]=(T5Elite){.player=player,.bot=0,.body=body,.kit=(Addr)rare,.spawned=true};
  t5_role_names(&view);assert(!strcmp(id->name,"label"));
  t5_elites[1][0]=(T5Elite){0};
  view.bots[0].player=roster[0];strcpy((char *)(roster[0]+0x40),"Untouched");
  t5_role_names(&view);assert(!strcmp((char *)(roster[0]+0x40),"Untouched"));
  AT(Addr,player,0x11a8)=0;view.bots[0].player=player;t5_role_names(&view);
  assert(!strcmp(id->name,"Bot_001")&&id->id==T5_BOT_BASE+1);
  scoreboard_test(&view,(Addr)ordinary,(Addr)recon,(Addr)rare);
  test_all_labels(&view,(Addr)ordinary,(Addr)recon,(Addr)rare);
  out=_wfopen(file,L"wb");assert(out);fputs("ukassault\t123456789012345678901234\n",out);fclose(out);
  assert(!t5_load_roles(file)&&!t5_role_count);
  assert(DeleteFileW(file));
  puts("Role labels: UTF-8 class -> jacket -> elite label -> original; human, identity and length guard OK");
}
