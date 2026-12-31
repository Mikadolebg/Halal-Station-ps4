#include "faces.h"

#include <stdio.h>
#include <sys/stat.h>

#include "file.h"
#include "font.h"
#include "trace.h"

static const struct
{
    int slot;
    const char* name;
} kOwn[] = {{FONT_DAY, "day.ttf"},     {FONT_SERIF, "serif.ttf"},   {FONT_ITALIC, "italic.ttf"},
            {FONT_TEXT, "text.ttf"},   {FONT_POSTER, "poster.ttf"}, {FONT_AIR, "air.ttf"}};

int faces_load(const struct archive* art, const char* folder)
{
    int missing = 0;
    size_t len = 0;
    mkdir(folder, 0777);
    for(size_t i = 0; i < sizeof(kOwn) / sizeof(kOwn[0]); i++)
    {
        char path[256];
        struct stat st;
        const void* data = archive_find(art, kOwn[i].name, &len);
        /* Its length in its name: another version of it is another file. */
        snprintf(path, sizeof(path), "%s/%u-%s", folder, (unsigned)len, kOwn[i].name);
        int there = data && ((stat(path, &st) == 0 && (size_t)st.st_size == len) || file_replace(path, data, len, 0666) == 0);
        int rc = there ? font_add(kOwn[i].slot, path) : -1;
        if(rc != 0)
        {
            trace("letters %s: 0x%x", kOwn[i].name, (unsigned)rc);
            missing++;
        }
    }
    const void* pixels = archive_find(art, "pixel.font", &len);
    font_pixels(pixels, len);
    return missing;
}
