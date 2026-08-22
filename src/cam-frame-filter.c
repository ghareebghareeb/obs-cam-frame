/*
Camera Frame
Copyright (C) 2026 Ghareeb

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#include "cam-frame-filter.h"

#include <graphics/vec2.h>
#include <graphics/vec4.h>
#include <math.h>
#include <plugin-support.h>
#include <stdint.h>
#include <util/bmem.h>

#define S_SHAPE_TYPE "shape_type"
#define S_RADIUS_TL "radius_tl"
#define S_RADIUS_TR "radius_tr"
#define S_RADIUS_BR "radius_br"
#define S_RADIUS_BL "radius_bl"
#define S_RADIUS_LINK "radius_link"
#define S_SUPER_N "super_n"
#define S_SHAPE_W "shape_w"
#define S_SHAPE_H "shape_h"
#define S_SHAPE_SIZE "shape_size"

#define S_BORDER_ENABLED "border_enabled"
#define S_BORDER_WIDTH "border_width"
#define S_BORDER_COLOR "border_color"

#define S_SHADOW_ENABLED "shadow_enabled"
#define S_SHADOW_OFFSET_X "shadow_offset_x"
#define S_SHADOW_OFFSET_Y "shadow_offset_y"
#define S_SHADOW_BLUR "shadow_blur"
#define S_SHADOW_SPREAD "shadow_spread"
#define S_SHADOW_COLOR "shadow_color"

#define S_ZOOM "zoom"
#define S_PAN_X "pan_x"
#define S_PAN_Y "pan_y"

enum cam_frame_shape {
	SHAPE_ROUNDED_RECT = 0,
	SHAPE_SUPERELLIPSE = 1,
	SHAPE_CIRCLE = 2,
	SHAPE_ROUNDED_SQUARE = 3,
};

struct cam_frame {
	obs_source_t *context;
	gs_texrender_t *texrender;
	gs_effect_t *effect;

	gs_eparam_t *image_param;
	gs_eparam_t *output_size_param;
	gs_eparam_t *source_size_param;
	gs_eparam_t *padding_param;
	gs_eparam_t *shape_type_param;
	gs_eparam_t *radii_param;
	gs_eparam_t *super_n_param;
	gs_eparam_t *shape_scale_param;
	gs_eparam_t *shape_size_param;
	gs_eparam_t *border_enabled_param;
	gs_eparam_t *border_width_param;
	gs_eparam_t *border_color_param;
	gs_eparam_t *shadow_enabled_param;
	gs_eparam_t *shadow_offset_param;
	gs_eparam_t *shadow_blur_param;
	gs_eparam_t *shadow_spread_param;
	gs_eparam_t *shadow_color_param;
	gs_eparam_t *zoom_param;
	gs_eparam_t *pan_param;

	int shape_type;
	float radius_tl;
	float radius_tr;
	float radius_br;
	float radius_bl;
	float super_n;
	float shape_w;
	float shape_h;
	float shape_size;

	bool border_enabled;
	float border_width;
	uint32_t border_color;

	bool shadow_enabled;
	float shadow_offset_x;
	float shadow_offset_y;
	float shadow_blur;
	float shadow_spread;
	uint32_t shadow_color;

	float zoom;
	float pan_x;
	float pan_y;

	uint32_t padding;
	bool render_logged;
};

static float clamp_float(float value, float minimum, float maximum)
{
	return fminf(fmaxf(value, minimum), maximum);
}

static uint32_t padded_size(uint32_t base, uint32_t padding)
{
	if (base == 0 || padding > (UINT32_MAX - base) / 2)
		return 0;

	return base + padding * 2;
}

static uint32_t calc_padding(const struct cam_frame *filter)
{
	float padding = 0.0f;

	if (filter->shadow_enabled) {
		const float reach = filter->shadow_blur + fmaxf(filter->shadow_spread, 0.0f);
		padding = fmaxf(reach + fabsf(filter->shadow_offset_x), reach + fabsf(filter->shadow_offset_y));
	}

	if (filter->border_enabled)
		padding = fmaxf(padding, filter->border_width);

	return (uint32_t)ceilf(padding) + 2;
}

static bool cache_effect_params(struct cam_frame *filter)
{
	filter->image_param = gs_effect_get_param_by_name(filter->effect, "image");
	filter->output_size_param = gs_effect_get_param_by_name(filter->effect, "output_size");
	filter->source_size_param = gs_effect_get_param_by_name(filter->effect, "source_size");
	filter->padding_param = gs_effect_get_param_by_name(filter->effect, "padding");
	filter->shape_type_param = gs_effect_get_param_by_name(filter->effect, "shape_type");
	filter->radii_param = gs_effect_get_param_by_name(filter->effect, "radii");
	filter->super_n_param = gs_effect_get_param_by_name(filter->effect, "super_n");
	filter->shape_scale_param = gs_effect_get_param_by_name(filter->effect, "shape_scale");
	filter->shape_size_param = gs_effect_get_param_by_name(filter->effect, "shape_size");
	filter->border_enabled_param = gs_effect_get_param_by_name(filter->effect, "border_enabled");
	filter->border_width_param = gs_effect_get_param_by_name(filter->effect, "border_width");
	filter->border_color_param = gs_effect_get_param_by_name(filter->effect, "border_color");
	filter->shadow_enabled_param = gs_effect_get_param_by_name(filter->effect, "shadow_enabled");
	filter->shadow_offset_param = gs_effect_get_param_by_name(filter->effect, "shadow_offset");
	filter->shadow_blur_param = gs_effect_get_param_by_name(filter->effect, "shadow_blur");
	filter->shadow_spread_param = gs_effect_get_param_by_name(filter->effect, "shadow_spread");
	filter->shadow_color_param = gs_effect_get_param_by_name(filter->effect, "shadow_color");
	filter->zoom_param = gs_effect_get_param_by_name(filter->effect, "zoom");
	filter->pan_param = gs_effect_get_param_by_name(filter->effect, "pan");
	gs_technique_t *draw_technique = gs_effect_get_technique(filter->effect, "Draw");

	const bool complete = filter->image_param && filter->output_size_param && filter->source_size_param &&
			      filter->padding_param && filter->shape_type_param && filter->radii_param &&
			      filter->super_n_param && filter->shape_scale_param && filter->shape_size_param &&
			      filter->border_enabled_param && filter->border_width_param &&
			      filter->border_color_param && filter->shadow_enabled_param &&
			      filter->shadow_offset_param && filter->shadow_blur_param && filter->shadow_spread_param &&
			      filter->shadow_color_param && filter->zoom_param && filter->pan_param;
	const bool valid_effect = complete && draw_technique;

	if (!valid_effect)
		obs_log(LOG_ERROR, "effect is missing a required parameter or the Draw technique");

	return valid_effect;
}

static void cam_frame_update(void *data, obs_data_t *settings)
{
	struct cam_frame *filter = data;

	const long long shape_type = obs_data_get_int(settings, S_SHAPE_TYPE);
	filter->shape_type = shape_type >= SHAPE_ROUNDED_RECT && shape_type <= SHAPE_ROUNDED_SQUARE
				     ? (int)shape_type
				     : SHAPE_ROUNDED_RECT;
	filter->radius_tl = clamp_float((float)obs_data_get_double(settings, S_RADIUS_TL), 0.0f, 1000.0f);
	filter->radius_tr = clamp_float((float)obs_data_get_double(settings, S_RADIUS_TR), 0.0f, 1000.0f);
	filter->radius_br = clamp_float((float)obs_data_get_double(settings, S_RADIUS_BR), 0.0f, 1000.0f);
	filter->radius_bl = clamp_float((float)obs_data_get_double(settings, S_RADIUS_BL), 0.0f, 1000.0f);

	if (obs_data_get_bool(settings, S_RADIUS_LINK)) {
		filter->radius_tr = filter->radius_tl;
		filter->radius_br = filter->radius_tl;
		filter->radius_bl = filter->radius_tl;
	}

	filter->super_n = clamp_float((float)obs_data_get_double(settings, S_SUPER_N), 2.0f, 20.0f);
	filter->shape_w = clamp_float((float)obs_data_get_double(settings, S_SHAPE_W) / 100.0f, 0.0f, 1.0f);
	filter->shape_h = clamp_float((float)obs_data_get_double(settings, S_SHAPE_H) / 100.0f, 0.0f, 1.0f);
	filter->shape_size = clamp_float((float)obs_data_get_double(settings, S_SHAPE_SIZE) / 100.0f, 0.0f, 1.0f);

	filter->border_enabled = obs_data_get_bool(settings, S_BORDER_ENABLED);
	filter->border_width = clamp_float((float)obs_data_get_double(settings, S_BORDER_WIDTH), 0.0f, 100.0f);
	filter->border_color = (uint32_t)obs_data_get_int(settings, S_BORDER_COLOR);

	filter->shadow_enabled = obs_data_get_bool(settings, S_SHADOW_ENABLED);
	filter->shadow_offset_x = clamp_float((float)obs_data_get_double(settings, S_SHADOW_OFFSET_X), -200.0f, 200.0f);
	filter->shadow_offset_y = clamp_float((float)obs_data_get_double(settings, S_SHADOW_OFFSET_Y), -200.0f, 200.0f);
	filter->shadow_blur = clamp_float((float)obs_data_get_double(settings, S_SHADOW_BLUR), 0.0f, 200.0f);
	filter->shadow_spread = clamp_float((float)obs_data_get_double(settings, S_SHADOW_SPREAD), -50.0f, 50.0f);
	filter->shadow_color = (uint32_t)obs_data_get_int(settings, S_SHADOW_COLOR);

	filter->zoom = clamp_float((float)obs_data_get_double(settings, S_ZOOM) / 100.0f, 1.0f, 4.0f);
	filter->pan_x = clamp_float((float)obs_data_get_double(settings, S_PAN_X) / 100.0f, -1.0f, 1.0f);
	filter->pan_y = clamp_float((float)obs_data_get_double(settings, S_PAN_Y) / 100.0f, -1.0f, 1.0f);

	filter->padding = calc_padding(filter);
}

static void cam_frame_destroy(void *data)
{
	struct cam_frame *filter = data;
	if (!filter)
		return;

	// OBS graphics objects must be destroyed while the graphics context is
	// current, even though this callback itself runs outside video_render.
	obs_enter_graphics();
	gs_texrender_destroy(filter->texrender);
	gs_effect_destroy(filter->effect);
	obs_leave_graphics();

	bfree(filter);
}

static void *cam_frame_create(obs_data_t *settings, obs_source_t *source)
{
	struct cam_frame *filter = bzalloc(sizeof(*filter));
	filter->context = source;

	char *effect_path = obs_module_file("effects/cam_frame.effect");
	char *effect_errors = NULL;

	// Resource creation has the same graphics-context requirement as teardown.
	obs_enter_graphics();
	filter->texrender = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	if (effect_path)
		filter->effect = gs_effect_create_from_file(effect_path, &effect_errors);
	obs_leave_graphics();

	if (effect_errors) {
		obs_log(filter->effect ? LOG_WARNING : LOG_ERROR, "effect compiler output:\n%s", effect_errors);
		bfree(effect_errors);
	}

	bfree(effect_path);

	if (!filter->texrender || !filter->effect || !cache_effect_params(filter)) {
		obs_log(LOG_ERROR, "failed to create Camera Frame graphics resources");
		cam_frame_destroy(filter);
		return NULL;
	}

	cam_frame_update(filter, settings);
	obs_log(LOG_INFO, "created Camera Frame filter instance");
	return filter;
}

static uint32_t cam_frame_width(void *data)
{
	struct cam_frame *filter = data;
	obs_source_t *target = obs_filter_get_target(filter->context);
	return target ? padded_size(obs_source_get_base_width(target), filter->padding) : 0;
}

static uint32_t cam_frame_height(void *data)
{
	struct cam_frame *filter = data;
	obs_source_t *target = obs_filter_get_target(filter->context);
	return target ? padded_size(obs_source_get_base_height(target), filter->padding) : 0;
}

static void set_effect_params(struct cam_frame *filter, gs_texture_t *texture, uint32_t width, uint32_t height,
			      uint32_t output_width, uint32_t output_height, bool linear_srgb)
{
	struct vec2 output_size;
	struct vec2 source_size;
	struct vec2 shape_scale;
	struct vec2 shadow_offset;
	struct vec2 pan;
	struct vec4 radii;
	struct vec4 border_color;
	struct vec4 shadow_color;

	vec2_set(&output_size, (float)output_width, (float)output_height);
	vec2_set(&source_size, (float)width, (float)height);
	vec2_set(&shape_scale, filter->shape_w, filter->shape_h);
	vec2_set(&shadow_offset, filter->shadow_offset_x, filter->shadow_offset_y);
	vec2_set(&pan, filter->pan_x, filter->pan_y);
	vec4_set(&radii, filter->radius_tl, filter->radius_tr, filter->radius_br, filter->radius_bl);

	if (linear_srgb) {
		vec4_from_rgba_srgb(&border_color, filter->border_color);
		vec4_from_rgba_srgb(&shadow_color, filter->shadow_color);
		gs_effect_set_texture_srgb(filter->image_param, texture);
	} else {
		vec4_from_rgba(&border_color, filter->border_color);
		vec4_from_rgba(&shadow_color, filter->shadow_color);
		gs_effect_set_texture(filter->image_param, texture);
	}

	gs_effect_set_vec2(filter->output_size_param, &output_size);
	gs_effect_set_vec2(filter->source_size_param, &source_size);
	gs_effect_set_float(filter->padding_param, (float)filter->padding);
	gs_effect_set_int(filter->shape_type_param, filter->shape_type);
	gs_effect_set_vec4(filter->radii_param, &radii);
	gs_effect_set_float(filter->super_n_param, filter->super_n);
	gs_effect_set_vec2(filter->shape_scale_param, &shape_scale);
	gs_effect_set_float(filter->shape_size_param, filter->shape_size);
	gs_effect_set_bool(filter->border_enabled_param, filter->border_enabled);
	gs_effect_set_float(filter->border_width_param, filter->border_width);
	gs_effect_set_vec4(filter->border_color_param, &border_color);
	gs_effect_set_bool(filter->shadow_enabled_param, filter->shadow_enabled);
	gs_effect_set_vec2(filter->shadow_offset_param, &shadow_offset);
	gs_effect_set_float(filter->shadow_blur_param, filter->shadow_blur);
	gs_effect_set_float(filter->shadow_spread_param, filter->shadow_spread);
	gs_effect_set_vec4(filter->shadow_color_param, &shadow_color);
	gs_effect_set_float(filter->zoom_param, filter->zoom);
	gs_effect_set_vec2(filter->pan_param, &pan);
}

static void cam_frame_render(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);

	struct cam_frame *filter = data;
	obs_source_t *target = obs_filter_get_target(filter->context);
	obs_source_t *parent = obs_filter_get_parent(filter->context);

	if (!target || !parent || !filter->effect || !filter->texrender) {
		obs_source_skip_video_filter(filter->context);
		return;
	}

	const uint32_t width = obs_source_get_base_width(target);
	const uint32_t height = obs_source_get_base_height(target);
	const uint32_t output_width = padded_size(width, filter->padding);
	const uint32_t output_height = padded_size(height, filter->padding);
	if (output_width == 0 || output_height == 0) {
		obs_source_skip_video_filter(filter->context);
		return;
	}

	// Capture the unmodified target at its native size. The custom effect is
	// drawn afterwards on a larger quad so the shadow can extend past it.
	gs_texrender_reset(filter->texrender);
	if (!gs_texrender_begin(filter->texrender, width, height)) {
		obs_source_skip_video_filter(filter->context);
		return;
	}

	struct vec4 clear_color;
	vec4_zero(&clear_color);
	gs_clear(GS_CLEAR_COLOR, &clear_color, 0.0f, 0);
	gs_ortho(0.0f, (float)width, 0.0f, (float)height, -100.0f, 100.0f);

	gs_blend_state_push();
	gs_reset_blend_state();
	gs_enable_blending(true);
	gs_blend_function_separate(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);

	const uint32_t target_flags = obs_source_get_output_flags(target);
	const bool target_custom_draw = (target_flags & OBS_SOURCE_CUSTOM_DRAW) != 0;
	const bool target_async = (target_flags & OBS_SOURCE_ASYNC) != 0;
	if (target == parent && !target_custom_draw && !target_async)
		obs_source_default_render(target);
	else
		obs_source_video_render(target);

	gs_blend_state_pop();
	gs_texrender_end(filter->texrender);

	gs_texture_t *texture = gs_texrender_get_texture(filter->texrender);
	if (!texture) {
		obs_source_skip_video_filter(filter->context);
		return;
	}

	const bool linear_srgb = gs_get_linear_srgb();
	const bool previous_srgb = gs_framebuffer_srgb_enabled();

	if (!filter->render_logged) {
		obs_log(LOG_INFO, "rendering '%s' at %ux%u (source %ux%u, padding %u)",
			obs_source_get_name(filter->context), output_width, output_height, width, height,
			filter->padding);
		filter->render_logged = true;
	}

	set_effect_params(filter, texture, width, height, output_width, output_height, linear_srgb);

	// The shader returns premultiplied color, so use the matching OBS blend
	// state and preserve the framebuffer's previous sRGB state.
	gs_blend_state_push();
	gs_reset_blend_state();
	gs_enable_blending(true);
	gs_blend_function_separate(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	gs_enable_framebuffer_srgb(linear_srgb);

	while (gs_effect_loop(filter->effect, "Draw"))
		gs_draw_sprite(texture, 0, output_width, output_height);

	gs_enable_framebuffer_srgb(previous_srgb);
	gs_blend_state_pop();
}

static bool shape_type_modified(obs_properties_t *properties, obs_property_t *property, obs_data_t *settings)
{
	UNUSED_PARAMETER(property);

	const long long shape_type = obs_data_get_int(settings, S_SHAPE_TYPE);
	const bool uses_radii = shape_type == SHAPE_ROUNDED_RECT || shape_type == SHAPE_ROUNDED_SQUARE;
	const bool uses_dimensions = shape_type == SHAPE_ROUNDED_RECT || shape_type == SHAPE_SUPERELLIPSE;
	const bool uses_size = shape_type == SHAPE_CIRCLE || shape_type == SHAPE_ROUNDED_SQUARE;
	const bool linked = obs_data_get_bool(settings, S_RADIUS_LINK);
	obs_property_set_visible(obs_properties_get(properties, S_RADIUS_TL), uses_radii);
	obs_property_set_visible(obs_properties_get(properties, S_RADIUS_TR), uses_radii && !linked);
	obs_property_set_visible(obs_properties_get(properties, S_RADIUS_BR), uses_radii && !linked);
	obs_property_set_visible(obs_properties_get(properties, S_RADIUS_BL), uses_radii && !linked);
	obs_property_set_visible(obs_properties_get(properties, S_RADIUS_LINK), uses_radii);
	obs_property_set_visible(obs_properties_get(properties, S_SUPER_N), shape_type == SHAPE_SUPERELLIPSE);
	obs_property_set_visible(obs_properties_get(properties, S_SHAPE_W), uses_dimensions);
	obs_property_set_visible(obs_properties_get(properties, S_SHAPE_H), uses_dimensions);
	obs_property_set_visible(obs_properties_get(properties, S_SHAPE_SIZE), uses_size);
	return true;
}

static bool radius_link_modified(obs_properties_t *properties, obs_property_t *property, obs_data_t *settings)
{
	UNUSED_PARAMETER(property);

	const bool linked = obs_data_get_bool(settings, S_RADIUS_LINK);
	const long long shape_type = obs_data_get_int(settings, S_SHAPE_TYPE);
	const bool uses_radii = shape_type == SHAPE_ROUNDED_RECT || shape_type == SHAPE_ROUNDED_SQUARE;
	obs_property_set_visible(obs_properties_get(properties, S_RADIUS_TR), uses_radii && !linked);
	obs_property_set_visible(obs_properties_get(properties, S_RADIUS_BR), uses_radii && !linked);
	obs_property_set_visible(obs_properties_get(properties, S_RADIUS_BL), uses_radii && !linked);

	if (linked) {
		const double radius = obs_data_get_double(settings, S_RADIUS_TL);
		obs_data_set_double(settings, S_RADIUS_TR, radius);
		obs_data_set_double(settings, S_RADIUS_BR, radius);
		obs_data_set_double(settings, S_RADIUS_BL, radius);
	}

	return true;
}

static bool radius_tl_modified(obs_properties_t *properties, obs_property_t *property, obs_data_t *settings)
{
	UNUSED_PARAMETER(properties);
	UNUSED_PARAMETER(property);

	if (!obs_data_get_bool(settings, S_RADIUS_LINK))
		return false;

	const double radius = obs_data_get_double(settings, S_RADIUS_TL);
	obs_data_set_double(settings, S_RADIUS_TR, radius);
	obs_data_set_double(settings, S_RADIUS_BR, radius);
	obs_data_set_double(settings, S_RADIUS_BL, radius);
	return false;
}

static obs_property_t *add_pixel_slider(obs_properties_t *properties, const char *name, const char *description,
					double minimum, double maximum, double step)
{
	obs_property_t *property =
		obs_properties_add_float_slider(properties, name, description, minimum, maximum, step);
	obs_property_float_set_suffix(property, " px");
	return property;
}

static obs_property_t *add_percent_slider(obs_properties_t *properties, const char *name, const char *description,
					  double minimum, double maximum, double step)
{
	obs_property_t *property =
		obs_properties_add_float_slider(properties, name, description, minimum, maximum, step);
	obs_property_float_set_suffix(property, "%");
	return property;
}

static obs_properties_t *cam_frame_properties(void *data)
{
	UNUSED_PARAMETER(data);

	obs_properties_t *properties = obs_properties_create();
	obs_properties_t *shape = obs_properties_create();
	obs_properties_t *border = obs_properties_create();
	obs_properties_t *shadow = obs_properties_create();
	obs_properties_t *image = obs_properties_create();

	obs_property_t *shape_type = obs_properties_add_list(shape, S_SHAPE_TYPE, obs_module_text("Shape.Type"),
							     OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(shape_type, obs_module_text("Shape.RoundedRect"), SHAPE_ROUNDED_RECT);
	obs_property_list_add_int(shape_type, obs_module_text("Shape.RoundedSquare"), SHAPE_ROUNDED_SQUARE);
	obs_property_list_add_int(shape_type, obs_module_text("Shape.Circle"), SHAPE_CIRCLE);
	obs_property_list_add_int(shape_type, obs_module_text("Shape.Superellipse"), SHAPE_SUPERELLIPSE);
	obs_property_set_modified_callback(shape_type, shape_type_modified);

	obs_property_t *radius_tl =
		add_pixel_slider(shape, S_RADIUS_TL, obs_module_text("Shape.RadiusTL"), 0.0, 1000.0, 1.0);
	obs_property_set_modified_callback(radius_tl, radius_tl_modified);
	add_pixel_slider(shape, S_RADIUS_TR, obs_module_text("Shape.RadiusTR"), 0.0, 1000.0, 1.0);
	add_pixel_slider(shape, S_RADIUS_BR, obs_module_text("Shape.RadiusBR"), 0.0, 1000.0, 1.0);
	add_pixel_slider(shape, S_RADIUS_BL, obs_module_text("Shape.RadiusBL"), 0.0, 1000.0, 1.0);

	obs_property_t *radius_link = obs_properties_add_bool(shape, S_RADIUS_LINK, obs_module_text("Shape.LinkRadii"));
	obs_property_set_modified_callback(radius_link, radius_link_modified);

	obs_properties_add_float_slider(shape, S_SUPER_N, obs_module_text("Shape.SuperN"), 2.0, 20.0, 0.1);
	add_percent_slider(shape, S_SHAPE_W, obs_module_text("Shape.Width"), 0.0, 100.0, 1.0);
	add_percent_slider(shape, S_SHAPE_H, obs_module_text("Shape.Height"), 0.0, 100.0, 1.0);
	add_percent_slider(shape, S_SHAPE_SIZE, obs_module_text("Shape.Size"), 0.0, 100.0, 1.0);

	add_pixel_slider(border, S_BORDER_WIDTH, obs_module_text("Border.Width"), 0.0, 100.0, 1.0);
	obs_properties_add_color_alpha(border, S_BORDER_COLOR, obs_module_text("Border.Color"));

	add_pixel_slider(shadow, S_SHADOW_OFFSET_X, obs_module_text("Shadow.OffsetX"), -200.0, 200.0, 1.0);
	add_pixel_slider(shadow, S_SHADOW_OFFSET_Y, obs_module_text("Shadow.OffsetY"), -200.0, 200.0, 1.0);
	add_pixel_slider(shadow, S_SHADOW_BLUR, obs_module_text("Shadow.Blur"), 0.0, 200.0, 1.0);
	add_pixel_slider(shadow, S_SHADOW_SPREAD, obs_module_text("Shadow.Spread"), -50.0, 50.0, 1.0);
	obs_properties_add_color_alpha(shadow, S_SHADOW_COLOR, obs_module_text("Shadow.Color"));

	add_percent_slider(image, S_ZOOM, obs_module_text("Image.Zoom"), 100.0, 400.0, 1.0);
	add_percent_slider(image, S_PAN_X, obs_module_text("Image.PanX"), -100.0, 100.0, 1.0);
	add_percent_slider(image, S_PAN_Y, obs_module_text("Image.PanY"), -100.0, 100.0, 1.0);

	obs_properties_add_group(properties, "shape", obs_module_text("Group.Shape"), OBS_GROUP_NORMAL, shape);
	obs_properties_add_group(properties, S_BORDER_ENABLED, obs_module_text("Group.Border"), OBS_GROUP_CHECKABLE,
				 border);
	obs_properties_add_group(properties, S_SHADOW_ENABLED, obs_module_text("Group.Shadow"), OBS_GROUP_CHECKABLE,
				 shadow);
	obs_properties_add_group(properties, "image", obs_module_text("Group.Image"), OBS_GROUP_NORMAL, image);

	return properties;
}

static void cam_frame_defaults(obs_data_t *settings)
{
	obs_data_set_default_int(settings, S_SHAPE_TYPE, 0);
	obs_data_set_default_double(settings, S_RADIUS_TL, 24.0);
	obs_data_set_default_double(settings, S_RADIUS_TR, 24.0);
	obs_data_set_default_double(settings, S_RADIUS_BR, 24.0);
	obs_data_set_default_double(settings, S_RADIUS_BL, 24.0);
	obs_data_set_default_bool(settings, S_RADIUS_LINK, true);
	obs_data_set_default_double(settings, S_SUPER_N, 4.0);
	obs_data_set_default_double(settings, S_SHAPE_W, 100.0);
	obs_data_set_default_double(settings, S_SHAPE_H, 100.0);
	obs_data_set_default_double(settings, S_SHAPE_SIZE, 100.0);

	obs_data_set_default_bool(settings, S_BORDER_ENABLED, false);
	obs_data_set_default_double(settings, S_BORDER_WIDTH, 4.0);
	obs_data_set_default_int(settings, S_BORDER_COLOR, 0xFFFFFFFF);

	obs_data_set_default_bool(settings, S_SHADOW_ENABLED, true);
	obs_data_set_default_double(settings, S_SHADOW_OFFSET_X, 0.0);
	obs_data_set_default_double(settings, S_SHADOW_OFFSET_Y, 12.0);
	obs_data_set_default_double(settings, S_SHADOW_BLUR, 24.0);
	obs_data_set_default_double(settings, S_SHADOW_SPREAD, 0.0);
	obs_data_set_default_int(settings, S_SHADOW_COLOR, 0x99000000);

	obs_data_set_default_double(settings, S_ZOOM, 100.0);
	obs_data_set_default_double(settings, S_PAN_X, 0.0);
	obs_data_set_default_double(settings, S_PAN_Y, 0.0);
}

static const char *cam_frame_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("CameraFrame");
}

struct obs_source_info cam_frame_filter_info = {
	.id = "camera_frame_filter",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_SRGB,
	.get_name = cam_frame_name,
	.create = cam_frame_create,
	.destroy = cam_frame_destroy,
	.get_width = cam_frame_width,
	.get_height = cam_frame_height,
	.get_defaults = cam_frame_defaults,
	.get_properties = cam_frame_properties,
	.update = cam_frame_update,
	.video_render = cam_frame_render,
};
