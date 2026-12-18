#include "pulseaudio.h"
#include <pulse/mainloop.h>
#include <pulse/pulseaudio.h>
#include <stddef.h>
#include <stdlib.h>

#include "common.h"

#define PA_ERR(...) ERR("pulseaudio: " __VA_ARGS__)

struct app_data {
	struct pa_mainloop *loop;
	struct pa_context *ctx;

	pa_sink_info_cb_t callback;
	double argument;
};

static void get_volume_cb(pa_context *ctx, const pa_sink_info *info, int is_last, void *data)
{
	UNUSED(ctx);
	struct app_data *app = data;

	if (is_last < 0) {
		PA_ERR("failed to get sink info\n");
		pa_mainloop_quit(app->loop, 1);
		return;
	}

	if (is_last > 0) {
		pa_mainloop_quit(app->loop, 0);
		return;
	}

	double vol = (double)pa_cvolume_max(&info->volume) / PA_VOLUME_NORM;
	double percent = vol * 100.0;

	if (info->mute) {
		printf("volume: %.1f%% (muted)\n", percent);
	} else {
		printf("volume: %.1f%%\n", percent);
	}
}

static void context_success_cb(pa_context *ctx, int success, void *data)
{
	UNUSED(ctx);

	struct app_data *app = data;

	if (!success) {
		PA_ERR("failed to change sink state\n");
		pa_mainloop_quit(app->loop, 1);
		return;
	}

	pa_mainloop_quit(app->loop, 0);
}

static void set_sink_volume(pa_context *ctx, const char *name, pa_cvolume *cvolume, struct app_data *app)
{
	pa_operation *op = pa_context_set_sink_volume_by_name(ctx, name, cvolume, context_success_cb, app);

	if (op == NULL) {
		PA_ERR("failed to change sink state\n");
		pa_mainloop_quit(app->loop, 1);
		return;
	}

	pa_operation_unref(op);
}

static void set_volume_cb(pa_context *ctx, const pa_sink_info *info, int is_last, void *data)
{
	struct app_data *app = data;

	if (is_last < 0) {
		PA_ERR("failed to get sink info\n");
		pa_mainloop_quit(app->loop, 1);
		return;
	}

	if (is_last > 0) {
		return;
	}

	pa_volume_t vol = (pa_volume_t)(app->argument * PA_VOLUME_NORM);
	pa_cvolume cv = info->volume;
	pa_cvolume_scale(&cv, vol);

	set_sink_volume(ctx, info->name, &cv, app);
}

static void up_volume_cb(pa_context *ctx, const pa_sink_info *info, int is_last, void *data)
{
	struct app_data *app = data;

	if (is_last < 0) {
		PA_ERR("failed to get sink info\n");
		pa_mainloop_quit(app->loop, 1);
		return;
	}

	if (is_last > 0) {
		return;
	}

	pa_volume_t delta = (pa_volume_t)(app->argument * PA_VOLUME_NORM + 0.5);
	pa_cvolume cv = info->volume;
	pa_cvolume_inc_clamp(&cv, delta, PA_VOLUME_NORM);

	set_sink_volume(ctx, info->name, &cv, app);
}

static void down_volume_cb(pa_context *ctx, const pa_sink_info *info, int is_last, void *data)
{
	struct app_data *app = data;

	if (is_last < 0) {
		PA_ERR("failed to get sink info\n");
		pa_mainloop_quit(app->loop, 1);
		return;
	}

	if (is_last > 0) {
		return;
	}

	pa_volume_t delta = (pa_volume_t)(app->argument * PA_VOLUME_NORM + 0.5);
	pa_cvolume cv = info->volume;
	pa_cvolume_dec(&cv, delta);

	set_sink_volume(ctx, info->name, &cv, app);
}

static void set_sink_mute(pa_context *ctx, const char *name, int should_mute, struct app_data *app)
{
	pa_operation *op = pa_context_set_sink_mute_by_name(ctx, name, should_mute, context_success_cb, app);

	if (op == NULL) {
		PA_ERR("failed to change sink state\n");
		pa_mainloop_quit(app->loop, 1);
		return;
	}

	pa_operation_unref(op);
}

static void mute_cb(pa_context *ctx, const pa_sink_info *info, int is_last, void *data)
{
	struct app_data *app = data;

	if (is_last < 0) {
		PA_ERR("failed to get sink info\n");
		pa_mainloop_quit(app->loop, 1);
		return;
	}

	if (is_last > 0) {
		return;
	}

	set_sink_mute(ctx, info->name, 1, app);
}

