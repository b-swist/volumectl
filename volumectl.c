#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "pulseaudio.h"

enum action_type {
	ACTION_GET,
	ACTION_SET,
	ACTION_UP,
	ACTION_DOWN,
	ACTION_MUTE,
	ACTION_UNMUTE,
	ACTION_TOGGLE,
	ACTION_HELP
};

struct command {
	const char *name;
	const char *help_msg;
	enum action_type action;
	bool needs_arg;
	const char *arg_placeholder;
};

static const struct command commands[] = {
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
	size_t max_width = 0;
	for (size_t i = 0; i < LENGTH(commands); i++) {
		const struct command *cmd = &commands[i];
		size_t width = 0;
		if (cmd->needs_arg) {
			width = strlen(cmd->name) + strlen(cmd->arg_placeholder) + 3;
		} else {
			width = strlen(cmd->name);
		}

		if (width > max_width) {
			max_width = width;
		}
	}

	printf("Usage:\n"
	       "  " PROG_NAME " command [argument]\n\n"
	       "Commands:\n");

	for (size_t i = 0; i < LENGTH(commands); i++) {
		const struct command *cmd = &commands[i];
		if (cmd->needs_arg) {
			char label[max_width + 1];
			snprintf(label, sizeof(label), "%s <%s>", cmd->name, cmd->arg_placeholder);
			printf("  %-*s  %s\n", (int)max_width, label, cmd->help_msg);
		} else {
			printf("  %-*s  %s\n", (int)max_width, cmd->name, cmd->help_msg);
		}
	}
	printf("\n");
}

int parse_volume(const char *s, double *out)
{
	bool is_percent = false;
	char *end;
	double conv = strtod(s, &end);

	if (end == s) {
		return -1;
	}

	if (*end == '%') {
		is_percent = true;
		end++;
	}

	while (isspace((unsigned char)*end)) {
		end++;
	}

	if (*end != '\0') {
		return -1;
	}

	*out = is_percent ? conv / 100.0 : conv;

	return 0;
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		ERR("%s: no command provided\n", argv[0]);
		return EXIT_FAILURE;
	}

	const struct command *cmd = NULL;

	for (size_t i = 0; i < LENGTH(commands); i++) {
		if (strcmp(argv[1], commands[i].name) == 0) {
			cmd = &commands[i];
			break;
		}
	}

	if (cmd == NULL) {
		ERR("unknown command provided: %s\n", argv[1]);
		return EXIT_FAILURE;
	}

	if (cmd->action == ACTION_HELP) {
		print_help();
		return EXIT_SUCCESS;
	}

	int required_args = 2 + (int)cmd->needs_arg;

	if (argc > required_args) {
		ERR("too many arguments provided\n");
		return EXIT_FAILURE;
	}

	if (argc < required_args) {
		ERR("missing argument\n");
		return EXIT_FAILURE;
	}

	double vol = 0.0;
	if (cmd->needs_arg) {
		if (parse_volume(argv[2], &vol) < 0) {
			ERR("invalid argument: %s\n", argv[2]);
			return EXIT_FAILURE;
		}

		if (vol < 0 || vol > 1 || isnan(vol)) {
			ERR("argument must be within the range of 0 to 1 (0%% to 100%%): %s\n", argv[2]);
			return EXIT_FAILURE;
		}
	}

	const struct audio_backend *backend = &pulseaudio_backend;
	switch (cmd->action) {
	case ACTION_GET:
		backend->get_volume();
		break;
	case ACTION_SET:
		backend->set_volume(vol);
		break;
	case ACTION_UP:
		backend->up_volume(vol);
		break;
	case ACTION_DOWN:
		backend->down_volume(vol);
		break;
	case ACTION_MUTE:
		backend->mute();
		break;
	case ACTION_UNMUTE:
		backend->unmute();
		break;
	case ACTION_TOGGLE:
		backend->toggle();
		break;
	case ACTION_HELP:
		print_help();
	}

	return EXIT_SUCCESS;
}
