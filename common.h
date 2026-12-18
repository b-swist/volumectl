#ifndef VOLUMECTL_COMMON_H
#define VOLUMECTL_COMMON_H

#include <stdio.h> // IWYU pragma: keep

#define PROG_NAME "volumectl"
#define ERR(...) fprintf(stderr, PROG_NAME ": " __VA_ARGS__)
#define LENGTH(A) (sizeof(A) / sizeof(A[0]))
#define UNUSED(x) ((void)x)

struct audio_backend {
	int (*get_volume)(void);
	int (*set_volume)(double percent);
	int (*up_volume)(double percent);
	int (*down_volume)(double percent);
	int (*mute)(void);
	int (*unmute)(void);
	int (*toggle)(void);
};

#endif // VOLUMECTL_COMMON_H
