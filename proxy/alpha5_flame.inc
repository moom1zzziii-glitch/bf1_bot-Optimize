/* Stock weapon PreFireDelay is 0.5s. A rifle-style pause every few
   frames restarts that countdown. Keep one physical hold for one visible
   engagement, tolerating a short sampling gap, never a known invalid target. */
static void a5_stop_flame(A5Track *track,Addr input,T5Command *cmd,unsigned reason) {
  __typeof__(track->attack) *a=&track->attack;
  if (a->flame.body) {
    if (reason==STOP_AIM && !a->flame.hot) InterlockedIncrement(&a5_flame_early_aim);
    InterlockedIncrement(a5_flame_end+reason);
    memset(&a->flame,0,sizeof a->flame);
  }
  if (a->fired || cmd->fire) a5_button(input,A5_FIRE,false);
  cmd->fire=a->fired=false;
}

static void a5_flame_input(A5Track *track,Addr player,Addr input,Addr state,
                           bool view,unsigned *reason,ULONGLONG now,T5Command *cmd) {
  __typeof__(track->attack) *a=&track->attack;
  __typeof__(a->flame) *hold=&a->flame;
  a->mode=AI_FLAME;
  Addr primary=a5_weapon(track->soldier,0),hand=a5_held(track->soldier);
  if (a5_read_action(input,A5_GRENADE)>0 || a5_read_action(input,A5_RELOAD)>0 ||
      (hand && hand!=primary && hand!=a5_weapon(track->soldier,1))) {
    if (hold->body) {
      InterlockedIncrement(a5_flame_end+STOP_WEAPON);
      memset(hold,0,sizeof *hold);
    }
    a->fired=false;
    return; /* Do not turn off another action's trigger. */
  }
  if (!primary || hand!=primary) {
    a5_stop_flame(track,input,cmd,STOP_WEAPON);
    if (primary && track->target && now>=a->select_at) {
      if (a5_button(input,A5_ITEM1,true)) InterlockedIncrement(&a5_switches);
      a->pulse=A5_ITEM1;a->select_at=now+350;
    }
    return;
  }
  if (hold->body && now-hold->last_frame>250) a5_stop_flame(track,input,cmd,STOP_GAP);
  if (*reason==A5_SMOKE || *reason==A5_RIDER) {
    a5_stop_flame(track,input,cmd,*reason==A5_SMOKE ? STOP_SMOKE : STOP_TARGET);return;
  }
  Addr pair[2];
  if (!spot_read(state+0x4d8,pair,sizeof pair)) {a5_stop_flame(track,input,cmd,STOP_TARGET);return;}
  bool gap=!pair[0] || !pair[1];
  if (gap) {
    if (!hold->body || (pair[0] && pair[0]!=hold->player) || (pair[1] && pair[1]!=hold->body)) {
      a5_stop_flame(track,input,cmd,STOP_TARGET);return;
    }
    pair[0]=hold->player; pair[1]=hold->body;
  }
  float hp;
  unsigned side=spot_int(player+0x1c34);
  if (!playing_team(side) || player==pair[0] || spot_int(pair[0]+0x1c34)!=3-side ||
      spot_ptr(pair[0]+0x1d18)!=pair[1] ||
      !spot_read(spot_ptr(pair[1]+0x210)+0x20,&hp,sizeof hp) || !isfinite(hp) || hp<=0) {
    a5_stop_flame(track,input,cmd,STOP_TARGET);return;
  }
  SpotVec from,to;
  bool located=a5_position(track->soldier,&from) && a5_position(pair[1],&to);
  bool aligned=false,sweeping=false;
  if (located) {
    float dx=to.x-from.x,dy=to.y-from.y,dz=to.z-from.z;
    float planar=sqrtf(dx*dx+dz*dz),d=sqrtf(planar*planar+dy*dy);
    if (!isfinite(d) || d>ELITE_FLAMER_MAX_RANGE_M) {
      a5_stop_flame(track,input,cmd,STOP_RANGE);return;
    }
    if (sight_smoke && now<__atomic_load_n(&sight_live_until,__ATOMIC_RELAXED)) {
      from.y++;to.y++;
      if (sight_obscured(from,to,now)) {a5_stop_flame(track,input,cmd,STOP_SMOKE);return;}
    }
    if (view) {
      float front=dz*cosf(cmd->yaw)-dx*sinf(cmd->yaw);
      if (front<=0 || (d>3 && front<planar*0.55f)) {
        a5_stop_flame(track,input,cmd,STOP_AIM);return;
      }
      float error=fabsf(dy-planar*tanf(cmd->pitch));
      aligned=front>=planar*(d<3 ? 0.35f : 0.84f) && error<=2.6f+planar*0.22f;
      /* A sweep across a live target is different from losing the target.
         During the 500 ms igniter delay the generic rifle tracking filter
         can lag a turn by longer than the old 200 ms timeout. */
      sweeping=!gap && hold->body==pair[1] && hold->player==pair[0] &&
                error<=3.1f+planar*0.28f && front>=planar*(d<3 ? 0.25f : 0.60f);
    }
  }
  if (hold->body && (hold->body!=pair[1] || hold->player!=pair[0])) {
    if (!aligned || gap) {a5_stop_flame(track,input,cmd,STOP_TARGET);return;}
    /* Two enemies in the spray cone can be handed off without releasing. */
  }
  if (!gap && aligned) hold->last_lock=now;
  else if (!hold->body || (!located && sight_smoke && now<sight_live_until) ||
           (now-hold->last_lock>200 && !(sweeping &&
             (now-hold->started<=850 || now-hold->last_lock<=550)))) {
    a5_stop_flame(track,input,cmd,gap ? STOP_TARGET : STOP_AIM);return;
  }
  if (sweeping && !aligned && now-hold->last_lock>200) InterlockedIncrement(&a5_flame_rescued);
  if (!hold->body && *reason && *reason!=A5_PAUSE) {
    a5_stop_flame(track,input,cmd,STOP_AIM);return;
  }
  if (hold->body && (gap || !aligned || *reason)) InterlockedIncrement(&a5_flame_continued);
  *reason=A5_CLEAR;
  /* The input buffer can either persist or be rebuilt on a tick. Do not
     issue another button-down if this tick already has a full trigger. */
  float existing=a5_read_action(input,A5_FIRE);
  if (!(isfinite(existing) && existing>=0.8f) && !a5_button(input,A5_FIRE,true)) {
    a5_stop_flame(track,input,cmd,STOP_WEAPON);return;
  }
  if (!hold->body) {
    hold->started=now;
    InterlockedIncrement(&a5_flame);
  }
  hold->player=pair[0];hold->body=pair[1];hold->last_frame=now;
  cmd->fire=a->fired=true;
  LONG ms=(LONG)(now-hold->started);
  if (ms>=500 && !hold->hot) {hold->hot=true;InterlockedIncrement(&a5_flame_hot);}
  if (ms>=1000 && !hold->sustained) {hold->sustained=true;InterlockedIncrement(&a5_flame_second);}
  LONG high=a5_flame_longest;
  while (ms>high) {
    LONG actual=InterlockedCompareExchange(&a5_flame_longest,ms,high);
    if (actual==high) break;
    high=actual;
  }
}
