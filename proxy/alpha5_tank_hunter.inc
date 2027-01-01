/* The antitank kit carries a Tankgewehr and a two-shot sawn-off.
   Only issue ordinary NPC inputs. Read the actual pose and deployed
   support from the simulation; time alone never authorizes a rifle shot. */
static bool a5_support_layout(Addr host) {
  return spot_bytes(host+0x155091a,"\x48\x89\xb3\xb0\x02\x00\x00",7) &&
    spot_bytes(host+0x1550926,"\x48\x8d\x53\x30\x48\x8d\x8e\xc0\x04\x00\x00\xe8\x1a\x09\xc6\xff",16) &&
    spot_bytes(host+0x11b1250,"\x48\x89\x51\x78\xc3",5) &&
    spot_bytes(host+0x1552331,"\x48\x8b\xb8\x80\x00\x00\x00",7) &&
    spot_bytes(host+0x1552849,"\x49\x8d\xb7\x50\x02\x00\x00\xe8\x9b\x10\x95\xff",12) &&
    spot_bytes(host+0x15528d3,"\x48\x89\x74\x24\x50",5) &&
    spot_bytes(host+0x155292b,"\x41\x80\xbf\xad\x02\x00\x00\x00",8) &&
    spot_bytes(host+0x14b9029,"\x48\x8d\x7b\x5d",4) &&
    spot_bytes(host+0x14b9202,"\xc6\x07\x01",3) &&
    spot_bytes(host+0x14b9254,"\xc6\x07\x00",3) &&
    spot_bytes(host+0xea38f0,"\x40\x53\x48\x83\xec\x20\x48\x8b\x41\x30\x48\x8b\xd9\x48\x8b\x49\x58",17) &&
    spot_bytes(host+0xebb170,"\x8b\x02\xc1\xe8\x10\x0f\xb6\xd0\x48\x8b\x81\x18\x01\x00\x00\x48\x8b\x04\xd0\xc3",20) &&
    spot_bytes(host+0xebb120,"\x0f\xb7\x12\x48\x8b\x81\x30\x01\x00\x00\x48\x8b\x04\xd0\xc3",15) &&
    spot_bytes(host+0xeba260,"\x8b\x41\x78\xc3",4);
}

typedef struct { bool can,active,entering; } A5Support;
static bool a5_pose_state(Addr soldier,unsigned *pose) {
  if (!a5_at_layout_ready) return false;
  Addr character=spot_ptr(soldier+0x80);
  Addr handle=spot_ptr(character+0x30),manager=spot_ptr(character+0x58);
  unsigned key;
  if (!handle || !manager || !spot_read(handle,&key,sizeof key)) return false;
  Addr pages=spot_ptr(manager+0x118);
  if (!pages) return false;
  Addr page=spot_ptr(pages+8*((key>>16)&255));
  Addr rows=spot_ptr(page+0x130);
  if (!rows) return false;
  Addr state=spot_ptr(rows+8*(key&0xffff));
  return state && spot_read(state+0x78,pose,sizeof *pose) && *pose<=2;
}
static bool a5_support_state(Addr soldier,A5Support *out) {
  if (!a5_at_layout_ready) return false;
  /* The component registers its embedded interface with the soldier.
     A foreign or detached component is not proof of weapon support. */
  Addr binding=spot_ptr(soldier+0x4c0+0x78);
  if (binding<0x10030) return false;
  Addr component=binding-0x30;
  BYTE support[3];
  if (spot_ptr(component)!=t5_host+0x2cbcec8 || spot_ptr(component+0x2b0)!=soldier ||
      !spot_read(component+0x2ac,support,sizeof support) ||
      support[0]>1 || support[1]>1 || support[2]>1) return false;
  out->can=support[0]!=0;out->active=support[1]!=0;out->entering=support[2]!=0;
  return true;
}

static void a5_tank_leave(A5Track *track,Addr input,bool stand,ULONGLONG now) {
  __typeof__(track->attack) *a=&track->attack;
  if (a->tank.zoom) { a5_button(input,A5_ZOOM,false); a->tank.zoom=false; }
  if (stand && a->tank.went_prone) {
    unsigned pose;
    if (!a->pulse && a5_pose_state(track->soldier,&pose) && pose==2) {
      a5_button(input,A5_PRONE,true);a->pulse=A5_PRONE;
      a->tank.pose_until=now+1200;
    }
    a->tank.went_prone=false;
  }
  a->tank.ready_since=0;
}

