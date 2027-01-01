/* Local Alpha solo only. One name is shared by the simulation, client
   player, formatted HUD name and scoreboard. Never retain a client object
   between callbacks, transmit names or change player/slot identifiers. */
R2_DECL(a5_name_update);
static bool a5_names_ready;
static void (*a5_assign_name)(Addr,const char *,const char *);
static void (*a5_format_name)(Addr,Addr);
static void (*a5_info_update)(Addr,Addr,Addr);
static void (*a5_assign_squad_player)(Addr,Addr);
static volatile LONG a5_squad_rows,a5_squad_changed,a5_squad_unknown;
static volatile LONG a5_name_server,a5_name_client,a5_name_hud,a5_name_error;
static volatile LONG a5_name_tick,a5_name_info,a5_name_seen;
static volatile LONG a5_check_after[254];

static bool a5_names_layout(Addr host) {
  return spot_bytes(host+0x16e798f,"\x8b\x15\x1b\x0e\xdc\x01\x48\x2b\xca\xf6\x81\xd1\x1d\x00\x00\x04",16) &&
    spot_bytes(host+0x16e79f2,"\x48\x8d\x9f\x90\x00\x00\x00\x48\x8b\x03\x48\x85\xc0",13) &&
    spot_bytes(host+0x16d0c84,"\x48\x8d\x05\xfd\xd9\x63\x01\x48\x89\x06",10) &&
    spot_bytes(host+0xb71c48,"\x48\x8d\x05\xd9\xdc\xf8\x01\x48\x89\x07",10) &&
    spot_bytes(host+0xb78ef9,"\x48\x8d\x4b\x18\x48\x3b\xd1\x74\x0c\x4c\x8b\x42\x08\x48\x8b\x12\xe8\xa2\x10\x77\xff",21) &&
    spot_bytes(host+0xd46304,"\x49\x8d\x4e\x18\x48\x8d\x44\x24\x28\x48\x3b\xc1\x74\x0f\x4c\x8b\x44\x24\x30\x48\x8b\x54\x24\x28\xe8\x8f\x3c\x5a\xff",29) &&
    spot_bytes(host+0x2e9fb0,"\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10\x48\x89\x74\x24\x18\x57\x48\x83\xec\x20",20) &&
    spot_bytes(host+0x16e3550,"\x8b\x05\x5a\x52\xdc\x01\x48\x8b\xd1\x48\x81\xc1\xf6\x02\x00\x00\x48\x2b\xd0\xe9\xc8\x88\x0d\x00",24) &&
    spot_bytes(host+0x17bbe30,"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x48\x8b\x5a\x18\x48\x8b\xf9",17) &&
    spot_bytes(host+0x17bbf4c,"\x41\xb8\x80\x00\x00\x00\x49\x8b\xd6\x48\x8b\xce",12) &&
    spot_bytes(host+0x180e059,"\x48\x8b\xd7\x48\x8b\xcb\x4c\x8b\xc0\x48\x8b\xf0\xe8\x06\x08\x00\x00",17) &&
    spot_bytes(host+0x180e870,"\x40\x53\x57\x48\x83\xec\x48",7);
}

/* Specific to the five rows emitted by ClientBFUIBestSquadEntity. Other
   uses of the player reference constructor must keep the combat identity. */
static bool a5_squad_layout(Addr host) {
  return spot_bytes(host+0x1872a10,"\x81\x7a\x08\x0c\x0f\x4b\x86\x75\x12\x81\x7a\x0c\x7e\xc9\x92\x3a\x75\x09\x48\x83\xc1\xd0\xe9\x25\x88\x00\x00\xc3",28) &&
    spot_bytes(host+0x187b545,"\x8b\xd7\x49\x8b\xcc\xe8\x61\x42\x30\xff",10) &&
    spot_bytes(host+0x187b59e,"\x48\x8b\x07\x48\x8b\xcf\xff\x50\x28\x8b\xc0\x48\x89\x43\x10\x48\x8b\xd7\x48\x8b\xcb\xe8\xe8\x6f\x12\x00",26) &&
    spot_bytes(host+0x19a25a0,"\x40\x57\x48\x83\xec\x30\x48\xc7\x44\x24\x20\xfe\xff\xff\xff\x48\x89\x5c\x24\x48",20);
}
static void a5_names_report(void) {
  if (!a5_names_ready) return;
  plog("display roles: server=%ld client=%ld hud=%ld tick=%ld info=%ld matched=%ld failed=%ld",
       a5_name_server,a5_name_client,a5_name_hud,a5_name_tick,a5_name_info,a5_name_seen,a5_name_error);
  if (a5_squad_rows) plog("best squad roles: rows=%ld model_switches=%ld unmapped=%ld",
                          a5_squad_rows,a5_squad_changed,a5_squad_unknown);
}

