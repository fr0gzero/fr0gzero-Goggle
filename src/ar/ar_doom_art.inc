/* Everything else from the Doom file: guns, pick-ups, shots, the key, the letters and numbers. What it hasn't got stays as it was */
static const char *const FD_NAME[FD_COUNT] = {
    "SHELA0", "CLIPA0", "ROCKA0", "CELLA0", "MEDIA0", "SBOXA0", "AMMOA0", "BROKA0", "CELPA0", "STIMA0",
    "PSTRA0", "BPAKA0", "BKEYA0", "BKEYB0", "RKEYA0", "YKEYA0", "SHOTA0", "SGN2A0", "MGUNA0", "LAUNA0",
    "PLASA0", "BFUGA0", "BAL1A0", "BAL1B0", "BAL2A0", "BAL2B0", "APLSA0", "APLSB0", "FIREA0", "FIREB0",
    "FIREC0", "FIRED0", "MISLA1", "MISLB0", "MISLC0", "MISLD0", "PUFFA0", "PUFFB0", "PUFFC0", "PLSSA0",
    "PLSSB0", "PLSEA0", "PLSEB0", "PLSEC0", "FATBA1", "FATBB1", "CSAWA0", "TFOGA0", "TFOGB0", "TFOGC0",
    "TFOGD0", "TFOGE0", "TFOGF0", "TFOGG0", "TFOGH0", "TFOGI0", "TFOGJ0", "", "", "",
    "", "STTPRCNT", "STTNUM0", "STTNUM1", "STTNUM2", "STTNUM3", "STTNUM4", "STTNUM5", "STTNUM6", "STTNUM7",
    "STTNUM8", "STTNUM9", "STYSNUM0", "STYSNUM1", "STYSNUM2", "STYSNUM3", "STYSNUM4", "STYSNUM5", "STYSNUM6", "STYSNUM7",
    "STYSNUM8", "STYSNUM9", "STKEYS0", "STKEYS1", "STKEYS2", "STCFN065", "STCFN066", "STCFN067", "STCFN068", "STCFN069",
    "STCFN070", "STCFN071", "STCFN072", "STCFN073", "STCFN074", "STCFN075", "STCFN076", "STCFN077", "STCFN078", "STCFN079",
    "STCFN080", "STCFN081", "STCFN082", "STCFN083", "STCFN084", "STCFN085", "STCFN086", "STCFN087", "STCFN088", "STCFN089",
    "STCFN090", "STCFN048", "STCFN049", "STCFN050", "STCFN051", "STCFN052", "STCFN053", "STCFN054", "STCFN055", "STCFN056",
    "STCFN057", "STCFN033", "STCFN037", "STCFN043", "STCFN045", "STCFN046", "STCFN047", "STCFN058", "", "",
    ""};
