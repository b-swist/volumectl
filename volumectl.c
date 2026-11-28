#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "pulseaudio.h"

#define PAD "%*s"
#define PAD_AMOUNT(n) (n), ""

typedef struct {
	const char *name;
	const char *help_msg;
	action_t action;
	bool needs_arg;
	const char *arg_placeholder;
} command_t;

static const command_t commands[] = {
    {"get",    "Get current volume", ACTION_GET,    false, NULL },
    {"set",    "Set new volume",     ACTION_SET,    true,  "vol"},
    {"up",     "Increase volume",    ACTION_UP,     true,  "vol"},
    {"down",   "Decrease volume",    ACTION_DOWN,   true,  "vol"},
    {"mute",   "Mute sink",          ACTION_MUTE,   false, NULL },
    {"unmute", "Unmute sink",        ACTION_UNMUTE, false, NULL },
    {"toggle", "Toggle sink mute",   ACTION_TOGGLE, false, NULL },
    {"help",   "Print this help",    ACTION_HELP,   false, NULL }
};

void print_help(void)
{
	printf("Usage:\n");
	printf("  volumectl command [argument]\n\n");

	printf("Commands:\n");
	for (size_t i = 0; i < LENGTH(commands); i++) {
		const command_t cmd = commands[i];
		unsigned spaces = 16 - strlen(cmd.name);
		if (cmd.needs_arg) {
			spaces -= 3 + strlen(cmd.arg_placeholder);
			printf("  %s [%s]" PAD "%s\n", cmd.name, cmd.arg_placeholder, PAD_AMOUNT(spaces), cmd.help_msg);
		} else {
			printf("  %s" PAD "%s\n", cmd.name, PAD_AMOUNT(spaces), cmd.help_msg);
		}
	}
	printf("\n");
}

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

	if (cmd->action == ACTION_HELP) {
		print_help();
		return EXIT_SUCCESS;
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
