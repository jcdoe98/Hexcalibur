#ifndef SOA_DARWIN_TIME_H
#define SOA_DARWIN_TIME_H
typedef long time_t;
typedef unsigned long clock_t;
time_t time(time_t *);
clock_t clock(void);
#endif