static int fd_used = FD_COLOURS;
static bool fd_take(aw_wads *w, int id, const char *name) {
    aw_pic a;
    if (!*name || !aw_get(w, name, &a)) return false;
    uint16_t *t = malloc((size_t)(a.w * a.h) * 2);
    bool fits = t != NULL;
    for (int i = 0; fits && i < a.w * a.h; i++) {
        uint32_t c = a.px[i];
        if (c && (c >> 16 & 255) - 0x74u < 0x17u && (c >> 8 & 255) - 0x74u < 0x17u && (c & 255) - 0x74u < 0x17u) c = 0xff707070u;   /* the see-through grey */
        int k = c ? FD_COLOURS : 0;
        while (c && k < fd_used && fd_pal[k] != c) k++;
        if (k == fd_used) {
            if (fd_used >= (int)(sizeof fd_pal / sizeof *fd_pal)) { fits = false; break; }
            fd_pal[fd_used++] = c;
        }
        t[i] = (uint16_t)k;
    }
    if (fits) fd_img[id] = (fd_pic){a.w, a.h, t};
    else free(t);
    free(a.px);
    return fits;
}
static bool dm_gun(aw_wads *w, int pic, const char *name) {
    aw_pic a;
    if (!aw_get(w, name, &a)) return false;
    free(PIC[pic].px);
    PIC[pic] = scaled(a.px, a.w, a.h, -a.x - 160, -a.y - 168);
    free(a.px);
    return true;
}
static bool dm_shot(aw_wads *w, int pic, const char *name) {   /* what flies: its middle is where it is */
    aw_pic a;
    if (!aw_get(w, name, &a)) return false;
    for (int i = 0; i < a.w * a.h; i++) {
        const uint32_t c = a.px[i];
        if (c && (c >> 16 & 255) - 0x74u < 0x17u && (c >> 8 & 255) - 0x74u < 0x17u && (c & 255) - 0x74u < 0x17u) a.px[i] = 0xff707070u;
    }
    NEWP[pic].w = (int16_t)a.w, NEWP[pic].h = (int16_t)a.h, NEWP[pic].x = (int16_t)(-a.w / 2), NEWP[pic].y = (int16_t)(-a.h / 2), NEWPX[pic] = a.px;
    return true;
}
static struct { bool shotgun, gat, rocket, super, boom, blood, fly; } dm_has;
bool ag_doom(void) { return dm_on; }
int ag_doom_boss(void) { return dm_boss; }
const char *ag_doom_load(const char *const *dirs, int n, bool monsters) {
    static char names[80];
    aw_wads *w = aw_open(dirs, n);
    if (!w) return NULL;
    snprintf(names, sizeof names, "%s", aw_names(w));
    static const struct { uint8_t pic; const char *name; } GUNS[] = {
        {P_SAW, "SAWGA0"}, {P_SAW + 1, "SAWGB0"}, {P_SAW + 2, "SAWGC0"}, {P_SAW + 3, "SAWGD0"},
        {P_PL, "PLSGA0"}, {P_PL + 1, "PLSGB0"}, {P_PL + 2, "PLSFA0"}, {P_PL + 3, "PLSFB0"},
        {P_BFG, "BFGGA0"}, {P_BFG + 1, "BFGGB0"}, {P_BFG + 2, "BFGFA0"}, {P_BFG + 3, "BFGFB0"}};
    for (unsigned i = 0; i < sizeof GUNS / sizeof *GUNS; i++) dm_gun(w, GUNS[i].pic, GUNS[i].name);
    if (aw_has(w, "SHTGD0") && aw_has(w, "SHTFB0")) {
        static const char *const S[6] = {"SHTGA0", "SHTGB0", "SHTGC0", "SHTGD0", "SHTFA0", "SHTFB0"};
        for (int i = 0; i < 6; i++) dm_has.shotgun |= dm_gun(w, P_SG + i, S[i]);
    }
    if (aw_has(w, "CHGGB0") && aw_has(w, "CHGFB0")) dm_has.gat = dm_gun(w, P_GAT_A, "CHGGA0") && dm_gun(w, P_GAT_B, "CHGGB0") && dm_gun(w, P_GATF_A, "CHGFA0") && dm_gun(w, P_GATF_B, "CHGFB0");
    if (aw_has(w, "MISGB0") && aw_has(w, "MISFD0")) dm_has.rocket = dm_gun(w, P_RL + RL_GUN, "MISGA0") && dm_gun(w, P_RL + RL_KICK, "MISGB0") && dm_gun(w, P_RL + RL_F0, "MISFA0") && dm_gun(w, P_RL + RL_F1, "MISFB0") && dm_gun(w, P_RL + RL_F2, "MISFC0") && dm_gun(w, P_RL + RL_F3, "MISFD0");
    if (aw_has(w, "SHT2J0")) {
        char s[7] = "SHT2A0";
        for (int i = 0; i < 10; i++) s[4] = (char)('A' + i), dm_has.super |= dm_gun(w, P_SS + i, s);
    }
    static const char *const FLY[] = {"PLSSA0", "PLSSB0", "PLSEA0", "PLSEB0", "PLSEC0", "PLSED0", "PLSEE0", "BFS1A0", "BFS1B0", "BFE1A0", "BFE1B0", "BFE1C0", "BFE1D0", "BFE1E0", "BFE1F0"};
    for (int i = 0; i < 15; i++) dm_shot(w, N_BOLT + i, FLY[i]);
    for (int i = 0; i < FD_COUNT; i++) fd_take(w, i, FD_NAME[i]);
    fd_take(w, FD_APLSA0, "BAL7A1A5"), fd_take(w, FD_APLSB0, "BAL7B1B5");   /* green fire is what a Baron throws */
    dm_has.fly = fd_take(w, FD_BLUD + 3, "MISLA5");
    dm_has.boom = aw_has(w, "MISLD0");
    dm_has.blood = fd_take(w, FD_BLUD, "BLUDC0") & fd_take(w, FD_BLUD + 1, "BLUDB0") & fd_take(w, FD_BLUD + 2, "BLUDA0");
    if (monsters) dm_monsters(w);
    aw_close(w);
    return names;
}
