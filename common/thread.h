#ifndef HALAL_THREAD_H
#define HALAL_THREAD_H

#include <pthread.h>
#include <stddef.h>
#ifdef HALAL_PS4
#include <orbis/libkernel.h>
#endif

/* Which thread goes first when there are more of them than cores: the
   lowest number. Those of an app run at 700 unless told. */
enum thread_rank
{
    RANK_HANDS = 480,  /* reads the controllers */
    RANK_SOUND = 500,
    RANK_DECODE = 520,
    RANK_PAGES = 740   /* what is drawn ahead leaves the cores to the screen */
};

/* For the thread that calls. On a computer, all are equal. */
static inline void thread_rank(enum thread_rank rank)
{
#ifdef HALAL_PS4
    scePthreadSetprio(scePthreadSelf(), (int)rank);
#else
    (void)rank;
#endif
}

/* A thread with that much stack: the console gives little unless told. 0,
   or an error. */
static inline int thread_start(pthread_t* t, size_t stack, void* (*run)(void*), void* arg)
{
    pthread_attr_t attr;
    int rc = pthread_attr_init(&attr);
    if(rc != 0)
        return rc;
    pthread_attr_setstacksize(&attr, stack);
    rc = pthread_create(t, &attr, run, arg);
    pthread_attr_destroy(&attr);
    return rc;
}

#endif
