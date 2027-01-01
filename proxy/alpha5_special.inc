/* Offline Alpha simulation only. Reuse the bot's own target and aim.
   Never scan the player list for a target, grant ammo or deal damage.
   Input IDs come from VeniceSoldierInputMapping and HorseInputMapping. */
enum { AI_IDLE, AI_FLAME, AI_CLUB, AI_PISTOL, AI_RIFLE, AI_BLADE, AI_TANK, AI_SAWN };

static bool a5_button(Addr input,unsigned id,bool pressed) {
  if (id==A5_FIRE) a5_write_axis(input,id,pressed ? 1.0f : 0.0f);
  a5_write_button(input,id,pressed);
  float value=a5_read_action(input,id);
  if (isfinite(value) && (pressed ? value>=0.8f : value==0)) return true;
  InterlockedIncrement(&a5_missed);
  return false;
}

static bool a5_attack_distance(A5Track *track,Addr player,Addr state,const T5Command *cmd,float *distance) {
  Addr enemy=spot_ptr(state+0x4d8),body=track->target;
  unsigned side=spot_int(player+0x1c34);
  if (!enemy || !body || enemy==player || !playing_team(side) || spot_int(enemy+0x1c34)!=3-side ||
      spot_ptr(enemy+0x1d18)!=body || body!=spot_ptr(state+0x4e0)) return false;
  float health;
  Addr hp=spot_ptr(body+0x210);
  if (!hp || !spot_read(hp+0x20,&health,sizeof health) || !isfinite(health) || health<=0) return false;
  SpotVec origin,point;
  if (!a5_position(track->soldier,&origin) || !a5_position(body,&point)) return false;
  float dx=point.x-origin.x,dz=point.z-origin.z,dy=point.y-origin.y;
  float ground=sqrtf(dx*dx+dz*dz);
  *distance=sqrtf(ground*ground+dy*dy);
  if (!isfinite(*distance) || ground<0.05f || *distance>(track->attack.horse ? 90.0f : 200.0f)) return false;
  /* Only issue a new input when the NPC is already facing its target.
     A saber can reach to either side of the horse. Do not steer the mount. */
  float forward=dz*cosf(cmd->yaw)-dx*sinf(cmd->yaw);
  float cone=track->attack.horse && *distance<=4.3f ? -0.1f :
             *distance<=2.6f ? 0.35f : *distance<=10.0f ? 0.85f : 0.97f;
  return forward>=cone*ground && fabsf(dy-ground*tanf(cmd->pitch))<=2.6f+ground*0.14f;
}

static unsigned a5_special_kind(Addr player,Addr body,unsigned bot,bool *secondary) {
  unsigned side=spot_int(player+0x1c34)-1;
  if (side>=2) return ELITE_KIND_COUNT;
  AcquireSRWLockShared(&elite_lock);
  T5Elite *seat=t5_for_bot(player,bot,side);
  bool live=seat && seat->spawned && seat->body==body;
  unsigned kind=live ? seat->kind : ELITE_KIND_COUNT;
  *secondary=live && seat->sidearm;
  ReleaseSRWLockShared(&elite_lock);
  return kind;
}

#include "alpha5_flame.inc"
#include "alpha5_tank_hunter.inc"

