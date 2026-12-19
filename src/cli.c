/* cli.c - command line front end (also the test driver).  SPDX-License-Identifier: MIT */
#include "skin.h"
#include "regtweaks.h"
#include "plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

static void say(void *ud, const char *m) { (void)ud; puts(m); fflush(stdout); }

static int usage(void)
{
    puts(
"WineSkin CLI\n"
"  wineskin-cli dump  <file.dll>                      list icon groups / bitmaps / cursors\n"
"  wineskin-cli compare <wine.dll> <native.dll>       which resource ids exist in both\n"
"  wineskin-cli apply  --profile P.map --native DIR --wine DIR [--wine DIR ...]\n"
"                      [--only dll[,dll]] [--keep-png] [--dry-run]\n"
"  wineskin-cli restore --profile P.map --wine DIR [--wine DIR ...] [--dry-run]\n"
"  wineskin-cli reg [--version win7|win10|win11] [--icon-size N] [--theme C:\\path\\x.msstyles]\n"
"  wineskin-cli reg-export [same options]             print a .reg file instead of applying\n");
    return 2;
}

static const char *kname(uint32_t t)
{
    switch (t) { case PE_RT_GROUP_ICON: return "ICON"; case PE_RT_BITMAP: return "BITMAP"; case PE_RT_GROUP_CURSOR: return "CURSOR"; default: return NULL; }
}

static int load_set(const char *path, PeResSet *s)
{
    uint8_t *b; size_t n; char err[200];
    if (plat_read_file(path, &b, &n)) { fprintf(stderr, "cannot read %s\n", path); return -1; }
    if (pe_read_resources(b, n, s, err, sizeof err)) { fprintf(stderr, "%s: %s\n", path, err); free(b); return -1; }
    free(b);
    return 0;
}

static int cmd_dump(const char *path)
{
    PeResSet s; char nm[96];
    if (load_set(path, &s)) return 1;
    for (size_t i = 0; i < s.count; i++) {
        PeItem *it = &s.items[i]; const char *k; PeName n;
        if (it->type_str || !(k = kname(it->type))) continue;
        n.id = it->name; n.str = it->name_str;
        pe_name_to_ascii(n, nm, sizeof nm);
        printf("%-6s %-24s lang=0x%03x %6u bytes", k, nm, it->lang, it->size);
        if (it->type == PE_RT_GROUP_ICON || it->type == PE_RT_GROUP_CURSOR) {
            PeGroupEntry e[32]; int c = pe_group_entries(&s, it, it->type == PE_RT_GROUP_ICON ? PE_RT_ICON : PE_RT_CURSOR, e, 32);
            printf("  sizes:");
            for (int q = 0; q < c; q++) printf(" %ux%u/%ubpp%s", e[q].width, e[q].height, e[q].bitcount, e[q].is_png ? "(png)" : "");
        }
        putchar('\n');
    }
    pe_set_free(&s);
    return 0;
}

static int cmd_compare(const char *wine, const char *nat)
{
    PeResSet a, b; int both = 0, only_w = 0;
    if (load_set(wine, &a)) return 1;
    if (load_set(nat, &b)) { pe_set_free(&a); return 1; }
    for (size_t i = 0; i < a.count; i++) {
        PeItem *it = &a.items[i]; PeName n; char nm[96]; const char *k;
        if (it->type_str || !(k = kname(it->type))) continue;
        n.id = it->name; n.str = it->name_str; pe_name_to_ascii(n, nm, sizeof nm);
        if (pe_set_find(&b, it->type, n)) { both++; printf("both      %-6s %s\n", k, nm); }
        else { only_w++; printf("wine-only %-6s %s\n", k, nm); }
    }
    printf("-- %d resources exist in both files (auto-match will replace these), %d only in Wine\n", both, only_w);
    pe_set_free(&a); pe_set_free(&b);
    return 0;
}

int cli_main(int argc, char **argv)
{
    const char *profile_path = NULL, *native = NULL, *only = NULL;
    const char *wine[16]; size_t nw = 0;
    RegOptions ro; int keep_png = 0, dry = 0;
    const char *cmd;
    memset(&ro, 0, sizeof ro);
    if (argc < 2) return usage();
    cmd = argv[1];
    if (!strcmp(cmd, "dump") && argc == 3) return cmd_dump(argv[2]);
    if (!strcmp(cmd, "compare") && argc == 4) return cmd_compare(argv[2], argv[3]);
    for (int i = 2; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--profile") && i + 1 < argc) profile_path = argv[++i];
        else if (!strcmp(a, "--native") && i + 1 < argc) native = argv[++i];
        else if (!strcmp(a, "--wine") && i + 1 < argc && nw < 16) wine[nw++] = argv[++i];
        else if (!strcmp(a, "--only") && i + 1 < argc) only = argv[++i];
        else if (!strcmp(a, "--keep-png")) keep_png = 1;
        else if (!strcmp(a, "--dry-run")) dry = 1;
        else if (!strcmp(a, "--version") && i + 1 < argc) ro.win_version = argv[++i];
        else if (!strcmp(a, "--icon-size") && i + 1 < argc) ro.icon_size = atoi(argv[++i]);
        else if (!strcmp(a, "--theme") && i + 1 < argc) ro.theme_msstyles = argv[++i];
        else return usage();
    }
    if (!strcmp(cmd, "reg-export")) {
        char *t = regtweaks_make_reg_text(&ro);
        if (!t) { fputs("reg-export is only available in the Linux test build\n", stderr); return 1; }
        fputs(t, stdout); free(t); return 0;
    }
    if (!strcmp(cmd, "reg")) return regtweaks_apply(&ro, "wineskin-registry-backup.reg", say, NULL) ? 1 : 0;

    if (!strcmp(cmd, "apply") || !strcmp(cmd, "restore")) {
        Profile p; char err[200]; int *en = NULL, rc;
        SkinJob j;
        int is_apply = !strcmp(cmd, "apply");
        if (!profile_path || !nw || (is_apply && !native)) return usage();
        if (profile_load_file(profile_path, &p, err, sizeof err)) { fprintf(stderr, "profile: %s\n", err); return 1; }
        if (only) {
            en = calloc(p.ntargets ? p.ntargets : 1, sizeof *en);
            for (size_t i = 0; i < p.ntargets; i++) {
                const char *q = only; size_t l = strlen(p.targets[i].dll);
                while ((q = strstr(q, p.targets[i].dll)) != NULL) {
                    if ((q == only || q[-1] == ',') && (q[l] == 0 || q[l] == ',')) { en[i] = 1; break; }
                    q++;
                }
            }
        }
        memset(&j, 0, sizeof j);
        j.native_dir = native; j.wine_dirs = wine; j.nwine = nw; j.profile = &p; j.enabled = en;
        j.strip_png = !keep_png; j.dry_run = dry; j.log = say;
        printf("Profile: %s\n", p.name[0] ? p.name : profile_path);
        rc = is_apply ? skin_apply(&j) : skin_restore(&j);
        free(en); profile_free(&p);
        return rc ? 1 : 0;
    }
    return usage();
}

#ifdef WINESKIN_CLI_MAIN
#ifdef _WIN32
int wmain(int argc, wchar_t **wargv)
{
    char **argv = calloc((size_t)argc + 1, sizeof *argv);
    for (int i = 0; i < argc; i++) {
        int n = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, NULL, 0, NULL, NULL);
        argv[i] = malloc((size_t)n);
        WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, argv[i], n, NULL, NULL);
    }
    return cli_main(argc, argv);
}
#else
int main(int argc, char **argv) { return cli_main(argc, argv); }
#endif
#endif
