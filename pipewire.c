#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <pipewire/extensions/metadata.h>
#include <pipewire/pipewire.h>

#include <spa/param/props.h>
#include <spa/pod/iter.h>
#include <spa/pod/parser.h>
#include <spa/utils/json.h>

#include "common.h"
#include "pipewire.h"

#define DEFAULT_AUDIO_SINK "default.audio.sink"
#define AUDIO_SINK_CLASS "Audio/Sink"
#define GLOBAL_SUBJECT UINT32_C(0)

#define PW_ERR(...) ERR("pipewire: " __VA_ARGS__)

struct sink_entry {
	struct spa_list link;
	uint32_t id;
	char *name;
};

struct app_data {
	struct pw_main_loop *loop;
	struct pw_context *ctx;

	struct pw_core *core;
	struct spa_hook core_listener;
	int pending;

	struct pw_registry *registry;
	struct spa_hook registry_listener;

	struct pw_metadata *metadata;
	struct spa_hook metadata_listener;

	struct pw_node *default_sink;
	struct spa_list sinks;
	struct spa_hook sink_listener;
	char *default_sink_name;

	action_type action;
};

static int on_metadata_property(void *data, uint32_t subject, const char *key, const char *type, const char *value)
{
	if (subject != GLOBAL_SUBJECT) {
		return 0;
	}

	if (strcmp(key, DEFAULT_AUDIO_SINK) != 0) {
		return 0;
	}

	struct app_data *app = data;
	char name[256];

	if (spa_json_str_object_find(value, strlen(value), "name", name, sizeof(name)) < 0) {
		PW_ERR("could not decode sink name\n");
		return 0;
	}

	app->default_sink_name = strdup(name);

	return 0;
}

static const struct pw_metadata_events metadata_events = {
    .version = PW_VERSION_METADATA_EVENTS,
    .property = on_metadata_property,
};

static int read_mute(const struct spa_pod *props, bool *muted)
{
	const struct spa_pod_prop *mute_prop = spa_pod_find_prop(props, NULL, SPA_PROP_mute);
	if (mute_prop == NULL) {
		return -1;
	}

	if (spa_pod_get_bool(&mute_prop->value, muted) < 0) {
		return -1;
	};

	return 0;
}

static int read_cvolume(const struct spa_pod *props, float **cvolume, uint32_t *channels)
{
	struct spa_pod *cvol_pod = NULL;

	if (spa_pod_parse_object(props, SPA_TYPE_OBJECT_Props, NULL, SPA_PROP_channelVolumes, SPA_POD_OPT_Pod(&cvol_pod)) <
	    0) {
		return -1;
	}

	if (!spa_pod_is_array(cvol_pod) || SPA_POD_ARRAY_VALUE_TYPE(cvol_pod) != SPA_TYPE_Float) {
		return -1;
	}

	*cvolume = spa_pod_get_array(cvol_pod, channels);
	if (*cvolume == NULL || *channels == 0) {
		return -1;
	}

	return 0;
}

static float linear_to_percent(float linear)
{
	return cbrtf(linear) * 100.0f;
}

static void on_get_volume(void *data, int seq, uint32_t id, uint32_t index, uint32_t next, const struct spa_pod *props)
{
	struct app_data *app = data;

	float *cvol = NULL;
	uint32_t n;
	if (read_cvolume(props, &cvol, &n) < 0) {
		pw_main_loop_quit(app->loop);
		return;
	}

	float max = 0.0f;
	for (uint32_t i = 0; i < n; i++) {
		if (cvol[i] > max) {
			max = cvol[i];
		}
	}

	const float percent = linear_to_percent(max);

	bool muted;
	if (read_mute(props, &muted) < 0) {
		pw_main_loop_quit(app->loop);
		return;
	}

	printf("volume: %.1f%%%s\n", percent, muted ? " (muted)" : "");

	pw_main_loop_quit(app->loop);
}

static const struct pw_node_events sink_events = {
    .version = PW_VERSION_NODE_EVENTS,
    .param = on_get_volume,
};

