/* Optional, per-profile kit display names. Only the offline simulation
   receives the table; the local UI consumes its matched names. */
typedef struct { char kit[84],name[24]; } T5RoleLabel;
static T5RoleLabel t5_roles[512];
static unsigned t5_role_count;
static struct {
  Addr player,body,kit,role;
  unsigned team,life;
  char old_name[24],label[24],model[24];
} t5_labels[254];

#include "scoreboard_names.inc"

static int t5_label_order(const void *a,const void *b) {
  return _stricmp(((const T5RoleLabel *)a)->kit,((const T5RoleLabel *)b)->kit);
}

static bool t5_load_roles(const WCHAR *path) {
  FILE *in=_wfopen(path,L"rb");
  t5_role_count=0;
  if (!in) return false;
  char line[128];
  unsigned n=0;
  bool valid=true;
  while (fgets(line,sizeof line,in)) {
    char *tab=strchr(line,'\t');
    if (!tab || n==ARRAYSIZE(t5_roles)) { valid=false;break; }
    *tab++=0;
    size_t k=strlen(line),len=strcspn(tab,"\r\n");
    tab[len]=0;
    if (!k || k>=sizeof(t5_roles[0].kit) || !len || len>=sizeof(t5_roles[0].name) ||
        k!=strspn(line,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") ||
        !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,tab,(int)len,NULL,0)) { valid=false;break; }
    for (size_t i=0;i<len;i++) if ((BYTE)tab[i]<32 || tab[i]==127) valid=false;
    if (!valid) break;
    strcpy(t5_roles[n].kit,line);
    memcpy(t5_roles[n].name,tab,len+1);
    ++n;
  }
  valid=valid && !ferror(in) && feof(in);
  fclose(in);
  if (!valid || !n) return false;
  qsort(t5_roles,n,sizeof(*t5_roles),t5_label_order);
  for (unsigned i=1;i<n;i++) if (!t5_label_order(t5_roles+i-1,t5_roles+i)) return false;
  t5_role_count=n;
  return true;
}

static void t5_open_roles(void) {
  WCHAR path[PATH_CAP];
  DWORD length=GetEnvironmentVariableW(L"BF1BOT_ALPHA_ROLE_TABLE",path,ARRAYSIZE(path));
  if (!length) return;
  if (length>=ARRAYSIZE(path) || !t5_load_roles(path)) plog("role names: invalid profile table");
  else plog("role names: %u validated kit labels",t5_role_count);
}

static const char *t5_role_label(Addr kit) {
  char path[100];
  if (!kit || !elite_read_name(kit,path,sizeof path) || _strnicmp(path,"Gameplay/Kits/",14)) return NULL;
  T5RoleLabel key;
  if (strlen(path+14)>=sizeof key.kit) return NULL;
  strcpy(key.kit,path+14);
  T5RoleLabel *hit=bsearch(&key,t5_roles,t5_role_count,sizeof(*t5_roles),t5_label_order);
  return hit ? hit->name : NULL;
}

static void t5_role_names(const T5Roster *view) {
  unsigned changed=0;
  for (unsigned bot=0;bot<view->n && bot<ARRAYSIZE(t5_labels);bot++) {
    const T5BotView *b=&view->bots[bot];
    if (!playing_team(b->team) || t5_owned(b->player)!=(int)bot ||
        spot_ptr(b->player+0x1d18)!=b->body || spot_int(b->player+0x1c34)!=b->team) continue;
    __typeof__(t5_labels[0]) *slot=t5_labels+bot;
    /* Seed a known ordinary kit during the initial deployment screen.
       A temporary absence between lives must not erase an existing identity. */
    if (!b->body && (!a5_display_allowed() ||
        (slot->player==b->player && slot->team==b->team && slot->label[0]))) continue;
    /* The permission callback restores an ordinary role even when an
       elite actually spawned. Prefer that life over the restored row. */
    Addr role=spot_ptr(b->player+0x11a8),kit=role;
    AcquireSRWLockShared(&elite_lock);
    T5Elite *seat=t5_for_bot(b->player,bot,b->team-1);
    if (seat && seat->spawned && b->body && seat->body==b->body) kit=seat->kit;
    ReleaseSRWLockShared(&elite_lock);
    bool different=slot->player!=b->player || slot->body!=b->body || slot->kit!=kit ||
                   slot->role!=role || slot->team!=b->team;
    if (different) {
      const char *label=t5_role_label(kit);
      const char *model=kit==role ? label : t5_role_label(role);
      if (slot->player!=b->player || slot->team!=b->team) memset(slot,0,sizeof *slot);
      if (slot->body!=b->body || slot->kit!=kit) ++slot->life;
      slot->player=b->player;slot->body=b->body;slot->kit=kit;slot->team=b->team;
      slot->role=role;
      strcpy(slot->label,label ? label : "");
      strcpy(slot->model,model ? model : "");
    }
    BotIdentity current;
    Addr address=b->player+0x38;
    if (!spot_read(address,&current,sizeof current) || current.id!=T5_BOT_BASE+bot+1 ||
        !current.name[0] || !memchr(current.name,0,sizeof current.name) ||
        !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,current.name,-1,NULL,0)) continue;
    if (!slot->old_name[0] && slot->label[0]) memcpy(slot->old_name,current.name,sizeof current.name);
    if (a5_board_ready && !a5_display_allowed()) continue;
    const char *next=slot->label[0] ? slot->label : slot->old_name;
    a5_server_display(b->player,bot,next);
    if (!next[0] || !strcmp(current.name,next)) continue;
    BotIdentity *identity=(BotIdentity *)address;
    if (identity->id!=current.id) continue;
    char label[sizeof current.name]={0};
    strcpy(label,next);
    memcpy(identity->name,label,sizeof identity->name);
    /* A newly unmapped kit must also restore the original client name.
       Retain the callsign until this NPC leaves the roster. */
    if (!slot->label[0] && !a5_display_allowed()) slot->old_name[0]=0;
    ++changed;
  }
  if (a5_board_ready) a5_publish_board(view);
  else if (changed) plog("role names: %u server labels changed, scoreboard not confirmed",changed);
}
