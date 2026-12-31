/* What the shelf reads: versions, GitHub's answers, packages, catalogs. */
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "catalog.h"
#include "check.h"
#include "file.h"
#include "make_package.h"
#include "package.h"
#include "paths.h"
#include "release.h"

static void test_versions(void)
{
    CHECK_EQ_INT(release_build("0.9.2"), 92);
    CHECK_EQ_INT(release_build("v0.9.2"), 92);
    CHECK_EQ_INT(release_build("v1.1"), 110);
    CHECK_EQ_INT(release_build("1.0.0"), 100);
    CHECK_EQ_INT(release_build("2"), 200);
    CHECK_EQ_INT(release_build("1.12"), 112);
    CHECK_EQ_INT(release_build("1.0-beta"), 100);
    CHECK_EQ_INT(release_build(""), 0);
    CHECK_EQ_INT(release_build("latest"), 0);
    CHECK_EQ_INT(release_build_of_package("01.10"), 110);
    CHECK_EQ_INT(release_build_of_package("00.92"), 92);
    CHECK_EQ_INT(release_build_of_package(""), 0);
    /* An app that is here in the version of its release is not behind. */
    CHECK_EQ_INT(release_build("v1.1"), release_build_of_package("01.10"));
}

static const char kAnswer[] =
    "{\"tag_name\":\"v1.2\",\"body\":\"## New\\r\\n\\r\\n- **Search** in [Arabic](https://x.y/z)\\n- `R3`\\n\","
    "\"assets\":["
    "{\"name\":\"Quran.apk\",\"size\":5,\"browser_download_url\":\"https://a/1\"},"
    "{\"name\":\"Quran.pkg\",\"size\":6619136,\"browser_download_url\":\"https://a/2\","
    "\"digest\":\"sha256:56e0d0579870f04c8cc69753875af6aca4cabd9b56b1fb308e39dc96aaca788b\"}]}";

