#include <ctype.h>
#include <stdbool.h>
#include <stdlib.h>

#include "common.h"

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
		while (isspace((unsigned char)*end)) {
			end++;
		}
	}

	if (*end != '\0') {
		return -1;
	}

	*out = is_percent ? conv / 100.0 : conv;

	return 0;
}
