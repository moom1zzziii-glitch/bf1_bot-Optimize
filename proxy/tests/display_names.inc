/* Separate server and client strings, with the client HUD holding its own
   preformatted copy. The test must update all of them without pressing Tab. */
static unsigned hud_callbacks,formatted;
static void test_squad_assign(Addr out,Addr player) {
    strcpy((char*)out,(const char*)spot_ptr(player+0x18));
}
static void test_name_set(Addr string,const char *begin,const char *end) {
    Addr *p=(Addr *)string;
    assert(end>=begin && (size_t)(end-begin)<128);
    if (p[2]-p[0]<=(size_t)(end-begin)) {
        char *b=(char *)malloc(128);
        assert(b);
        free((void *)p[0]);
        p[0]=(Addr)b;p[2]=p[0]+128;
    }
    memcpy((void *)p[0],begin,end-begin);
    p[1]=p[0]+(end-begin);
    *(char *)p[1]=0;
}
static void test_format_name(Addr dest,Addr player) {
    const char *name=(const char *)spot_ptr(player+0x18);
    assert(strlen(name)<24);
    snprintf((char *)dest,128,"%s",name);
    ++formatted;
}
static void test_ui_info(Addr source,Addr player,Addr local) {
    assert(source==51 && player && local);
    ++hud_callbacks;
}
static void initial_display(Addr player,const char *name) {
    Addr *str=(Addr *)(player+0x18);
    str[0]=(Addr)malloc(strlen(name)+1);assert(str[0]);
    strcpy((char *)str[0],name);str[1]=str[0]+strlen(name);str[2]=str[1]+1;
    strcpy((char *)(player+0x40),name);
}
static void test_all_labels(T5Roster *view,Addr ordinary,Addr recon,Addr rare) {
    static BYTE client[0x3800],local[0x3800];
    Addr server=roster[1],c=(Addr)client,h=(Addr)local;
    unsigned offset=0x2000;
    AT(unsigned,t5_host,0x34a87b0)=offset;
    Addr ui=c+offset;
    a5_assign_name=test_name_set; a5_format_name=test_format_name;
    a5_info_update=test_ui_info;
    alpha_ai=alpha5=true;alpha_server=alpha_client=false;
    a5_board_ready=a5_names_ready=true;
    memset(t5_labels,0,sizeof t5_labels);
    for(unsigned i=0;i<ARRAYSIZE(a5_check_after);i++) InterlockedExchange(a5_check_after+i,0);
    AT(Addr,c,0)=AT(Addr,h,0)=t5_host+0x2aff928;
    AT(Addr,ui,0)=AT(Addr,h+offset,0)=t5_host+0x2d0e688;
    AT(Addr,c,0x38)=AT(Addr,server,0x38);
    AT(unsigned,c,0x1c34)=AT(unsigned,h,0x1c34)=2;
    AT(BYTE,h,0x1dd1)=4;
    AT(Addr,h,0x38)=91;
    initial_display(server,"RedLynx");
    initial_display(c,"RedLynx");initial_display(h,"Local");
    strcpy((char *)(ui+0x2f6),"RedLynx");
    AT(Addr,server,0x11a8)=ordinary;t5_role_names(view);
    const char *longer="\xE7\x8A\xAC\xE8\xB5\xB0\xE6\xA4\x9B";
    assert(!strcmp((char *)spot_ptr(server+0x18),longer));
    assert(!strcmp((char *)spot_ptr(c+0x18),"RedLynx"));
    frame_gpr[DI]=ui;frame_gpr[CX]=777;frame_gpr[DX]=888;
    RUN(a5_name_update,a5_name_tick_cb);
    assert(frame_gpr[BX]==ui+0x90 && frame_gpr[DI]==ui && frame_gpr[CX]==777 && frame_gpr[DX]==888);
    assert(!strcmp((char*)spot_ptr(c+0x18),longer));
    assert(!strcmp((char*)(ui+0x2f6),longer));
    assert(!strcmp((char*)(c+0x40),longer));
    AT(Addr,server,0x11a8)=recon; t5_role_names(view);
    a5_present_player(51,c,h);
    assert(!strcmp((char*)spot_ptr(c+0x18),"jacket") && !strcmp((char *)(ui+0x2f6),"jacket"));
    t5_elites[1][0]=(T5Elite){.player=server,.bot=0,.body=view->bots[0].body,.kit=rare,.spawned=true};
    t5_role_names(view);a5_name_tick_cb(ui);
    assert(!strcmp((char*)spot_ptr(c+0x18),"label") && !strcmp((char*)(ui+0x2f6),"label"));
    strcpy((char*)(ui+0x2f6),"RedLynx"); /* native HUD cache rebuilt after spawn */
    a5_check_after[0]=0;a5_name_tick_cb(ui);
    assert(!strcmp((char*)(ui+0x2f6),"label"));
    a5_check_after[0]=0;a5_name_tick_cb(ui);
    assert(formatted==4 && !a5_name_error);
    a5_present_player(51,h,h);
    a5_name_tick_cb(h+offset);
    assert(hud_callbacks==2 && !strcmp((char *)spot_ptr(h+0x18),"Local"));
    assert(spot_ptr(c+0x38)==T5_BOT_BASE+1 && spot_ptr(h+0x38)==91);
    a5_assign_squad_player=test_squad_assign;
    char result[24];
    AT(unsigned,c,0x1d08)=view->bots[0].slot+1;
    a5_squad_member((Addr)result,c);
    assert(!strcmp(result,"label") && !a5_score_entries[0].showcase);
    AT(unsigned,c,0x1d08)=view->bots[0].slot;
    a5_squad_member((Addr)result,h);
    assert(!strcmp(result,"Local") && !a5_score_entries[0].showcase);
    a5_squad_member((Addr)result,c);
    assert(!strcmp(result,"jacket") && !strcmp((char*)(ui+0x2f6),"jacket"));
    assert(!strcmp((char*)spot_ptr(server+0x18),"label") && a5_squad_changed==1);
    t5_role_names(view);
    a5_check_after[0]=0;a5_name_tick_cb(ui);
    assert(!strcmp((char*)(ui+0x2f6),"jacket") && a5_score_entries[0].showcase);
    char board[24];
    assert(a5_board_label(c,"label",5,board) && !strcmp(board,"jacket"));
    a5_clear_board();
    t5_role_names(view);a5_name_tick_cb(ui);
    assert(!strcmp((char*)(ui+0x2f6),"label") && !a5_score_entries[0].showcase);
    puts("Best squad: battle elite, restored presentation class, repeated HUD copy, stale slot, human and round transition OK");
    t5_elites[1][0]=(T5Elite){0};
    AT(Addr,server,0x11a8)=ordinary;
    t5_role_names(view);
    alpha_client=true;a5_check_after[0]=0;a5_name_tick_cb(ui);
    assert(!strcmp((char*)(ui+0x2f6),"label"));
    alpha_client=false;alpha_server=true;a5_name_tick_cb(ui);
    assert(!strcmp((char*)(ui+0x2f6),"label"));
    alpha_server=false;
    AT(Addr,server,0x11a8)=0;
    t5_role_names(view);a5_name_tick_cb(ui);
    assert(!strcmp((char*)spot_ptr(server+0x18),"RedLynx") &&
           !strcmp((char*)spot_ptr(c+0x18),"RedLynx") && !strcmp((char*)(ui+0x2f6),"RedLynx"));
    a5_clear_board();
    Addr living=view->bots[0].body;
    view->bots[0].body=AT(Addr,server,0x1d18)=0;
    AT(Addr,server,0x11a8)=recon;
    memset(t5_labels,0,sizeof t5_labels);
    t5_role_names(view);a5_name_tick_cb(ui);
    assert(a5_board_published==1 && !strcmp((char*)(ui+0x2f6),"jacket"));
    view->bots[0].body=AT(Addr,server,0x1d18)=living;
    a5_clear_board();a5_board_ready=a5_names_ready=false;
    puts("Best squad: known ordinary role available before first body, no previous map required");
    free((void*)spot_ptr(server+0x18));free((void*)spot_ptr(c+0x18));free((void*)spot_ptr(h+0x18));
    memset((void*)(server+0x18),0,24);AT(Addr,server,0x11a8)=0;
    alpha_server=true;
    puts("Shared names: server, client, HUD, player-info refresh, stale cache, human, offline scope and no-Tab relabel OK");
}