static void on_registry_global(void *data, uint32_t id, uint32_t permissions, const char *type, uint32_t version,
                               const struct spa_dict *props)
{
	struct app_data *app = data;

	if (strcmp(type, PW_TYPE_INTERFACE_Metadata) == 0) {
		const char *name = spa_dict_lookup(props, PW_KEY_METADATA_NAME);
		if (name == NULL || strcmp(name, "default") != 0) {
			return;
		}

		app->metadata = pw_registry_bind(app->registry, id, type, PW_VERSION_METADATA, 0);
		pw_metadata_add_listener(app->metadata, &app->metadata_listener, &metadata_events, app);
		app->pending = pw_core_sync(app->core, PW_ID_CORE, 0);

	} else if (strcmp(type, PW_TYPE_INTERFACE_Node) == 0) {
		const char *name = spa_dict_lookup(props, PW_KEY_NODE_NAME);
		const char *class = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS);

		if (name == NULL || class == NULL) {
			return;
		}

		if (strcmp(class, AUDIO_SINK_CLASS) != 0) {
			return;
		}

		struct sink_entry *e = calloc(1, sizeof(*e));
		if (e == NULL) {
			return;
		}

		e->id = id;
		e->name = strdup(name);

		spa_list_append(&app->sinks, &e->link);
	}
}

static const struct pw_registry_events registry_events = {
    .version = PW_VERSION_REGISTRY_EVENTS,
    .global = on_registry_global,
};

static void on_core_done(void *data, uint32_t id, int seq)
{
	struct app_data *app = data;

	if (app->pending != seq) {
		return;
	}

	if (app->default_sink_name == NULL) {
		PW_ERR("no default sink found\n");
		pw_main_loop_quit(app->loop);
		return;
	}

	struct sink_entry *s;
	spa_list_for_each(s, &app->sinks, link)
	{
		if (strcmp(s->name, app->default_sink_name) != 0) {
			continue;
		}

		app->default_sink = pw_registry_bind(app->registry, s->id, PW_TYPE_INTERFACE_Node, PW_VERSION_NODE, 0);
		pw_node_add_listener(app->default_sink, &app->sink_listener, &sink_events, app);
		pw_node_enum_params(app->default_sink, 0, SPA_PARAM_Props, 0, 1, NULL);
		return;
	}

	PW_ERR("default sink not found\n");
	pw_main_loop_quit(app->loop);
}

const struct pw_core_events core_events = {
    .version = PW_VERSION_REGISTRY_EVENTS,
    .done = on_core_done,
};

static struct app_data *app_init(void)
{
	pw_init(NULL, NULL);

	struct app_data *app = calloc(1, sizeof(*app));
	if (app == NULL) {
		return NULL;
	}

	spa_list_init(&app->sinks);

	app->loop = pw_main_loop_new(NULL);
	app->ctx = pw_context_new(pw_main_loop_get_loop(app->loop), NULL, 0);
	app->core = pw_context_connect(app->ctx, NULL, 0);

	if (app->core == NULL) {
		PW_ERR("failed to connect to the server\n");
		return NULL;
	}

	app->registry = pw_core_get_registry(app->core, PW_VERSION_REGISTRY, 0);

	pw_registry_add_listener(app->registry, &app->registry_listener, &registry_events, app);
	pw_core_add_listener(app->core, &app->core_listener, &core_events, app);

	return app;
}

static void app_destroy(struct app_data *app)
{
	spa_hook_remove(&app->metadata_listener);
	spa_hook_remove(&app->sink_listener);
	spa_hook_remove(&app->registry_listener);
	spa_hook_remove(&app->core_listener);

	pw_proxy_destroy((struct pw_proxy *)app->metadata);
	pw_proxy_destroy((struct pw_proxy *)app->registry);

	pw_core_disconnect(app->core);
	pw_context_destroy(app->ctx);
	pw_main_loop_destroy(app->loop);

	free(app->default_sink_name);
	free(app);

	pw_deinit();
}

int get_volume(void)
{
	struct app_data *app = app_init();
	if (app == NULL) {
		return 1;
	}

	pw_main_loop_run(app->loop);

	app_destroy(app);
	return 0;
}

const struct audio_backend pipewire_backend = {
    .get_volume = get_volume,
};
