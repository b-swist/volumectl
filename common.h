#ifndef VOLUMECTL_COMMON_H
#define VOLUMECTL_COMMON_H

#include <stdio.h> // IWYU pragma: keep

#define PROG_NAME "volumectl"
#define ERR(...) fprintf(stderr, PROG_NAME ": " __VA_ARGS__)
#define LENGTH(A) (sizeof(A) / sizeof(A[0]))

typedef enum {
	ACTION_NONE,
	ACTION_GET,
	ACTION_SET,
	ACTION_UP,
	ACTION_DOWN,
	ACTION_MUTE,
	ACTION_UNMUTE,
	ACTION_TOGGLE,
	ACTION_HELP
} action_type;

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