/* Use the same allocator-aware string assignment as local player creation.
   The initial random callsign can be shorter than a UTF-8 label. */
static bool a5_set_display(Addr player,const char *label,bool *changed) {
  Addr string=player+0x18,bounds[3];
  if (!spot_read(string,bounds,sizeof bounds) || !bounds[0] || bounds[1]<bounds[0] ||
      bounds[2]<=bounds[1] || bounds[1]-bounds[0]>127) return false;
  size_t n=strlen(label);
  if (bounds[1]-bounds[0]==n && spot_bytes(bounds[0],label,n+1)) return true;
  a5_assign_name(string,label,label+n);
  *changed=true;
  return spot_read(string,bounds,sizeof bounds) && bounds[1]-bounds[0]==n &&
         spot_bytes(bounds[0],label,n+1);
}

static bool a5_display_allowed(void) {
  return a5_names_ready && a5_board_ready && alpha_ai && alpha5 && !alpha_server && !alpha_client;
}

static void a5_server_display(Addr player,unsigned bot,const char *text) {
  if (!a5_display_allowed() || t5_owned(player)!=(int)bot || !text[0]) return;
  bool changed=false;
  if (!a5_set_display(player,text,&changed)) InterlockedIncrement(&a5_name_error);
  else if (changed) InterlockedIncrement(&a5_name_server);
}

/* Called on the client update/render path, never by the roster worker.
   Lookup is strictly by the tagged MSK NPC identity. Names are not IDs. */
static void a5_client_display(Addr player,Addr info) {
  if (!a5_display_allowed() || !player) return;
  BYTE flags;
  if (!spot_read(player+0x1dd1,&flags,1) || (flags&4)) return;
  unsigned bot=t5_bot_index(spot_ptr(player+0x38));
  if (bot>=ARRAYSIZE(a5_score_entries)) return;
  DWORD now=GetTickCount();
  LONG before=InterlockedCompareExchange(a5_check_after+bot,0,0);
  if ((before && (LONG)(now-(DWORD)before)<0) ||
      InterlockedCompareExchange(a5_check_after+bot,(LONG)(now+120),before)!=before) return;
  unsigned team=spot_int(player+0x1c34);
  if (!playing_team(team)) return;
  A5BoardEntry entry;
  AcquireSRWLockShared(&a5_board_lock);
  entry=a5_score_entries[bot];
  ReleaseSRWLockShared(&a5_board_lock);
  if (entry.team!=team || !entry.label[0]) return;
  if (entry.showcase) memcpy(entry.label,entry.model,sizeof entry.label);
  if (spot_ptr(player)!=t5_host+0x2aff928 || spot_ptr(info)!=t5_host+0x2d0e688 ||
      info!=player+spot_int(t5_host+0x34a87b0)) {
    InterlockedIncrement(&a5_name_error);return;
  }
  InterlockedIncrement(&a5_name_seen);
  bool changed=false;
  if (!a5_set_display(player,entry.label,&changed)) {InterlockedIncrement(&a5_name_error);return;}
  /* This client-side name field is an inline 24-byte string next to the
     local replica of the NPC id. Leave its id and all account data alone. */
  BotIdentity *id=(BotIdentity *)(player+0x38);
  if (id->id!=T5_BOT_BASE+bot+1) return;
  if (strncmp(id->name,entry.label,sizeof id->name)) {
    char copy[24]={0};
    strcpy(copy,entry.label);
    memcpy(id->name,copy,sizeof copy);
    changed=true;
  }
  if (changed) InterlockedIncrement(&a5_name_client);
  /* Rebuild the same 128-byte formatted name used by marker, killer,
     squad and announcement consumers. Preserve the native clan formatter. */
  char value[128];
  Addr display=info+0x2f6;
  if (changed || !read_game_string(display,value,sizeof value) || !strstr(value,entry.label)) {
    a5_format_name(display,player);
    if (read_game_string(display,value,sizeof value) && strstr(value,entry.label))
      InterlockedIncrement(&a5_name_hud);
    else InterlockedIncrement(&a5_name_error);
  }
}

