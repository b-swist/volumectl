#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "pulseaudio.h"

typedef struct {
	const char *name;
	action_t action;
	bool needs_arg;
} command_t;

static const command_t commands[] = {
    {"get",         ACTION_GET,         false},
    {"set",         ACTION_SET,         true },
    {"up",          ACTION_UP,          true },
    {"down",        ACTION_DOWN,        true },
    {"mute",        ACTION_MUTE,        false},
    {"unmute",      ACTION_UNMUTE,      false},
    {"mute-toggle", ACTION_MUTE_TOGGLE, false},
};

int main(int argc, char **argv)
{
	if (argc < 2) {
		eprintf("%s: no command provided\n", argv[0]);
		return EXIT_FAILURE;
	}

	const command_t *cmd = NULL;

	for (size_t i = 0; i < LENGTH(commands); i++) {
		if (strcmp(argv[1], commands[i].name) == 0) {
			cmd = &commands[i];
			break;
		}
	}

	if (cmd == NULL) {
		eprintf("%s: unknown command provided: %s\n", argv[0], argv[1]);
		return EXIT_FAILURE;
	}

	int required_args = 2 + (int)cmd->needs_arg;

	if (argc > required_args) {
		eprintf("%s: too many arguments provided\n", argv[0]);
		return EXIT_FAILURE;
	}

	if (argc < required_args) {
		eprintf("%s: missing argument\n", argv[0]);
		return EXIT_FAILURE;
	}

	if (!cmd->needs_arg) {
		pulseaudio_handle_action(cmd->action, NULL);
		return EXIT_SUCCESS;
	}

	double vol = 0.0;
	if (!parse_percent(argv[2], &vol)) {
		eprintf("%s: invalid argument: %s\n", argv[0], argv[2]);
		return EXIT_FAILURE;
	}

	if (vol < 0 || vol > 1 || isnan(vol)) {
		eprintf("%s: argument must be within the range of 0 to 100: %s\n", argv[0], argv[2]);
		return EXIT_FAILURE;
	}

	pulseaudio_handle_action(cmd->action, &vol);

	return EXIT_SUCCESS;
}