static void a5_tank_input(A5Track *track,Addr player,Addr input,Addr state,bool view,
                          unsigned reason,ULONGLONG now,T5Command *cmd,bool secondary) {
  __typeof__(track->attack) *a=&track->attack;
  __typeof__(a->tank) *t=&a->tank;
  Addr hand=a5_held(track->soldier),first=a5_weapon(track->soldier,0),second=a5_weapon(track->soldier,1);
  if ((hand && hand!=first && hand!=second) || a5_read_action(input,A5_GRENADE)>0) {
    a5_tank_leave(track,input,false,now);a->fired=false;return;
  }
  bool last=a->fired;
  a->fired=false;
  float distance=0;
  bool target=view && track->tracking && a5_attack_distance(track,player,state,cmd,&distance);
  bool reload=a5_read_action(input,A5_RELOAD)>0;
  bool close=secondary && second && distance<=(a->mode==AI_SAWN ? 16.0f : 12.0f);
  bool proceed=target && reason!=A5_SMOKE && reason!=A5_RIDER;
  if (cmd->fire || last) {
    a5_button(input,A5_FIRE,false);
    cmd->fire=false;
  }
  if (!proceed || !first) {
    if (now-t->observed>750 || reason==A5_SMOKE) a5_tank_leave(track,input,true,now);
    return;
  }
  t->observed=now;
  unsigned mode=close ? AI_SAWN : AI_TANK;
  bool change=a->mode!=mode;
  if (change) {
    if (close) a5_tank_leave(track,input,true,now);
    a->mode=mode;
    t->settle_until=now+(close ? 650 : 1500);
    t->ready_since=0;
    a->select_at=0;
  }
  unsigned item=close ? A5_ITEM2 : A5_ITEM1;
  if (hand!=(close ? second : first)) {
    if (!a->pulse && now>=a->select_at) {
      if (a5_button(input,item,true)) InterlockedIncrement(&a5_switches);
      a->pulse=item;
      a->select_at=now+550;
    }
    return;
  }
  if (close) {
    if (reload) { t->rounds=0;return; }
    if (now<t->settle_until || reason || last || now<t->shotgun_at) return;
    if (t->rounds==2) {
      a5_button(input,A5_RELOAD,true);a->pulse=A5_RELOAD;
      t->rounds=0;t->shotgun_at=now+2700;return;
    }
    if (a5_button(input,A5_FIRE,true)) {
      cmd->fire=a->fired=true;
      t->rounds++;
      t->shotgun_at=now+280;
      InterlockedIncrement(&a5_at_close);
    }
    return;
  }

  if (!a5_at_layout_ready) {InterlockedIncrement(&a5_at_no_pose);return;}
  unsigned pose=0;
  bool measured=a5_pose_state(track->soldier,&pose);
  if (!measured) InterlockedIncrement(&a5_at_no_pose);
  /* Stop sprinting and sliding the bipod. Never modify position, pose,
     inventory, shot results or damage directly. */
  a5_write_axis(input,A5_MOVE_FB,0);
  a5_write_axis(input,A5_MOVE_LR,0);
  a5_write_button(input,A5_SPRINT,0);
  /* A bipod is sometimes absent until the character has gone prone.
     Never require a deployed bipod just to request the initial posture.
     Without a pose readback send at most one toggle for this engagement. */
  if (!measured || pose!=2) {
    a5_tank_leave(track,input,false,now);
    if (!reload && now>=t->pose_until && (measured || !t->went_prone)) {
      if (a5_button(input,A5_PRONE,true)) InterlockedIncrement(&a5_at_down);
      a->pulse=A5_PRONE;
      t->went_prone=true;t->pose_until=now+1600;
      if (t->settle_until<now+1100) t->settle_until=now+1100;
    }
    return;
  }
  InterlockedIncrement(&a5_at_pose_ok);
  A5Support support;
  if (!a5_support_state(track->soldier,&support)) {
    InterlockedIncrement(&a5_at_no_support);
    a5_tank_leave(track,input,false,now);
    return;
  }
  if (!support.active || !support.can) {
    a5_tank_leave(track,input,false,now);
    InterlockedIncrement(&a5_at_wait);
    /* Ask for support only while the support component itself is eligible.
       A held interact could otherwise open a pickup/vehicle prompt. */
    if (!reload && support.can && !support.active && !support.entering &&
        now>=t->settle_until && now>=t->support_until &&
        spot_int(spot_ptr(track->soldier+0x538)+0x18)==A5_SUPPORT) {
      a5_button(input,A5_SUPPORT,true);a->pulse=A5_SUPPORT;
      t->support_until=now+1500;
    }
    return;
  }
  if (!t->ready_since) { t->ready_since=now;InterlockedIncrement(&a5_at_ready); }
  if (reload) { a5_tank_leave(track,input,false,now);return; }
  if (!t->zoom || a5_read_action(input,A5_ZOOM)<0.5f) a5_button(input,A5_ZOOM,true);
  t->zoom=true;
  if (last || reason || now<t->settle_until || now-t->ready_since<340 || now<t->rifle_at) {
    InterlockedIncrement(&a5_at_unsettled);return;
  }
  if (a5_button(input,A5_FIRE,true)) {
    cmd->fire=a->fired=true;
    t->rifle_at=now+3000;
    InterlockedIncrement(&a5_at_shot);
  }
}