static void a5_name_tick_cb(Addr info) {
  unsigned offset=spot_int(t5_host+0x34a87b0);
  if (!offset || info<=offset) return;
  InterlockedIncrement(&a5_name_tick);
  a5_client_display(info-offset,info);
}

static void a5_present_player(Addr entity,Addr player,Addr local) {
  if (player && player!=local) {
    unsigned offset=spot_int(t5_host+0x34a87b0);
    InterlockedIncrement(&a5_name_info);
    if (offset) a5_client_display(player,player+offset);
  }
  a5_info_update(entity,player,local);
}

static void a5_squad_member(Addr reference,Addr player) {
  BYTE flags;
  if (a5_display_allowed() && player && spot_ptr(player)==t5_host+0x2aff928 &&
      spot_read(player+0x1dd1,&flags,1) && !(flags&4)) {
    unsigned bot=t5_bot_index(spot_ptr(player+0x38));
    unsigned team=spot_int(player+0x1c34),slot=spot_int(player+0x1d08);
    unsigned offset=spot_int(t5_host+0x34a87b0);
    if (bot<ARRAYSIZE(a5_score_entries) && playing_team(team) && offset &&
        spot_ptr(player+offset)==t5_host+0x2d0e688) {
      InterlockedIncrement(&a5_squad_rows);
      AcquireSRWLockExclusive(&a5_board_lock);
      A5BoardEntry *entry=a5_score_entries+bot;
      bool match=entry->team==team && entry->slot==slot && entry->model[0];
      if (match) {
        if (!entry->showcase && strcmp(entry->model,entry->label))
          InterlockedIncrement(&a5_squad_changed);
        entry->showcase=true;
        InterlockedExchange(a5_check_after+bot,0);
      } else InterlockedIncrement(&a5_squad_unknown);
      ReleaseSRWLockExclusive(&a5_board_lock);
      if (match) a5_client_display(player,player+offset);
    }
  }
  a5_assign_squad_player(reference,player);
}

static bool a5_start_names(Addr mod,Addr host) {
  if (!a5_board_ready || !alpha_ai || !alpha5 || alpha_client || alpha_server ||
      !t5_role_count || !a5_names_layout(host)) return false;
  GameplayHook hooks[]={
    {0x16e79f2,7,1,"\x48\x8d\x9f\x90\x00\x00\x00",R2_VENEER(a5_name_update),(Addr)a5_name_tick_cb,{0x16e79f9},{0}},
    {0x180e065,5,1,"\xe8\x06\x08\x00\x00",R2_VENEER(p1_call),(Addr)a5_present_player,{0x180e06a},{0}},
    {0x187b5b3,5,1,"\xe8\xe8\x6f\x12\x00",R2_VENEER(p1_call),(Addr)a5_squad_member,{0x187b5b8},{0}}
  };
  a5_assign_name=(void (*)(Addr,const char *,const char *))(host+0x2e9fb0);
  a5_format_name=(void (*)(Addr,Addr))(host+0x17bbe30);
  a5_info_update=(void (*)(Addr,Addr,Addr))(host+0x180e870);
  bool squad=a5_squad_layout(host);
  a5_assign_squad_player=(void (*)(Addr,Addr))(host+0x19a25a0);
  a5_names_ready=gameplay_install(host,1,hooks,squad?ARRAYSIZE(hooks):ARRAYSIZE(hooks)-1,"display roles");
  plog("best squad roles: installed=%u",squad && a5_names_ready);
  repair_mod=mod;
  return a5_names_ready;
}
