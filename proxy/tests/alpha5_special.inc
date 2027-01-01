/* Real Alpha frame handlers on a synthetic two-team roster. No game process. */
static float ai_axis;
static bool ai_key[5];
static unsigned ai_key_index(unsigned action) {
  switch (action) {
    case A5_FIRE:return 0;
    case A5_ITEM1:return 1;
    case A5_ITEM2:return 2;
    case A5_HORSE_MELEE:return 3;
    case A5_GRENADE: case A5_RELOAD:return 4;
    default:assert(0);return 4;
  }
}
static float special_read(Addr input,unsigned action) {
  assert(input==repair_mod+A5_INPUTS);
  return ai_key[ai_key_index(action)] ? 1 : action==A5_FIRE ? ai_axis : 0;
}
static void special_axis(Addr input,unsigned action,float v) {
  assert(input==repair_mod+A5_INPUTS && action==A5_FIRE && (v==0 || v==1));
  ai_axis=v;
}
static void special_write(Addr input,unsigned action,BYTE v) {
  assert(input==repair_mod+A5_INPUTS && v<=1);
  ai_key[ai_key_index(action)]=v!=0;
}
static unsigned engagement(unsigned ms,float distance) {
  range=distance;
  memset(ai_key,0,sizeof ai_key); ai_axis=0;
  a5_fire_at(roster[1],repair_mod+A5_INPUTS,200000+ms);
  return (ai_key[0]?1:0)|(ai_key[1]?2:0)|(ai_key[2]?4:0)|(ai_key[3]?8:0);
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

static void role_label_test(void) {
  WCHAR temp[MAX_PATH],file[MAX_PATH];
  assert(GetTempPathW(MAX_PATH,temp) && GetTempFileNameW(temp,L"bot",0,file));
  FILE *out=_wfopen(file,L"wb");assert(out);
  fputs("ukassault\t\xE6\xA4\x9B\nukscout\tjacket\nuksentrysmg_verdun\tlabel\n",out);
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
  t5_role_names(&view);assert(!strcmp(id->name,"\xE6\xA4\x9B"));
  AT(Addr,player,0x11a8)=(Addr)recon;
  t5_role_names(&view);assert(!strcmp(id->name,"jacket"));
  t5_elites[1][0]=(T5Elite){.player=player,.bot=0,.body=body,.kit=(Addr)rare,.spawned=true};
  t5_role_names(&view);assert(!strcmp(id->name,"label"));
  t5_elites[1][0]=(T5Elite){0};
  view.bots[0].player=roster[0];strcpy((char *)(roster[0]+0x40),"Untouched");
  t5_role_names(&view);assert(!strcmp((char *)(roster[0]+0x40),"Untouched"));
  AT(Addr,player,0x11a8)=0;view.bots[0].player=player;t5_role_names(&view);
  assert(!strcmp(id->name,"Bot_001")&&id->id==T5_BOT_BASE+1);
  out=_wfopen(file,L"wb");assert(out);fputs("ukassault\t123456789012345678901234\n",out);fclose(out);
  assert(!t5_load_roles(file)&&!t5_role_count);
  assert(DeleteFileW(file));
  puts("Role labels: UTF-8 class -> jacket -> elite label -> original; human, identity and length guard OK");
}
