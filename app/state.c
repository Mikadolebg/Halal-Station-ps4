#include "state.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "file.h"
#include "trace.h"

#define STATE_BYTES 4096

void state_load(struct state* s, const char* path)
{
    *s = (struct state){.path = path, .lang = -1};
    char *text = path ? file_load(path, STATE_BYTES, NULL) : NULL, name[32], value[32];
    int used = 0;
    for(const char* p = text; p && sscanf(p, "%31s %31s %n", name, value, &used) == 2; p += used)
    {
        if(!strcmp(name, "lang"))
            s->lang = atoi(value);
        else if(!strcmp(name, "theme"))
            snprintf(s->theme, sizeof(s->theme), "%.23s", value);
        else if(!strcmp(name, "calm"))
            s->calm = atoi(value) != 0;
        else if(!strcmp(name, "quiet_station"))
            s->quiet_station = atoi(value) != 0;
        else if(!strcmp(name, "quiet_apps"))
            s->quiet_apps = atoi(value) != 0;
        else if(!strcmp(name, "known"))
            s->known = atoi(value) != 0;
    }
    free(text);
}

int state_save(const struct state* s)
{
    char text[STATE_BYTES];
    if(!s->path)
        return 0;
    int n = snprintf(text, sizeof(text), "lang %d\ntheme %s\ncalm %d\nquiet_station %d\nquiet_apps %d\nknown 1\n", s->lang, s->theme[0] ? s->theme : "day", s->calm,
                     s->quiet_station, s->quiet_apps);
    int rc = file_replace(s->path, text, (size_t)n, 0644);
    if(rc != 0)
        trace("the settings are not kept");
    return rc;
}
