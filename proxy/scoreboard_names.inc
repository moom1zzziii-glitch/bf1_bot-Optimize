/* Offline solo scoreboard only. The UI creates a separate UIScoreboardPlayerRow
   and copies its Name before publishing it. It cannot see later changes to
   the simulation's identity buffer. Keep the two sides independent. */
R2_DECL(a5_board_main);
R2_DECL(a5_board_extra);
typedef struct {
  unsigned team,slot,life;
  bool showcase;
  char initial[24],label[24],model[24];
} A5BoardEntry;
static A5BoardEntry a5_score_entries[254];
static SRWLOCK a5_board_lock=SRWLOCK_INIT;
static bool a5_board_ready;
static Addr (*a5_row_string)(Addr,const char *,unsigned);
static volatile LONG a5_board_main_reads,a5_board_extra_reads,a5_board_by_id,a5_board_by_label;
static volatile LONG a5_board_misses,a5_board_copied,a5_board_copy_failed;
static unsigned a5_board_published;
static ULONGLONG a5_next_board_report;
#include "display_names.inc"

static void a5_clear_board(void) {
  if (!a5_board_ready) return;
  AcquireSRWLockExclusive(&a5_board_lock);
  memset(a5_score_entries,0,sizeof a5_score_entries);
  for (unsigned i=0;i<ARRAYSIZE(a5_check_after);++i) InterlockedExchange(a5_check_after+i,0);
  ReleaseSRWLockExclusive(&a5_board_lock);
  a5_board_published=0;
}

static void a5_publish_board(const T5Roster *view) {
  if (!a5_board_ready) return;
  unsigned count=0;
  AcquireSRWLockExclusive(&a5_board_lock);
  for (unsigned i=0;i<ARRAYSIZE(a5_score_entries);++i) {
    const __typeof__(t5_labels[0]) *from=t5_labels+i;
    const T5BotView *p=i<view->n ? &view->bots[i] : NULL;
    A5BoardEntry *to=a5_score_entries+i;
    if (!p || !p->player || p->player!=from->player || p->team!=from->team ||
        (p->body && p->body!=from->body) || !from->old_name[0] ||
        (!from->label[0] && !a5_display_allowed()) ||
        !playing_team(p->team) || p->slot>=255) {
      to->team=0;to->showcase=false;
      continue;
    }
    const char *visible=from->label[0] ? from->label : from->old_name;
    bool new_life=to->team!=p->team || to->slot!=p->slot || to->life!=from->life ||
                  strcmp(to->label,visible) || strcmp(to->initial,from->old_name);
    if (new_life || !from->model[0]) to->showcase=false;
    if (new_life || strcmp(to->model,from->model))
      InterlockedExchange(a5_check_after+i,0);
    to->team=p->team;to->slot=p->slot;to->life=from->life;
    memcpy(to->initial,from->old_name,sizeof to->initial);
    memcpy(to->label,visible,sizeof to->label);
    memcpy(to->model,from->model,sizeof to->model);
    if (from->label[0]) ++count;
  }
  ReleaseSRWLockExclusive(&a5_board_lock);
  ULONGLONG now=GetTickCount64();
  if ((count && !a5_board_published) || (now>=a5_next_board_report && (a5_board_main_reads || a5_board_extra_reads || a5_names_ready))) {
    a5_names_report();
    plog("scoreboard roles: published=%u rows=%ld extra=%ld id=%ld initial=%ld copied=%ld missed=%ld failed=%ld",
         count,a5_board_main_reads,a5_board_extra_reads,a5_board_by_id,a5_board_by_label,
         a5_board_copied,a5_board_misses,a5_board_copy_failed);
    a5_next_board_report=now+5000;
  }
  a5_board_published=count;
}

/* A client row belongs to a different player object. Prefer the replicated
   NPC identity. Some client views expose only the original name. In that
   case require an unambiguous match on this team. Never relabel the local
   player, bots from the previous level or any online client. */
