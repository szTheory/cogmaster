/* The BIOS boot option through the adapter, one leg per call. The cmake script that registers the
   test builds the system folders, asks the runner for the frame digest each leg must give, and
   passes the leg's setup and what it must see: the digest at frame K, how often the adapter asked
   for the system folder, how many lines it logged, a word that line must hold and the Game Gear
   mode option (auto unless a leg says otherwise). The folder is
   given as a path, or as @null (the frontend answers NULL), @empty (an empty string), @long (a path
   no 512-byte buffer holds) or @false=PATH (the frontend answers false although it fills the path
   in). The adapter must fall back to the fast boot on every refusal, so the digest of a refusal is
   the fast one. A cartridge of @nocontent or @nocontent-gg loads with no content instead of a
   file, so the no-cartridge BIOS path is judged against the runner's; the -gg marker also selects
   the Game Gear machine option. */

static int bios_ends_with(const char *s, const char *tail)
{
    size_t n = strlen(s), t = strlen(tail);
    return n >= t && strcmp(s + n - t, tail) == 0;
}

/* a: cartridge, frames, digest, boot, region, folder, calls, lines, word; gg_mode: the Game Gear
   mode option, "auto" when a leg names none. */
static int bios_test(char **a, const char *gg_mode)
{
    static uint8_t image[262144];
    static char long_dir[600];
    int nocontent = strcmp(a[0], "@nocontent") == 0 || strcmp(a[0], "@nocontent-gg") == 0;
    int gg = nocontent ? strcmp(a[0], "@nocontent-gg") == 0 : bios_ends_with(a[0], ".gg");
    size_t n = 0;
    if (!nocontent) {
        FILE *f = fopen(a[0], "rb");
        if (f == NULL) {
            return 1;
        }
        n = fread(image, 1u, sizeof image, f);
        CHECK(n != 0u && feof(f));
        CHECK_EQ_U64(fclose(f), 0u);
    }
    want_w = gg ? 160u : 256u;
    want_h = gg ? 144u : 192u;
    option_machine = nocontent && gg ? "gg" : NULL;
    option_mode = gg_mode;
    option_boot = a[3];
    option_region = a[4];
    if (strcmp(a[5], "@null") == 0) {
        system_dir = NULL;
    } else if (strcmp(a[5], "@empty") == 0) {
        system_dir = "";
    } else if (strcmp(a[5], "@long") == 0) {
        memset(long_dir, 'a', sizeof long_dir - 1u);
        system_dir = long_dir;
    } else if (strncmp(a[5], "@false=", 7u) == 0) {
        system_dir = a[5] + 7;
        system_dir_false = 1;
    } else {
        system_dir = a[5];
    }
    p_set_environment(env);
    p_init();
    set_callbacks();
    struct retro_game_info game = {0};
    game.data = image;
    game.size = n;
    /* The content name is what a frontend passes too, and the adapter's own extension rule reads
       it: a headerless .sg image resolves to the SG-1000 from this path alone. */
    game.path = a[0];
    bool loaded = p_load_game(nocontent ? NULL : &game);
    CHECK(loaded);
    if (loaded) {
        char hex[65];
        for (unsigned i = parse(a[1]); i != 0u; i--) {
            (void)run_one();
        }
        hash_frame(hex);
        check_string("frame digest", hex, a[2]);
        CHECK_EQ_U64(video_bad, 0u);
        CHECK_EQ_U64(system_dir_calls, parse(a[6]));
        CHECK_EQ_U64(log_lines, parse(a[7]));
        if (log_lines != 0u && strcmp(a[8], "-") != 0 && strstr(last_log, a[8]) == NULL) {
            fprintf(stderr, "log line \"%s\" lacks \"%s\"\n", last_log, a[8]);
            check_failures++;
        }
        /* The line names the file and never the folder. */
        if (log_lines != 0u && system_dir != NULL && system_dir[0] != '\0' &&
            strstr(last_log, system_dir) != NULL) {
            fprintf(stderr, "the log line holds the system folder\n");
            check_failures++;
        }
        CHECK_EQ_U64(options_calls, 1u);
        p_unload_game();
    }
    p_deinit();
    return loaded && check_failures == 0 ? 0 : 1;
}

/* A no-content BIOS boot with the machine, region and FM options given: loads and returns the
   cached serialized state size, or 0 when the module refused the load. The YM2413 block is
   part of the state only when the unit is attached, so the size says whether the FM option
   reached the profile. */
static size_t bios_nocontent_size(const char *machine, const char *region, const char *fm,
                                  const char *dir)
{
    size_t size;
    option_machine = machine;
    option_region = region;
    option_fm = fm;
    option_boot = "bios";
    system_dir = dir;
    system_dir_false = 0;
    p_set_environment(env);
    p_init();
    set_callbacks();
    if (!p_load_game(NULL)) {
        p_deinit();
        return 0u;
    }
    size = p_serialize_size();
    p_unload_game();
    p_deinit();
    return size;
}

/* The FM option reaches a no-content BIOS boot exactly as it does a content load: Automatic
   attaches the YM2413 on a Japanese console and Off detaches it, and On attaches it on an
   export console where Automatic does not. Each pair differs in the option alone, so the
   state that carries the chip's block is the larger one; if the option were dropped, every
   pair would be equal. */
static int bios_fm_test(const char *dir_j, const char *dir_u)
{
    size_t japan_auto = bios_nocontent_size(NULL, "ntsc-j", "auto", dir_j);
    size_t japan_off = bios_nocontent_size(NULL, "ntsc-j", "off", dir_j);
    size_t export_auto = bios_nocontent_size(NULL, "ntsc-u", "auto", dir_u);
    size_t export_on = bios_nocontent_size(NULL, "ntsc-u", "on", dir_u);
    CHECK(japan_auto != 0u && japan_off != 0u);
    CHECK(export_auto != 0u && export_on != 0u);
    if (!(japan_off < japan_auto)) {
        fprintf(stderr,
                "no-content BIOS, Japan: FM Off state %lu is not smaller than Automatic %lu\n",
                (unsigned long)japan_off, (unsigned long)japan_auto);
        check_failures++;
    }
    if (!(export_auto < export_on)) {
        fprintf(stderr,
                "no-content BIOS, export: FM On state %lu is not larger than Automatic %lu\n",
                (unsigned long)export_on, (unsigned long)export_auto);
        check_failures++;
    }
    return check_failures != 0 ? 1 : 0;
}