static void a5_special_input(A5Track *track,Addr player,unsigned bot,Addr input,Addr state,
                             bool view,unsigned *why,ULONGLONG now,T5Command *cmd) {
  __typeof__(track->attack) *a=&track->attack;
  if (a->pulse) {
    a5_button(input,a->pulse,false);
    a->pulse=0;
  }
  unsigned reason=*why;
  bool secondary=false;
  unsigned kind=a->horse ? ELITE_KIND_COUNT : a5_special_kind(player,track->soldier,bot,&secondary);
  if (kind==ELITE_KIND_FLAMETHROWER) {
    a5_flame_input(track,player,input,state,view,why,now,cmd);
    return;
  }
  if (kind==ELITE_KIND_ANTITANK) {
    a5_tank_input(track,player,input,state,view,reason,now,cmd,secondary);
    return;
  }
  if (a->flame.body) a5_stop_flame(track,input,cmd,STOP_WEAPON);
  if (a->mode==AI_TANK || a->mode==AI_SAWN) a5_tank_leave(track,input,false,now);
  bool held_last=a->fired;
  a->fired=false;
  if (!a->horse && kind!=ELITE_KIND_RAIDER) {
    a->mode=AI_IDLE;
    return;
  }
  float d=0;
  bool engaged=view && !reason && track->tracking && a5_attack_distance(track,player,state,cmd,&d);
  if (!engaged || a5_read_action(input,A5_GRENADE)>0 || a5_read_action(input,A5_RELOAD)>0) {
    if (held_last && cmd->fire) {
      a5_button(input,A5_FIRE,false);
      cmd->fire=false;
    }
    return;
  }
  bool fresh=now-a->updated>500;
  a->updated=now;
  unsigned previous=fresh ? AI_IDLE : a->mode, mode=AI_IDLE;
  if (a->horse) {
    if (d<=(previous==AI_BLADE ? 4.3f : 3.8f)) mode=AI_BLADE;
    else mode=AI_RIFLE;
  } else if (d<=(previous==AI_CLUB ? 2.6f : 2.1f)) mode=AI_CLUB;
  else if (secondary && d<=50) mode=AI_PISTOL;
  bool switched=previous!=mode;
  a->mode=mode;
  if (!mode) {
    if (cmd->fire && a5_held(track->soldier)==a5_weapon(track->soldier,0)) {
      a5_button(input,A5_FIRE,false);
      cmd->fire=false;
    }
    return;
  }
  unsigned item=mode==AI_PISTOL || mode==AI_BLADE ? A5_ITEM2 : A5_ITEM1;
  /* Reset before requesting a switch. Waiting for the held slot must
     never carry a club recovery timer into the first revolver shot. */
  if (switched) a->next_hit=now+(a->horse ? 70 : 0);
  if (!a->horse) {
    Addr hand=a5_held(track->soldier),first=a5_weapon(track->soldier,0),second=a5_weapon(track->soldier,1);
    if (!first || (mode==AI_PISTOL && !second)) return;
    /* Do not interrupt a grenade, medical kit or resupply action. */
    if (hand && hand!=first && hand!=second) return;
    if (hand!=(mode==AI_PISTOL ? second : first)) {
      if (cmd->fire) a5_button(input,A5_FIRE,false);
      cmd->fire=false;
      if (switched || now>=a->select_at) {
        if (a5_button(input,item,true)) InterlockedIncrement(&a5_switches);
        a->pulse=item;
        a->select_at=now+350;
      }
      return;
    }
  } else if (switched) {
    if (a5_button(input,item,true)) InterlockedIncrement(&a5_switches);
    a->pulse=item;
    a->select_at=now+70;
  }
  /* Bolt action and single-fire weapons require complete up/down edges.
     The mounted melee command drives the saber OR the lance on this horse. */
  if (mode==AI_BLADE) {
    if (cmd->fire) a5_button(input,A5_FIRE,false);
    cmd->fire=false;
    if (now>=a->next_hit) {
      if (a5_button(input,A5_HORSE_MELEE,true)) InterlockedIncrement(&a5_blade);
      a->pulse=A5_HORSE_MELEE;
      a->next_hit=now+400;
    }
    return;
  }
  if (now<a->next_hit || held_last) {
    if (cmd->fire || held_last) a5_button(input,A5_FIRE,false);
    cmd->fire=false;
    return;
  }
  cmd->fire=a->fired=a5_button(input,A5_FIRE,true);
  if (!cmd->fire) return;
  unsigned gap=mode==AI_RIFLE ? 900 : mode==AI_CLUB ? 610 : 330;
  a->next_hit=now+gap;
  InterlockedIncrement(mode==AI_RIFLE ? &a5_rifle : mode==AI_CLUB ? &a5_club : &a5_sidearm);
}
