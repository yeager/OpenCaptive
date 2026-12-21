#include "i18n.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

static int tests_run = 0;

#define TEST(name) do { printf("  %s... ", #name); name(); printf("ok\n"); tests_run++; } while(0)

static void test_english_passthrough(void) {
    i18n_init("en");
    assert(strcmp(i18n_get("SETTINGS"), "SETTINGS") == 0);
    assert(strcmp(i18n_get("QUIT"), "QUIT") == 0);
    assert(strcmp(_("ON"), "ON") == 0);
    i18n_free();
}

static void test_null_returns_empty(void) {
    i18n_init("en");
    assert(strcmp(i18n_get(NULL), "") == 0);
    i18n_free();
}

static void test_unknown_lang_passthrough(void) {
    i18n_init("xx");
    assert(strcmp(i18n_get_lang(), "en") == 0);
    assert(strcmp(i18n_get("SETTINGS"), "SETTINGS") == 0);
    i18n_free();
}

static void test_language_path_is_sanitized(void) {
    i18n_init("../sv");
    assert(strcmp(i18n_get_lang(), "en") == 0);
    assert(strcmp(i18n_get("SETTINGS"), "SETTINGS") == 0);
    i18n_free();
}

static void test_regional_language_is_normalized(void) {
    i18n_init("sv-SE");
    assert(strcmp(i18n_get_lang(), "sv") == 0);
    i18n_free();
}

static void test_get_lang(void) {
    i18n_init("sv");
    assert(strcmp(i18n_get_lang(), "sv") == 0);
    i18n_free();

    i18n_init("en");
    assert(strcmp(i18n_get_lang(), "en") == 0);
    i18n_free();
}

static void test_macro_works(void) {
    i18n_init("en");
    const char *s = _("QUIT");
    assert(strcmp(s, "QUIT") == 0);
    i18n_free();
}

static void test_holomap_strings_are_catalogued(void) {
    i18n_init("sv");
    assert(strcmp(_("MISSION COMPLETE!"), "UPPDRAG KLART!") == 0);
    assert(strcmp(_("Next: Mission %d of 10"),
                  "Nasta: Uppdrag %d av 10") == 0);
    assert(strcmp(_("ENTER: Launch    S: Shop"),
                  "ENTER: Starta    S: Butik") == 0);
    i18n_free();

    i18n_init("fr");
    assert(strcmp(_("MISSION COMPLETE!"), "MISSION TERMINEE !") == 0);
    i18n_free();
}

static void test_droid_ui_strings_are_catalogued(void) {
    i18n_init("sv");
    assert(strcmp(_("EQUIPMENT"), "UTRUSTNING") == 0);
    assert(strcmp(_("EMPTY"), "TOM") == 0);
    assert(strcmp(_("TAB:SWITCH ENTER:EQUIP/USE ESC:CLOSE"),
                  "TAB:BYT ENTER:UTRUSTA/ANVAND ESC:STANG") == 0);
    i18n_free();
}

/* A msgstr that fills the buffer to exactly one free slot and then hits an
 * unrecognized escape used to emit two bytes into that one slot, pushing the
 * terminator one byte past the end of load_po's stack buffer.  The parse must
 * stop before the pair instead, yielding 254 characters — the unfixed parser
 * produced 255 and wrote out of bounds. */
static void test_unknown_escape_at_buffer_end_is_truncated(void) {
    const char *key = "OVERFLOW_PROBE";
#ifdef _WIN32
    _mkdir("po");
#else
    mkdir("po", 0777);
#endif
    FILE *f = fopen("po/zz.po", "w");
    assert(f);
    fprintf(f, "msgid \"%s\"\nmsgstr \"", key);
    for (int i = 0; i < 254; i++) fputc('A', f);
    fprintf(f, "\\q\"\n");
    fclose(f);

    i18n_init("zz");
    const char *v = i18n_get(key);
    assert(strlen(v) == 254);
    for (int i = 0; i < 254; i++) assert(v[i] == 'A');
    i18n_free();
    remove("po/zz.po");
}

static void test_placement_recovery_strings_are_catalogued(void) {
    i18n_init("sv");
    assert(strcmp(_("Approach: east."), "Närma dig österut.") == 0);
    assert(strcmp(_("Explore: north."), "Utforska norrut.") == 0);
    assert(strcmp(_("W/S/Q/E: STEP  A/D: TURN  F: OPEN"),
                  "W/S/Q/E: STEG  A/D: SVÄNG  F: ÖPPNA") == 0);
    assert(strcmp(_("Placement %u: %s"), "Placering %u: %s") == 0);
    assert(strcmp(_("destination marker"), "målmarkör") == 0);
    assert(strcmp(_("source marker"), "startmarkör") == 0);
    assert(strcmp(_("FIND"), "SÖK") == 0);
    assert(strcmp(_("R: RECOVER  1-4: SWAP  F5: SAVE  F9: LOAD"),
                  "R: SÖK  1-4: BYT PLATS  F5: SPARA  F9: LADDA") == 0);
    i18n_free();
}

int main(void) {
    printf("i18n tests:\n");
    TEST(test_unknown_escape_at_buffer_end_is_truncated);
    TEST(test_english_passthrough);
    TEST(test_null_returns_empty);
    TEST(test_unknown_lang_passthrough);
    TEST(test_language_path_is_sanitized);
    TEST(test_regional_language_is_normalized);
    TEST(test_get_lang);
    TEST(test_macro_works);
    TEST(test_holomap_strings_are_catalogued);
    TEST(test_droid_ui_strings_are_catalogued);
    TEST(test_placement_recovery_strings_are_catalogued);
    printf("%d tests passed\n", tests_run);
    return 0;
}