static void test_releases(void)
{
    struct release r;
    CHECK_EQ_INT(release_read(&r, kAnswer, strlen(kAnswer)), 0);
    CHECK(strcmp(r.version, "1.2") == 0);
    CHECK_EQ_INT(r.build, 120);
    CHECK(strcmp(r.url, "https://a/2") == 0);
    CHECK_EQ_INT(r.size, 6619136);
    CHECK(r.has_sha && r.sha[0] == 0x56 && r.sha[31] == 0x8b);
    CHECK(strcmp(r.notes, "New\n\n- Search in Arabic\n- R3") == 0);
    static const char* const bad[] = {
        "", "{}", "[]", "{\"tag_name\":\"v1.2\"}", "{\"tag_name\":\"v1.2\",\"assets\":[]}",
        "{\"tag_name\":\"nightly\",\"assets\":[{\"name\":\"a.pkg\",\"size\":5,\"browser_download_url\":\"https://a/1\"}]}",
        "{\"tag_name\":\"v1\",\"assets\":[{\"name\":\"a.pkg\",\"size\":-5,\"browser_download_url\":\"https://a/1\"}]}",
        "{\"tag_name\":\"v1\",\"assets\":[{\"name\":\".pkg\",\"size\":5,\"browser_download_url\":\"https://a/1\"}]}",
        "{\"message\":\"API rate limit exceeded\"}"};
    for(size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
        CHECK(release_read(&r, bad[i], strlen(bad[i])) != 0 && !r.version[0] && !r.build);
}

static void test_packages(void)
{
    struct package p;
    mkdir(HALAL_ROOT, 0777);
    const char* path = HALAL_ROOT "/one.pkg";
    size_t len;
    uint8_t* made = make_package("QRAN00001", "01.10", 9000, 1, &len);
    CHECK_EQ_INT(file_replace(path, made, len, 0644), 0);
    CHECK_EQ_INT(package_read(&p, path), 0);
    CHECK(strcmp(p.title_id, "QRAN00001") == 0);
    CHECK(strcmp(p.content_id, "IV0000-QRAN00001_00-HALALSTATIONTEST") == 0);
    CHECK_EQ_INT(p.build, 110);
    CHECK_EQ_INT(p.size, len);
    /* Cut anywhere, damaged anywhere: refused or read, never a crash. */
    CHECK_EQ_INT(file_replace(path, made, len - 1, 0644), 0);
    CHECK_EQ_INT(package_read(&p, path), -1);
    unsigned seed = 7;
    for(int i = 0; i < 3000; i++)
    {
        uint8_t* hurt = malloc(len);
        memcpy(hurt, made, len);
        for(int k = 0; k < 4; k++)
            hurt[(size_t)rand_r(&seed) % 0x1400] = (uint8_t)rand_r(&seed);
        file_replace(path, hurt, i % 3 ? len : (size_t)rand_r(&seed) % len, 0644);
        package_read(&p, path);
        free(hurt);
    }
    CHECK_EQ_INT(package_read(&p, HALAL_ROOT "/none.pkg"), -1);
    free(made);
    unlink(path);
    CHECK(package_title_ok("QRAN00001") && !package_title_ok("QRAN0001") && !package_title_ok("../../etc") && !package_title_ok("qran00001"));
}

static const char kCatalog[] =
    "{\"format\":\"halal-station/1\",\"date\":\"2026-12-28T20:00:00Z\",\"apps\":["
    "{\"id\":\"quran\",\"title_id\":\"QRAN00001\",\"repo\":\"Mikadolebg/Quran-ps4\",\"name\":\"Quran\",\"color\":\"#d9a441\","
    "\"line\":{\"en\":\"Listen\",\"fr\":\"\\u00c9couter\"},\"features\":{\"en\":[\"one\",\"two\"],\"ar\":[\"\\u0648\"]},"
    "\"door\":\"door-1a.webp\",\"later\":\"/user/home/x/versions\","
    "\"screens\":[{\"image\":\"a.webp\",\"says\":{\"en\":\"A\"}},{\"image\":\"../a.webp\"},{\"says\":\"no image\"}],"
    "\"companions\":[{\"name\":\"C\",\"kind\":\"android\",\"url\":\"https://x/y\"},{\"name\":\"D\",\"kind\":\"web\",\"url\":\"http://x\"}],"
    "\"release\":{\"version\":\"1.1\",\"url\":\"https://a/b.pkg\",\"size\":12}},"
    "{\"id\":\"quran\",\"title_id\":\"QRAN00002\",\"repo\":\"a/b\",\"name\":\"Twice\"},"
    "{\"id\":\"../x\",\"title_id\":\"QRAN00002\",\"repo\":\"a/b\",\"name\":\"Out\"},"
    "{\"id\":\"y\",\"title_id\":\"QRAN2\",\"repo\":\"a/b\",\"name\":\"Bad title\"},"
    "{\"id\":\"z\",\"title_id\":\"QRAN00002\",\"repo\":\"a/b/../c\",\"name\":\"Bad repo\"},"
    "{\"id\":\"soon\",\"title_id\":\"SOON00001\",\"repo\":\"a/b\",\"name\":{\"en\":\"Soon\"},\"coming\":true,\"later\":\"/etc\"}]}";

static void test_catalogs(void)
{
    struct catalog c;
    CHECK_EQ_INT(catalog_read(&c, kCatalog, strlen(kCatalog), "fr"), 0);
    CHECK_EQ_INT(c.napps, 2);
    CHECK(strcmp(c.date, "2026-12-28T20:00:00Z") == 0);
    const struct catalog_app* a = catalog_find(&c, "quran");
    CHECK(a && strcmp(a->line, "\xc3\x89" "couter") == 0);
    CHECK(a && a->nfeatures == 2 && strcmp(a->features[1], "two") == 0);
    CHECK(a && a->nscreens == 1 && strcmp(a->screens[0].says, "A") == 0);
    CHECK(a && a->ncompanions == 1 && a->color == 0xffd9a441u && !a->coming);
    CHECK(a && a->known.build == 110 && a->known.size == 12 && !a->known.has_sha);
    CHECK(a && a->later && strcmp(a->later, "/user/home/x/versions") == 0);
    a = catalog_find(&c, "soon");
    CHECK(a && a->coming && !a->later && !a->known.build && !a->line[0]);
    CHECK(!catalog_find(&c, "z"));
    catalog_free(&c);
    CHECK_EQ_INT(catalog_read(&c, kCatalog, strlen(kCatalog), "ar"), 0);
    CHECK_EQ_INT(c.apps[0].nfeatures, 1);
    catalog_free(&c);
    CHECK_EQ_INT(catalog_read(&c, "{\"format\":\"halal-station/2\",\"apps\":[]}", 39, "en"), -1);
    /* Damaged anywhere, never a crash. */
    unsigned seed = 11;
    char hurt[sizeof(kCatalog)];
    for(int i = 0; i < 20000; i++)
    {
        memcpy(hurt, kCatalog, sizeof(hurt));
        for(int k = 0; k < 3; k++)
            hurt[(size_t)rand_r(&seed) % (sizeof(hurt) - 1)] = "{}[],:\"\\a0 "[rand_r(&seed) % 11];
        if(catalog_read(&c, hurt, sizeof(hurt) - 1, "fr") == 0)
            catalog_free(&c);
    }
}

/* The catalog of this repository. */
static void test_our_catalog(const char* path)
{
    static const char* const langs[] = {"en", "fr", "ar", "de", "nl", "es", "it", "pt", "pl", "tr", "ru", "zh-Hans", "zh-Hant", "ja", "ko"};
    size_t len;
    char* text = file_load(path, CATALOG_BYTES, &len);
    CHECK(text != NULL);
    for(size_t i = 0; text && i < sizeof(langs) / sizeof(langs[0]); i++)
    {
        struct catalog c;
        CHECK_EQ_INT(catalog_read(&c, text, len, langs[i]), 0);
        CHECK(c.napps >= 3);
        for(int k = 0; k < c.napps; k++)
        {
            const struct catalog_app* a = &c.apps[k];
            CHECK(a->line[0] && a->about[0] && a->icon && a->nfeatures >= 4 && a->nscreens >= 4);
            CHECK(a->coming || a->known.build > 0);
            for(int s = 0; s < a->nscreens; s++)
                CHECK(a->screens[s].says[0]);
        }
        catalog_free(&c);
    }
    free(text);
}

int main(int argc, char** argv)
{
    test_versions();
    test_releases();
    test_packages();
    test_catalogs();
    if(argc > 1)
    {
        char path[512];
        snprintf(path, sizeof(path), "%s/catalog/catalog.json", argv[1]);
        test_our_catalog(path);
    }
    return check_report("test_store");
}