static void unmute_cb(pa_context *ctx, const pa_sink_info *info, int is_last, void *data)
{
	struct app_data *app = data;

	if (is_last < 0) {
		PA_ERR("failed to get sink info\n");
		pa_mainloop_quit(app->loop, 1);
		return;
	}

	if (is_last > 0) {
		return;
	}

	set_sink_mute(ctx, info->name, 0, app);
}

static void toggle_cb(pa_context *ctx, const pa_sink_info *info, int is_last, void *data)
{
	struct app_data *app = data;

	if (is_last < 0) {
		PA_ERR("failed to get sink info\n");
		pa_mainloop_quit(app->loop, 1);
		return;
	}

	if (is_last > 0) {
		return;
	}

	set_sink_mute(ctx, info->name, !info->mute, app);
}

static void server_info_cb(pa_context *ctx, const pa_server_info *info, void *data)
{
	struct app_data *app = data;

	if (info == NULL) {
		PA_ERR("failed to get server info\n");
		pa_mainloop_quit(app->loop, 1);
		return;
	}

	if (info->default_sink_name == NULL) {
		PA_ERR("failed to get default sink name\n");
		pa_mainloop_quit(app->loop, 1);
		return;
	}

	pa_operation *op = pa_context_get_sink_info_by_name(ctx, info->default_sink_name, app->callback, app);

	if (op == NULL) {
		PA_ERR("failed to request sink info\n");
		pa_mainloop_quit(app->loop, 1);
		return;
	}

	pa_operation_unref(op);
}

static void context_state_cb(pa_context *ctx, void *data)
{
	struct app_data *app = data;

	switch (pa_context_get_state(ctx)) {
	case PA_CONTEXT_READY: {
		pa_operation *op = pa_context_get_server_info(ctx, server_info_cb, data);

		if (op == NULL) {
			PA_ERR("failed to request server info\n");
			pa_mainloop_quit(app->loop, 1);
			break;
		}
		pa_operation_unref(op);
		break;
	}

	case PA_CONTEXT_FAILED:
		PA_ERR("failed to connect to the server\n");
		pa_mainloop_quit(app->loop, 1);
		break;

	case PA_CONTEXT_TERMINATED:
		pa_mainloop_quit(app->loop, 0);
		break;

	default:
		break;
	}
}

static struct app_data *app_init(void)
{
	struct app_data *app = calloc(1, sizeof(*app));
	if (app == NULL) {
		return NULL;
	}

	app->loop = pa_mainloop_new();
	app->ctx = pa_context_new(pa_mainloop_get_api(app->loop), PROG_NAME);

	pa_context_set_state_callback(app->ctx, context_state_cb, app);
	pa_context_connect(app->ctx, NULL, PA_CONTEXT_NOAUTOSPAWN, NULL);

	return app;
}

static void app_destroy(struct app_data *app)
{
	pa_context_disconnect(app->ctx);
	pa_context_unref(app->ctx);

	pa_mainloop_free(app->loop);

	free(app);
}

static int app_run(struct app_data *app)
{
	int ret = 0;
	pa_mainloop_run(app->loop, &ret);
	return ret;
}

static int get_volume(void)
{
	struct app_data *app = app_init();
	app->callback = get_volume_cb;

	int ret = app_run(app);

	app_destroy(app);
	return ret;
}

static int set_volume(double percent)
{
	struct app_data *app = app_init();
	app->argument = percent;
	app->callback = set_volume_cb;

	int ret = app_run(app);

	app_destroy(app);
	return ret;
}

static int up_volume(double percent)
{
	struct app_data *app = app_init();
	app->argument = percent;
	app->callback = up_volume_cb;

	int ret = app_run(app);

	app_destroy(app);
	return ret;
}

static int down_volume(double percent)
{
	struct app_data *app = app_init();
	app->argument = percent;
	app->callback = down_volume_cb;

	int ret = app_run(app);

	app_destroy(app);
	return ret;
}

static int mute(void)
{
	struct app_data *app = app_init();
	app->callback = mute_cb;

	int ret = app_run(app);

	app_destroy(app);
	return ret;
}

static int unmute(void)
{
	struct app_data *app = app_init();
	app->callback = unmute_cb;

	int ret = app_run(app);

	app_destroy(app);
	return ret;
}

static int toggle(void)
{
	struct app_data *app = app_init();
	app->callback = toggle_cb;

	int ret = app_run(app);

	app_destroy(app);
	return ret;
}

const struct audio_backend pulseaudio_backend = {
    .get_volume = get_volume,
    .set_volume = set_volume,
    .up_volume = up_volume,
    .down_volume = down_volume,
    .mute = mute,
    .unmute = unmute,
    .toggle = toggle,
};