static bool a5_board_label(Addr player,const char *initial,unsigned size,char *out) {
  BYTE flags;
  if (!a5_board_ready || !player || !alpha_ai || !alpha5 || alpha_server || alpha_client ||
      !spot_read(player+0x1dd1,&flags,sizeof flags) || (flags&4)) return false;
  unsigned side=spot_int(player+0x1c34);
  if (!playing_team(side)) return false;
  unsigned bot=t5_bot_index(spot_ptr(player+0x38));
  unsigned slot=spot_int(player+0x1d08);
  const A5BoardEntry *found=NULL;
  bool direct=false;
  AcquireSRWLockShared(&a5_board_lock);
  if (bot<ARRAYSIZE(a5_score_entries)) {
    const A5BoardEntry *candidate=a5_score_entries+bot;
    if (candidate->team==side) {
      direct=true;
      found=candidate;
    }
  } else if (initial && size && size<24) {
    for (unsigned i=0;i<ARRAYSIZE(a5_score_entries);i++) {
      const A5BoardEntry *item=a5_score_entries+i;
      if (item->team!=side || strlen(item->initial)!=size || memcmp(item->initial,initial,size)) continue;
      if (item->slot==slot) { found=item; break; }
      if (found) { found=NULL; break; }
      found=item;
    }
  }
  if (found) memcpy(out,found->showcase?found->model:found->label,24);
  ReleaseSRWLockShared(&a5_board_lock);
  if (!found) { InterlockedIncrement(&a5_board_misses);return false; }
  if (direct) InterlockedIncrement(&a5_board_by_id);else InterlockedIncrement(&a5_board_by_label);
  return true;
}

static Addr a5_copy_score_label(Addr dest,const char *initial,unsigned size,Addr player) {
  char label[24];
  if (!a5_board_label(player,initial,size,label)) return a5_row_string(dest,initial,size);
  unsigned n=(unsigned)strlen(label);
  Addr result=a5_row_string(dest,label,n);
  char copied[24];
  if (spot_read(spot_ptr(dest),copied,n+1) && !memcmp(label,copied,n+1))
    InterlockedIncrement(&a5_board_copied);
  else InterlockedIncrement(&a5_board_copy_failed);
  return result;
}
static Addr a5_main_label(Addr dest,const char *initial,unsigned size,Addr player) {
  InterlockedIncrement(&a5_board_main_reads);
  return a5_copy_score_label(dest,initial,size,player);
}
static Addr a5_extra_label(Addr dest,const char *initial,unsigned size,Addr player) {
  InterlockedIncrement(&a5_board_extra_reads);
  return a5_copy_score_label(dest,initial,size,player);
}

/* Both paths construct a temporary string which is then copied to the
   row's Name field. Leave the global string routine and every other UI
   component alone. The two display paths must match as a pair. */
static bool a5_board_layout(Addr host) {
  return spot_bytes(host+0x303200,"\x48\x89\x5c\x24\x10\x48\x89\x6c\x24\x18\x56\x48\x83\xec\x20\x41\x8b\xd8",18) &&
         spot_bytes(host+0x18d2660,"\x49\x8b\xcf\xe8\x08\x91\xdf\xff\x4c\x8b\xf0\x48\x85\xc0",14) &&
         spot_bytes(host+0x18d2749,"\x48\x8d\x96\xf6\x02\x00\x00\x49\x83\xc8\xff\x49\xff\xc0",14) &&
         spot_bytes(host+0x18d275e,"\x48\x8d\x4c\x24\x30\xe8\x98\x0a\xa3\xfe\x90\x48\x8d\x4f\x10",15) &&
         spot_bytes(host+0x18d84b1,"\x45\x8b\xe0\x48\x8b\xfa\x4c\x8b\xf9\xb1\x01",11) &&
         spot_bytes(host+0x18d857d,"\x44\x8b\x47\x20\x44\x2b\x47\x18\x48\x8b\x57\x18",12) &&
         spot_bytes(host+0x18d8589,"\x48\x8d\x8c\x24\x80\x00\x00\x00\xe8\x6a\xac\xa2\xfe\x90\x48\x8d\x4b\x10",18);
}
static bool a5_start_board(Addr mod,Addr host) {
  if (!t5_role_count || !alpha_ai || !alpha5 || alpha_server || alpha_client || !a5_board_layout(host)) return false;
  GameplayHook rows[]={
    {0x18d2763,5,1,"\xe8\x98\x0a\xa3\xfe",R2_VENEER(a5_board_main),(Addr)a5_main_label,{0x18d2768},{0}},
    {0x18d8591,5,1,"\xe8\x6a\xac\xa2\xfe",R2_VENEER(a5_board_extra),(Addr)a5_extra_label,{0x18d8596},{0}}
  };
  a5_row_string=(Addr (*)(Addr,const char *,unsigned))(host+0x303200);
  a5_board_ready=gameplay_install(host,1,rows,ARRAYSIZE(rows),"scoreboard roles");
  repair_mod=mod;
  return a5_board_ready;
}
