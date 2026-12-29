/**
 * @file lcd.c
 * @author Johannes R.
 * @brief 
 * @version 
 * @date 13.09.25
 * @note
 */



#include "../Inc/lcd.h"

#include <math.h>

#include "filterbank.h"
#include "help_func.h"
#include "multiLFO.h"
#include "spectra.h"
#include "consts.h"
#include "stm32f769i_discovery_audio.h"
#include "touchpad.h"
#include "usb_midi.h"
#include "audio.h"        // scopeBuf, scopeWrite (oscilloscope)
// #include "touchscreen.h"




static void GUI_mainScreen();
static void GUI_effectsScreen();
static void GUI_settingsScreen();

/* Private (static) functions of this file */
static void tabview_event_cb(lv_event_t * event);
static void spectrum_a_event_cb(lv_event_t * event);
static void spectrum_b_event_cb(lv_event_t * event);
static void lfo_speed_event_cb(lv_event_t * event);
static void lfo_amp_event_cb(lv_event_t * event);
static void lfo_phase_event_cb(lv_event_t * event);
static void delay_time_event_cb(lv_event_t * event);
static void delay_fbk_event_cb(lv_event_t * event);
static void delay_drywet_event_cb(lv_event_t * event);
static void rvb_time_event_cb(lv_event_t * event);
static void rvb_fbk_event_cb(lv_event_t * event);
static void rvb_amount_event_cb(lv_event_t * event);
static void volume_event_cb(lv_event_t * event);
static void material_event_cb(lv_event_t * event);
static void tilt_event_cb(lv_event_t * event);
static void strike_event_cb(lv_event_t * event);
static void spread_event_cb(lv_event_t * event);
static void motion_event_cb(lv_event_t * event);
static void bend_event_cb(lv_event_t * event);
static void scope_switch_event_cb(lv_event_t * event);
static void GUI_setScope(bool on);
static void show_main_controls(bool show);
static void show_timbre_controls(bool show);
static void show_lfo_controls(bool show);
static void set_trigger_area_height(int32_t height);
static void create_tabview(lv_obj_t * tabview);

extern spectrum_t spectrum;
extern filterbank_t filterbank;
extern lfo_t lfo;
extern float lfo_speed;
extern float lfo_amp;
extern float lfo_phaseShift;

extern uint32_t delay_time;
extern float delay_feedback;
extern float delay_wet;

extern float reverb_amount;
extern float reverb_feedback;
extern float reverb_time;

extern volatile float materialTarget;
extern volatile float tiltTarget;
extern volatile float strikePosTarget;
extern volatile float strikeDepthTarget;
extern volatile float spreadTarget;
extern volatile float panRateTarget;

extern volatile float bandLevel[BANDS];

/** Bars: level range shown, in dB relative to one band at full output scale */
#define BAR_DB_TOP      (-26.0f)    // level drawn as a full bar
#define BAR_DB_RANGE    (60.0f)     // dB from a full bar down to an empty one

/** Outline: level a band is expected to reach on a strike, for the current exciter.
 *  A resonator struck by the noise burst rings with a mean squared amplitude of about
 *  STRIKE_K * f^2 per unit band gain (simulated for: noise 0.5, 4 kHz one-pole lowpass,
 *  burst 0.7 * envelope^2 over 20 ms). Update STRIKE_K if the exciter changes. */
#define STRIKE_K        7.0e-8f
#define NOISE_LP_A      0.565f      // pole of the exciter's noise lowpass (noise.c)

extern line_t freq;                 // current (smoothed) fundamental, written by the audio side

// static lv_obj_t * partial[BANDS];
static lv_obj_t * morphCursor;

lv_obj_t * scr_main;
lv_obj_t * scr_effects;
lv_obj_t * scr_settings;

lv_obj_t * tabview_main;
lv_obj_t * tabview_lfo;
lv_obj_t * tabview_effects;
lv_obj_t * tabview_settings;


lv_obj_t * spectrum_a_label;
lv_obj_t * spectrum_b_label;
lv_obj_t * spectrum_a;
lv_obj_t * spectrum_b;
lv_obj_t * lfo_speed_arc;
lv_obj_t * lfo_amp_arc;
lv_obj_t * lfo_phase_arc;

lv_obj_t * lfo_speed_label;
lv_obj_t * lfo_amp_label;
lv_obj_t * lfo_phase_label;

lv_obj_t * material_slider;
lv_obj_t * material_label;
lv_obj_t * material_glass_label;
lv_obj_t * material_wood_label;

lv_obj_t * tilt_slider;
lv_obj_t * tilt_label;
lv_obj_t * tilt_dark_label;
lv_obj_t * tilt_bright_label;

lv_obj_t * strike_slider;
lv_obj_t * strike_label;
lv_obj_t * strike_off_label;
lv_obj_t * strike_middle_label;


/* controls that MIDI CCs can move (see GUI_setControl) */
static lv_obj_t * delay_time_arc;
static lv_obj_t * delay_fbk_arc;
static lv_obj_t * delay_drywet_arc;
static lv_obj_t * rvb_time_arc;
static lv_obj_t * rvb_fbk_arc;
static lv_obj_t * rvb_drywet_arc;
static lv_obj_t * volume_arc;
static lv_obj_t * spread_slider;
static lv_obj_t * motion_slider;
static lv_obj_t * bend_label;          // title of the bend range row, shows the value

uint8_t active_tab;
uint8_t active_presetA, active_presetB;


// static lv_style_t partials_style;
static lv_style_t trigArea_style;
static lv_style_t style_arc_bg;
static lv_style_t style_arc_indicator;



lv_obj_t * trigArea;

// TS_StateTypeDef  TS_State;

int32_t maxPartialHeight = BIGPARTIALHEIGHT;
int32_t trigAreaHeight = TRIGGERAREAHEIGHT;
int32_t trigAreaWidth = TRIGGERAREAWIDTH;
int32_t trigAreaX = TRIGGERAREA_X;
int32_t trigAreaTop;

// void GUI_lfoScreen(void);

/************* Audio CPU load display ************/
extern volatile float audioLoadAvg;
extern volatile float audioLoadPeak;
static lv_obj_t * cpuLoad_label;



static void GUI_refreshCpuLoad(lv_timer_t * timer)
{
	const int avg  = (int)(100.0f * audioLoadAvg  + 0.5f);
	const int peak = (int)(100.0f * audioLoadPeak + 0.5f);
	audioLoadPeak = 0.0f;   // restart peak hold for the next period

	lv_label_set_text_fmt(cpuLoad_label, "audio %d%%  peak %d%%", avg, peak);
}

static void GUI_cpuLoadInit(void)
{
	cpuLoad_label = lv_label_create(lv_layer_top());   // top layer: visible on every screen
	lv_obj_set_style_text_font(cpuLoad_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(cpuLoad_label, lv_palette_main(LV_PALETTE_ORANGE), 0);
	lv_obj_align(cpuLoad_label, LV_ALIGN_BOTTOM_MID, 0, -2);
	lv_label_set_text(cpuLoad_label, "audio --");
	lv_timer_create(GUI_refreshCpuLoad, 500, NULL);
}

void GUI_Init()
{
	GUI_mainScreen();
	// GUI_spectrumScreen();
	// GUI_lfoScreen();
	GUI_effectsScreen();
	GUI_settingsScreen();
	lv_screen_load(scr_main);

	GUI_cpuLoadInit();
}


/************* Partials display: one object, all bars drawn in one callback ************/
#define BAR_WIDTH       12

static lv_obj_t * partialsView;             // the single object that holds all bars
static int32_t barX[BANDS];                 // left edge of each bar, screen coordinates (-1 = not shown)
static int32_t barSetH[BANDS];              // height of the outline: the spectrum as set
static int32_t barLevelH[BANDS];            // height of the fill: what is ringing now
static float partialsWidth = PARTIALSAREAWIDTH; // width used by the bars: full, or 2/3 with the scope shown

/**
 * Draws all bars: a dim outline for the spectrum as set, a bright fill for the level.
 * LVGL calls it only for the areas that were invalidated, and clips the drawing to them.
 */
static void partials_draw_cb(lv_event_t * e)
{
	lv_layer_t * layer = lv_event_get_layer(e);
	const int32_t bottom = PARTIALSAREA_Y + maxPartialHeight;    // screen coordinates

	lv_draw_rect_dsc_t outline;
	lv_draw_rect_dsc_init(&outline);
	outline.radius = 3;
	outline.bg_color = lv_palette_main(LV_PALETTE_LIGHT_BLUE);
	outline.bg_opa = LV_OPA_20;
	outline.border_color = lv_palette_main(LV_PALETTE_LIGHT_BLUE);
	outline.border_opa = LV_OPA_40;
	outline.border_width = 1;

	lv_draw_rect_dsc_t fill;
	lv_draw_rect_dsc_init(&fill);
	fill.radius = 3;
	fill.bg_color = lv_palette_main(LV_PALETTE_LIGHT_BLUE);

	for (int i = 0; i < BANDS; i++)
	{
		if (barX[i] < 0)
			continue;

		if (barSetH[i] > 0)
		{
			const lv_area_t a = { barX[i], bottom - barSetH[i], barX[i] + BAR_WIDTH - 1, bottom - 1 };
			lv_draw_rect(layer, &outline, &a);
		}
		if (barLevelH[i] > 0)
		{
			fill.bg_opa = (lv_opa_t)(75 + (180 * barLevelH[i]) / maxPartialHeight);   // brighter when louder
			const lv_area_t a = { barX[i], bottom - barLevelH[i], barX[i] + BAR_WIDTH - 1, bottom - 1 };
			lv_draw_rect(layer, &fill, &a);
		}
	}
}

/** Asks LVGL to redraw one bar's column (nothing if the bar is not shown) */
static void invalidate_bar(int32_t x)
{
	if (x < 0)
		return;
	const lv_area_t a = { x, PARTIALSAREA_Y, x + BAR_WIDTH - 1, PARTIALSAREA_Y + maxPartialHeight - 1 };
	lv_obj_invalidate_area(partialsView, &a);
}


/************* Oscilloscope ************/
// right third of the partials band, same height as the bars; the bars squeeze into 2/3 of their width
#define SCOPE_X             527
#define SCOPE_W             250
#define SCOPE_PERIODS       3           // periods of the fundamental shown
#define SCOPE_MIN_SAMPLES   64
#define SCOPE_MAX_SAMPLES   2048        // window + trigger search must stay well inside SCOPE_BUF_SIZE
#define SCOPE_MAX_SEARCH    1024
#define SCOPE_REFRESH_MS    50          // 20 frames per second
#define SCOPE_COLOR         0x7CE08A

static lv_obj_t * scopeView;
static lv_timer_t * scopeTimer;
static int16_t scopeTop[SCOPE_W];       // per column: top and bottom of the trace, relative to the view
static int16_t scopeBot[SCOPE_W];
static float scopeGain = 0.0f;          // pixels per int16 unit (auto-scaled)

/**
 * Take the newest window of the output, triggered on a rising zero crossing, and turn it into one
 * vertical span per column (min..max of its samples, joined to the previous column)
 */
static void GUI_refreshScope(lv_timer_t * timer)
{
	(void)timer;
	const int32_t  H    = maxPartialHeight;
	const uint32_t mask = SCOPE_BUF_SIZE - 1;
	const uint32_t w    = scopeWrite;                       // samples written so far

	// window: a few periods of the fundamental, so the picture follows the pitch
	const float period = FS / freq.val;
	int32_t n = (int32_t)(SCOPE_PERIODS * period);
	n = (n < SCOPE_MIN_SAMPLES) ? SCOPE_MIN_SAMPLES : (n > SCOPE_MAX_SAMPLES) ? SCOPE_MAX_SAMPLES : n;
	int32_t search = (int32_t)period;
	search = (search > SCOPE_MAX_SEARCH) ? SCOPE_MAX_SEARCH : search;

	// trigger: the latest rising zero crossing that leaves room for the window (free-running if none)
	uint32_t start = w - (uint32_t)n;
	for (int32_t k = 0; k < search; k++)
	{
		const uint32_t s = w - (uint32_t)n - (uint32_t)k;
		if (scopeBuf[(s - 1) & mask] < 0 && scopeBuf[s & mask] >= 0)
		{
			start = s;
			break;
		}
	}

	// auto gain: the peak fills ~90 % of the half height; fast attack, slow release, floor at -40 dB
	int32_t peak = 328;
	for (int32_t i = 0; i < n; i++)
	{
		const int32_t v = scopeBuf[(start + (uint32_t)i) & mask];
		const int32_t a = (v < 0) ? -v : v;
		if (a > peak)
			peak = a;
	}
	const float target = 0.45f * (float)H / (float)peak;
	scopeGain = (target < scopeGain || scopeGain == 0.0f) ? target : scopeGain + 0.05f * (target - scopeGain);

	// one span per column
	const int32_t mid = H / 2;
	int32_t prevY = mid - (int32_t)(scopeGain * (float)scopeBuf[start & mask]);
	for (int32_t c = 0; c < SCOPE_W; c++)
	{
		const int32_t i0 = (c * n) / SCOPE_W;
		int32_t i1 = ((c + 1) * n) / SCOPE_W;
		if (i1 <= i0)
			i1 = i0 + 1;

		int32_t top = prevY, bot = prevY;
		for (int32_t i = i0; i < i1; i++)
		{
			int32_t y = mid - (int32_t)(scopeGain * (float)scopeBuf[(start + (uint32_t)i) & mask]);
			y = (y < 0) ? 0 : (y > H - 1) ? H - 1 : y;
			if (y < top) top = y;
			if (y > bot) bot = y;
			prevY = y;
		}
		scopeTop[c] = (int16_t)top;
		scopeBot[c] = (int16_t)bot;
	}

	lv_obj_invalidate(scopeView);
}

static void scope_draw_cb(lv_event_t * e)
{
	lv_layer_t * layer = lv_event_get_layer(e);
	lv_area_t view;
	lv_obj_get_coords(scopeView, &view);

	lv_draw_fill_dsc_t line;
	lv_draw_fill_dsc_init(&line);

	// centre line
	line.color = lv_palette_darken(LV_PALETTE_GREY, 3);
	line.opa = LV_OPA_COVER;
	const lv_area_t centre = { view.x1, view.y1 + maxPartialHeight / 2, view.x2, view.y1 + maxPartialHeight / 2 };
	lv_draw_fill(layer, &line, &centre);

	// trace
	line.color = lv_color_hex(SCOPE_COLOR);
	for (int32_t c = 0; c < SCOPE_W; c++)
	{
		const lv_area_t a = { view.x1 + c, view.y1 + scopeTop[c], view.x1 + c, view.y1 + scopeBot[c] };
		lv_draw_fill(layer, &line, &a);
	}
}

/** Show or hide the scope; the bars use 2/3 of their width while it is shown */
static void GUI_setScope(bool on)
{
	partialsWidth = on ? (PARTIALSAREAWIDTH * 2.0f / 3.0f) : PARTIALSAREAWIDTH;
	lv_obj_set_flag(scopeView, LV_OBJ_FLAG_HIDDEN, !on);
	if (on)
		lv_timer_resume(scopeTimer);
	else
		lv_timer_pause(scopeTimer);
	lv_obj_invalidate(partialsView);        // the bars move: redraw the whole area once
}


/************* Trigger area: pad look, octave lines, touch feedback ************/
#define TRIG_X              20          // screen x of the trigger areas (they span x 20 .. 780)
#define TRIG_NOTE_LOW       24.0f       // the pitch mapping of the touch handler: screen x 0..800 -> MIDI 24..90
#define TRIG_NOTE_HIGH      90.0f
#define TRIG_FEEDBACK_COLOR lv_palette_main(LV_PALETTE_LIGHT_BLUE)

typedef struct
{
	lv_obj_t * area; lv_obj_t * line; lv_obj_t * dot; lv_obj_t * ring;
	int32_t ringX, ringY;               // centre of the current ripple (local coordinates)
	int32_t ringOpa;                    // its starting opacity (touch: 200; MIDI: from the velocity)
} trig_deco_t;
static trig_deco_t trigDeco[2];         // [0] main / timbre / lfo, [1] effects

/** x inside the trigger area (local coordinates) of a MIDI note, matching the touch handler's mapping */
static int32_t trig_note_x(float note)
{
	return (int32_t)((note - TRIG_NOTE_LOW) * 800.0f / (TRIG_NOTE_HIGH - TRIG_NOTE_LOW)) - TRIG_X;
}

/** Dashed line at every C, drawn over the pad's background */
static void trig_draw_cb(lv_event_t * e)
{
	lv_obj_t * area = lv_event_get_target_obj(e);
	lv_layer_t * layer = lv_event_get_layer(e);
	lv_area_t c;
	lv_obj_get_coords(area, &c);

	lv_draw_line_dsc_t dsc;
	lv_draw_line_dsc_init(&dsc);
	dsc.color = lv_color_hex(0x555B62);
	dsc.width = 1;
	dsc.dash_width = 3;
	dsc.dash_gap = 4;
	for (int note = 36; note <= 84; note += 12)                 // C2 .. C6
	{
		const int32_t x = c.x1 + trig_note_x((float)note);
		dsc.p1.x = x; dsc.p1.y = c.y1 + 1;
		dsc.p2.x = x; dsc.p2.y = c.y2 - 1;
		lv_draw_line(layer, &dsc);
	}
}

static lv_obj_t * trig_label(lv_obj_t * area, const char * text, lv_align_t align, int32_t x, int32_t y)
{
	lv_obj_t * label = lv_label_create(area);
	lv_label_set_text(label, text);
	lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(label, lv_color_hex(0x8C949C), 0);
	lv_obj_align(label, align, x, y);                           // follows when the area's height changes
	return label;
}

static lv_obj_t * trig_feedback_obj(lv_obj_t * area)
{
	lv_obj_t * obj = lv_obj_create(area);
	lv_obj_remove_style_all(obj);
	lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
	lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
	return obj;
}

/** Give a trigger area the pad look, octave lines with labels, decay hints and touch feedback objects */
static void decorate_trigger_area(trig_deco_t * d, lv_obj_t * area)
{
	d->area = area;
	lv_obj_set_style_bg_color(area, lv_color_hex(0x2C2F33), 0);
	lv_obj_set_style_border_color(area, lv_color_hex(0x4A4F55), 0);
	lv_obj_set_style_border_width(area, 1, 0);
	lv_obj_set_style_radius(area, 8, 0);
	lv_obj_set_style_pad_all(area, 0, 0);
	lv_obj_add_event_cb(area, trig_draw_cb, LV_EVENT_DRAW_MAIN_END, NULL);

	static const char * names[] = { "C1", "C2", "C3", "C4", "C5" };   // MIDI 60 = C3
	for (int i = 0; i < 5; i++)
		trig_label(area, names[i], LV_ALIGN_BOTTOM_LEFT, trig_note_x((float)(36 + 12 * i)) + 4, -6);
	trig_label(area, "long",  LV_ALIGN_TOP_LEFT,    8,  6);        // y = decay: long at the top
	trig_label(area, "short", LV_ALIGN_BOTTOM_LEFT, 8, -6);

	// touch feedback: a pitch line over the full height, a dot under the finger, a ripple ring
	d->line = trig_feedback_obj(area);
	lv_obj_set_size(d->line, 1, LV_PCT(100));
	lv_obj_set_style_bg_color(d->line, TRIG_FEEDBACK_COLOR, 0);
	lv_obj_set_style_bg_opa(d->line, LV_OPA_60, 0);

	d->dot = trig_feedback_obj(area);
	lv_obj_set_size(d->dot, 10, 10);
	lv_obj_set_style_radius(d->dot, LV_RADIUS_CIRCLE, 0);
	lv_obj_set_style_bg_color(d->dot, TRIG_FEEDBACK_COLOR, 0);
	lv_obj_set_style_bg_opa(d->dot, LV_OPA_COVER, 0);

	d->ring = trig_feedback_obj(area);
	lv_obj_set_style_radius(d->ring, LV_RADIUS_CIRCLE, 0);
	lv_obj_set_style_border_color(d->ring, TRIG_FEEDBACK_COLOR, 0);
	lv_obj_set_style_border_width(d->ring, 2, 0);
}

/* ripple: the ring grows from 12 to 52 px around the touch point and fades out over 300 ms (v = 0..1000).
   The centre is stored in the deco: the object's own position isn't updated until LVGL's next layout pass. */
static void trig_ring_anim_cb(lv_anim_t * a, int32_t v)
{
	const trig_deco_t * d = (const trig_deco_t *)lv_anim_get_user_data(a);
	const int32_t size = 12 + (40 * v) / 1000;
	lv_obj_set_size(d->ring, size, size);
	lv_obj_set_pos(d->ring, d->ringX - size / 2, d->ringY - size / 2);
	lv_obj_set_style_border_opa(d->ring, (lv_opa_t)(d->ringOpa - (d->ringOpa * v) / 1000), 0);
}

/* release: dot and pitch line fade out over 200 ms (v = opacity) */
static void trig_fade_anim_cb(void * var, int32_t v)
{
	lv_obj_set_style_bg_opa((lv_obj_t *)var, (lv_opa_t)v, 0);
}

static void trig_hide_cb(lv_anim_t * a)
{
	lv_obj_add_flag((lv_obj_t *)a->var, LV_OBJ_FLAG_HIDDEN);
}

static void trig_fade_out(lv_obj_t * obj, int32_t from)
{
	lv_anim_t a;
	lv_anim_init(&a);
	lv_anim_set_var(&a, obj);
	lv_anim_set_exec_cb(&a, trig_fade_anim_cb);
	lv_anim_set_values(&a, from, 0);
	lv_anim_set_duration(&a, 200);
	lv_anim_set_completed_cb(&a, trig_hide_cb);
	lv_anim_start(&a);
}

/** Start a ripple at (lx, ly) in the area, starting at opacity opa */
static void trig_ripple(trig_deco_t * d, int32_t lx, int32_t ly, int32_t opa)
{
	lv_anim_delete(d->ring, NULL);                              // stop the previous ripple
	d->ringX = lx;
	d->ringY = ly;
	d->ringOpa = opa;
	lv_obj_set_size(d->ring, 12, 12);
	lv_obj_set_pos(d->ring, lx - 6, ly - 6);
	lv_obj_set_style_border_opa(d->ring, (lv_opa_t)opa, 0);
	lv_obj_remove_flag(d->ring, LV_OBJ_FLAG_HIDDEN);

	lv_anim_t a;
	lv_anim_init(&a);
	lv_anim_set_var(&a, d->ring);
	lv_anim_set_custom_exec_cb(&a, trig_ring_anim_cb);
	lv_anim_set_user_data(&a, d);
	lv_anim_set_values(&a, 0, 1000);
	lv_anim_set_duration(&a, 300);
	lv_anim_set_completed_cb(&a, trig_hide_cb);
	lv_anim_start(&a);
}

void GUI_triggerTouch(int32_t x, int32_t y, bool newTouch)
{
	trig_deco_t * d = &trigDeco[(active_tab == 3) ? 1 : 0];   // tab 3 = effects (own screen, own area)
	if (d->area == NULL)
		return;
	const int32_t lx = x - lv_obj_get_x(d->area);               // local coordinates in the area
	const int32_t ly = y - lv_obj_get_y(d->area);

	// pitch line and dot follow the finger (stop any fade-out in progress)
	lv_anim_delete(d->line, trig_fade_anim_cb);
	lv_anim_delete(d->dot, trig_fade_anim_cb);
	lv_obj_set_style_bg_opa(d->line, LV_OPA_60, 0);
	lv_obj_set_style_bg_opa(d->dot, LV_OPA_COVER, 0);
	lv_obj_set_x(d->line, lx);
	lv_obj_set_pos(d->dot, lx - 5, ly - 5);
	lv_obj_remove_flag(d->line, LV_OBJ_FLAG_HIDDEN);
	lv_obj_remove_flag(d->dot, LV_OBJ_FLAG_HIDDEN);

	if (newTouch)                                               // a strike = one ripple
		trig_ripple(d, lx, ly, 200);
}

void GUI_triggerNote(float note, uint8_t velocity)
{
	trig_deco_t * d = &trigDeco[(active_tab == 3) ? 1 : 0];   // tab 3 = effects (own screen, own area)
	if (d->area == NULL)
		return;

	// x: the note's pitch on the pad (outside the pad's range: at the nearest edge)
	note = (note < TRIG_NOTE_LOW) ? TRIG_NOTE_LOW : (note > TRIG_NOTE_HIGH) ? TRIG_NOTE_HIGH : note;
	int32_t lx = trig_note_x(note);
	const int32_t w = lv_obj_get_width(d->area);
	lx = (lx < 6) ? 6 : (lx > w - 6) ? w - 6 : lx;

	// y: where a tap would set the current decay (the touch mapping: bottom = 5 short, top = 10 long)
	const int32_t h = lv_obj_get_height(d->area);
	float decay = filterbank.decay;
	decay = (decay < 5.0f) ? 5.0f : (decay > 10.0f) ? 10.0f : decay;
	int32_t ly = (int32_t)((10.0f - decay) / 5.0f * (float)h);
	ly = (ly < 6) ? 6 : (ly > h - 6) ? h - 6 : ly;

	// pitch line and dot: flash, then fade out
	lv_anim_delete(d->line, trig_fade_anim_cb);
	lv_anim_delete(d->dot, trig_fade_anim_cb);
	lv_obj_set_x(d->line, lx);
	lv_obj_set_pos(d->dot, lx - 5, ly - 5);
	lv_obj_set_style_bg_opa(d->line, LV_OPA_60, 0);
	lv_obj_set_style_bg_opa(d->dot, LV_OPA_COVER, 0);
	lv_obj_remove_flag(d->line, LV_OBJ_FLAG_HIDDEN);
	lv_obj_remove_flag(d->dot, LV_OBJ_FLAG_HIDDEN);
	trig_fade_out(d->line, LV_OPA_60);
	trig_fade_out(d->dot, LV_OPA_COVER);

	// ripple, brighter for louder notes
	trig_ripple(d, lx, ly, 60 + (140 * velocity) / 127);
}


void GUI_triggerRelease(void)
{
	for (int i = 0; i < 2; i++)
	{
		trig_deco_t * d = &trigDeco[i];
		if (d->area == NULL || lv_obj_has_flag(d->dot, LV_OBJ_FLAG_HIDDEN))
			continue;
		if (lv_anim_get(d->dot, trig_fade_anim_cb) != NULL)    // already fading
			continue;
		trig_fade_out(d->line, LV_OPA_60);
		trig_fade_out(d->dot, LV_OPA_COVER);
	}
}

static void GUI_mainScreen()
{
	/************* Create main screen ************/
	scr_main = lv_obj_create(NULL);

	/************* Create timer for partials display refresh ************/
	// lv_timer_t * timer_partialDisplay = lv_timer_create(GUI_refreshPartials, 50, NULL);
	lv_timer_create(GUI_refreshPartials, 50, NULL);

	/************* Create tabs ************/
	tabview_main = lv_tabview_create(scr_main);
	create_tabview(tabview_main);


	/************************ Draw trigger area   ***************************/
	// static lv_style_t trigArea_style;
	lv_style_init(&trigArea_style);
	lv_style_set_radius(&trigArea_style, 5);

	/*Create an object with the new style*/
	trigArea = lv_obj_create(scr_main);
	lv_obj_add_style(trigArea, &trigArea_style, 0);
	lv_obj_remove_flag(trigArea, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CHECKABLE | LV_OBJ_FLAG_CLICKABLE);
	lv_obj_set_style_bg_color(trigArea, lv_palette_darken(LV_PALETTE_GREY, 4), 0);
	// lv_obj_set_style_radius(trigArea, 4, 0);
	lv_obj_set_pos(trigArea, 20, TRIGGERAREA_Y);
	lv_obj_set_size(trigArea, trigAreaWidth - 40, TRIGGERAREAHEIGHT);
	decorate_trigger_area(&trigDeco[0], trigArea);


	/*************** Draw line indicating morph position   *******************/
	morphCursor = lv_obj_create(scr_main);
	lv_obj_set_size(morphCursor, 0,1);
	lv_obj_set_pos(morphCursor, 0, TABRHEIGHT + 32);
	lv_obj_set_style_bg_color(morphCursor, lv_palette_main(LV_PALETTE_ORANGE), 0);
	lv_obj_set_style_radius(morphCursor, 0, 0);


	/**************************** Partials view ****************************/
	// one transparent object for all the bars, drawn by partials_draw_cb()
	partialsView = lv_obj_create(scr_main);
	lv_obj_remove_style_all(partialsView);                       // no background, border or padding
	lv_obj_remove_flag(partialsView, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
	lv_obj_set_pos(partialsView, PARTIALSAREA_X, PARTIALSAREA_Y);
	lv_obj_set_size(partialsView, (int32_t)PARTIALSAREAWIDTH + BAR_WIDTH, maxPartialHeight);
	lv_obj_add_event_cb(partialsView, partials_draw_cb, LV_EVENT_DRAW_MAIN, NULL);
	for (int i = 0; i < BANDS; i++)
		barX[i] = -1;                                            // nothing drawn yet


	/**************************** Oscilloscope ****************************/
	// right third of the partials band, hidden until switched on in the settings tab
	scopeView = lv_obj_create(scr_main);
	lv_obj_remove_style_all(scopeView);
	lv_obj_remove_flag(scopeView, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
	lv_obj_set_pos(scopeView, SCOPE_X, PARTIALSAREA_Y);
	lv_obj_set_size(scopeView, SCOPE_W, maxPartialHeight);
	lv_obj_set_style_border_color(scopeView, lv_palette_darken(LV_PALETTE_GREY, 2), 0);
	lv_obj_set_style_border_width(scopeView, 1, 0);
	lv_obj_set_style_border_opa(scopeView, LV_OPA_COVER, 0);
	lv_obj_set_style_radius(scopeView, 3, 0);
	lv_obj_add_event_cb(scopeView, scope_draw_cb, LV_EVENT_DRAW_MAIN, NULL);
	lv_obj_add_flag(scopeView, LV_OBJ_FLAG_HIDDEN);
	scopeTimer = lv_timer_create(GUI_refreshScope, SCOPE_REFRESH_MS, NULL);
	lv_timer_pause(scopeTimer);

	/**************************** Dropdown menus ****************************/
	// create labels
	spectrum_a_label = lv_label_create(scr_main);
	lv_label_set_text(spectrum_a_label, "preset A");
	lv_obj_set_pos(spectrum_a_label, 24, 230);
	lv_obj_set_style_text_align(spectrum_a_label, LV_TEXT_ALIGN_RIGHT, 0);
	lv_obj_set_style_text_font(spectrum_a_label, &lv_font_montserrat_20, 0);
	lv_obj_set_style_text_color(spectrum_a_label, lv_palette_darken(LV_PALETTE_GREY, 1),0);

	spectrum_b_label = lv_label_create(scr_main);
	lv_label_set_text(spectrum_b_label, "preset B");
	lv_obj_set_pos(spectrum_b_label, 564, 230);
	lv_obj_set_style_text_align(spectrum_b_label, LV_TEXT_ALIGN_RIGHT, 0);
	lv_obj_set_style_text_font(spectrum_b_label, &lv_font_montserrat_20, 0);
	lv_obj_set_style_text_color(spectrum_b_label, lv_palette_darken(LV_PALETTE_GREY, 1),0);

	// specify dropdown styles
	static lv_style_t dropdown_style;
	lv_style_init(&dropdown_style);

	lv_style_set_bg_color(&dropdown_style, lv_palette_main(LV_PALETTE_NONE));
	lv_style_set_size(&dropdown_style, 100, 32);
	lv_style_set_border_color(&dropdown_style, lv_palette_darken(LV_PALETTE_GREY, 2));
	lv_style_set_border_width(&dropdown_style, 1);
	lv_style_set_radius(&dropdown_style, 5);
	lv_style_set_text_color(&dropdown_style, lv_palette_lighten(LV_PALETTE_GREY, 1));
	lv_style_set_text_font(&dropdown_style, &lv_font_montserrat_20);
	lv_style_set_text_align(&dropdown_style, LV_TEXT_ALIGN_CENTER);

	// create dropdown menus
	spectrum_a = lv_dropdown_create(scr_main);
	lv_obj_add_style(spectrum_a, &dropdown_style, 0);
	lv_obj_set_pos(spectrum_a, 120, 224);
	lv_dropdown_set_dir(spectrum_a, LV_DIR_TOP);
	lv_dropdown_set_options(spectrum_a, "bell 1\nbell 2\ngong\nchord\nsaw\nsquare\n808 CB");
	lv_dropdown_set_symbol(spectrum_a, NULL);
	lv_dropdown_set_selected(spectrum_a, Bell1);

	lv_obj_t * spectrum_a_list=lv_dropdown_get_list(spectrum_a);
	lv_obj_set_style_text_align(spectrum_a_list, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_font(spectrum_a_list, &lv_font_montserrat_20, 0);
	lv_obj_set_style_pad_all(spectrum_a_list, 8, 0);
	lv_obj_set_style_pad_row(spectrum_a_list, 8, 0);

	spectrum_b = lv_dropdown_create(scr_main);
	lv_obj_add_style(spectrum_b, &dropdown_style, 0);
	lv_obj_set_pos(spectrum_b, 660, 224);
	lv_dropdown_set_dir(spectrum_b, LV_DIR_TOP);
	lv_dropdown_set_options(spectrum_b, "bell 1\nbell 2\ngong\nchord\nsaw\nsquare\n808 CB");
	lv_dropdown_set_symbol(spectrum_b, NULL);
	lv_dropdown_set_selected(spectrum_b, Saw);

	lv_obj_t * spectrum_b_list=lv_dropdown_get_list(spectrum_b);
	lv_obj_set_style_text_align(spectrum_b_list, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_font(spectrum_b_list, &lv_font_montserrat_20, 0);
	lv_obj_set_style_pad_all(spectrum_b_list, 8, 0);
	lv_obj_set_style_pad_row(spectrum_b_list, 8, 0);

	// add events to dropdowns
	lv_obj_add_event_cb(spectrum_a, spectrum_a_event_cb, LV_EVENT_VALUE_CHANGED, lv_dropdown_get_selected);
	lv_obj_add_event_cb(spectrum_b, spectrum_b_event_cb, LV_EVENT_VALUE_CHANGED, lv_dropdown_get_selected);

		/**************************** Timbre tab controls ****************************/
	// shown only on the timbre tab (on scr_main, like the lfo arcs): between the morph zone (y < 222)
	// and the small trigger area (y > 360). Hidden at start: the app opens on the main tab.

	// material: -1 (glass) .. +1 (wood)
	material_slider = lv_slider_create(scr_main);
	lv_obj_set_pos(material_slider, 220, 236);
	lv_obj_set_size(material_slider, 400, 12);
	lv_slider_set_range(material_slider, -100, 100);
	lv_slider_set_mode(material_slider, LV_SLIDER_MODE_SYMMETRICAL);   // indicator grows from the centre
	lv_slider_set_value(material_slider, 0, LV_ANIM_OFF);
	lv_obj_set_ext_click_area(material_slider, 14);                     // easier to grab with a finger
	lv_obj_set_style_bg_color(material_slider, lv_palette_darken(LV_PALETTE_GREY, 3), LV_PART_MAIN);
	lv_obj_set_style_bg_color(material_slider, lv_palette_main(LV_PALETTE_LIGHT_BLUE), LV_PART_INDICATOR);
	lv_obj_set_style_bg_color(material_slider, lv_palette_lighten(LV_PALETTE_GREY, 1), LV_PART_KNOB);
	lv_obj_add_event_cb(material_slider, material_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

	material_label = lv_label_create(scr_main);
	lv_label_set_text(material_label, "material");
	lv_obj_set_style_text_font(material_label, &lv_font_montserrat_20, 0);
	lv_obj_set_style_text_color(material_label, lv_palette_lighten(LV_PALETTE_GREY, 2), 0);
	lv_obj_align_to(material_label, material_slider, LV_ALIGN_OUT_LEFT_MID, 0, 0);
	// lv_obj_set_x(material_label, 40);                                     // row title at the left edge

	material_glass_label = lv_label_create(scr_main);
	lv_label_set_text(material_glass_label, "glass");
	lv_obj_set_style_text_font(material_glass_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(material_glass_label, lv_palette_darken(LV_PALETTE_GREY, 1), 0);
	lv_obj_align_to(material_glass_label, material_slider, LV_ALIGN_OUT_LEFT_MID, -14, 0);

	material_wood_label = lv_label_create(scr_main);
	lv_label_set_text(material_wood_label, "wood");
	lv_obj_set_style_text_font(material_wood_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(material_wood_label, lv_palette_darken(LV_PALETTE_GREY, 1), 0);
	lv_obj_align_to(material_wood_label, material_slider, LV_ALIGN_OUT_RIGHT_MID, 14, 0);

	// tilt: dark (strike-normalised) .. bright, centre = original strike levels
	tilt_slider = lv_slider_create(scr_main);
	lv_obj_set_pos(tilt_slider, 220, 278);
	lv_obj_set_size(tilt_slider, 400, 12);
	lv_slider_set_range(tilt_slider, -100, 100);
	lv_slider_set_mode(tilt_slider, LV_SLIDER_MODE_SYMMETRICAL);
	lv_slider_set_value(tilt_slider, 0, LV_ANIM_OFF);
	lv_obj_set_ext_click_area(tilt_slider, 14);
	lv_obj_set_style_bg_color(tilt_slider, lv_palette_darken(LV_PALETTE_GREY, 3), LV_PART_MAIN);
	lv_obj_set_style_bg_color(tilt_slider, lv_palette_main(LV_PALETTE_LIGHT_BLUE), LV_PART_INDICATOR);
	lv_obj_set_style_bg_color(tilt_slider, lv_palette_lighten(LV_PALETTE_GREY, 1), LV_PART_KNOB);
	lv_obj_add_event_cb(tilt_slider, tilt_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

	tilt_label = lv_label_create(scr_main);
	lv_label_set_text(tilt_label, "tilt");
	lv_obj_set_style_text_font(tilt_label, &lv_font_montserrat_20, 0);
	lv_obj_set_style_text_color(tilt_label, lv_palette_lighten(LV_PALETTE_GREY, 2), 0);
	lv_obj_align_to(tilt_label, tilt_slider, LV_ALIGN_OUT_LEFT_MID, 0, 0);
	// lv_obj_set_x(tilt_label, 40);

	tilt_dark_label = lv_label_create(scr_main);
	lv_label_set_text(tilt_dark_label, "dark");
	lv_obj_set_style_text_font(tilt_dark_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(tilt_dark_label, lv_palette_darken(LV_PALETTE_GREY, 1), 0);
	lv_obj_align_to(tilt_dark_label, tilt_slider, LV_ALIGN_OUT_LEFT_MID, -14, 0);

	tilt_bright_label = lv_label_create(scr_main);
	lv_label_set_text(tilt_bright_label, "bright");
	lv_obj_set_style_text_font(tilt_bright_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(tilt_bright_label, lv_palette_darken(LV_PALETTE_GREY, 1), 0);
	lv_obj_align_to(tilt_bright_label, tilt_slider, LV_ALIGN_OUT_RIGHT_MID, 14, 0);


	// strike position: 0 = off; 1..100 = from near the edge (bright, thin) to the middle (hollow, odd partials)
	strike_slider = lv_slider_create(scr_main);
	lv_obj_set_pos(strike_slider, 220, 320);
	lv_obj_set_size(strike_slider, 400, 12);
	lv_slider_set_range(strike_slider, 0, 100);
	lv_slider_set_value(strike_slider, 0, LV_ANIM_OFF);
	lv_obj_set_ext_click_area(strike_slider, 14);
	lv_obj_set_style_bg_color(strike_slider, lv_palette_darken(LV_PALETTE_GREY, 3), LV_PART_MAIN);
	lv_obj_set_style_bg_color(strike_slider, lv_palette_main(LV_PALETTE_LIGHT_BLUE), LV_PART_INDICATOR);
	lv_obj_set_style_bg_color(strike_slider, lv_palette_lighten(LV_PALETTE_GREY, 1), LV_PART_KNOB);
	lv_obj_add_event_cb(strike_slider, strike_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

	strike_label = lv_label_create(scr_main);
	lv_label_set_text(strike_label, "strike");
	lv_obj_set_style_text_font(strike_label, &lv_font_montserrat_20, 0);
	lv_obj_set_style_text_color(strike_label, lv_palette_lighten(LV_PALETTE_GREY, 2), 0);

	strike_off_label = lv_label_create(scr_main);
	lv_label_set_text(strike_off_label, "off");
	lv_obj_set_style_text_font(strike_off_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(strike_off_label, lv_palette_darken(LV_PALETTE_GREY, 1), 0);
	lv_obj_align_to(strike_off_label, strike_slider, LV_ALIGN_OUT_LEFT_MID, -14, 0);

	strike_middle_label = lv_label_create(scr_main);
	lv_label_set_text(strike_middle_label, "middle");
	lv_obj_set_style_text_font(strike_middle_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(strike_middle_label, lv_palette_darken(LV_PALETTE_GREY, 1), 0);
	lv_obj_align_to(strike_middle_label, strike_slider, LV_ALIGN_OUT_RIGHT_MID, 14, 0);

	// row titles: right-aligned in one column, 16 px left of the leftmost small label (glass / dark / off)
	lv_obj_update_layout(scr_main);                       // so the labels' positions and widths are known
	const int32_t titleRight = LV_MIN(LV_MIN(lv_obj_get_x(material_glass_label), lv_obj_get_x(tilt_dark_label)),
									  lv_obj_get_x(strike_off_label)) - 16;
	lv_obj_t * titles[]  = { material_label,  tilt_label,  strike_label  };
	lv_obj_t * sliders[] = { material_slider, tilt_slider, strike_slider };
	for (int t = 0; t < 3; t++)
	{
		lv_obj_set_width(titles[t], 120);                 // fixed box, wide enough for "material"
		lv_obj_set_style_text_align(titles[t], LV_TEXT_ALIGN_RIGHT, 0);
		lv_obj_align_to(titles[t], sliders[t], LV_ALIGN_OUT_LEFT_MID, 0, 0);   // vertical centre of its row
		lv_obj_set_x(titles[t], titleRight - 120);        // box's right edge = the column
	}

	show_timbre_controls(false);



	/**************************** LFO dials ****************************/
	// static lv_subject_t subject_value2;

	lv_style_init(&style_arc_bg);
	lv_style_set_arc_color(&style_arc_bg, lv_palette_lighten(LV_PALETTE_GREY, 2));
	lv_style_set_arc_width(&style_arc_bg, 10);
	lv_style_set_arc_rounded(&style_arc_bg, true);
	lv_style_set_arc_opa(&style_arc_bg, 180);


	lv_style_init(&style_arc_indicator);
	lv_style_set_arc_color(&style_arc_indicator, lv_palette_darken(LV_PALETTE_LIGHT_BLUE, 2));
	lv_style_set_arc_width(&style_arc_indicator, 10);
	lv_style_set_arc_rounded(&style_arc_indicator, true);
	lv_style_set_pad_all(&style_arc_indicator, 0);

    lfo_speed_arc = lv_arc_create(scr_main);
    lv_obj_set_size(lfo_speed_arc, 110, 110);
	lv_obj_set_pos(lfo_speed_arc, 60, 240);
    lv_arc_set_min_value(lfo_speed_arc, 0);
    lv_arc_set_max_value(lfo_speed_arc, 127);
    lv_arc_set_value(lfo_speed_arc, 0);
    lv_obj_add_style(lfo_speed_arc, &style_arc_bg, LV_PART_MAIN);
    lv_obj_add_style(lfo_speed_arc, &style_arc_indicator, LV_PART_INDICATOR);
    lv_obj_remove_style(lfo_speed_arc, NULL, LV_PART_KNOB);
    lv_obj_t * speed_label = lv_label_create(lfo_speed_arc);
    lv_obj_set_align(speed_label, LV_ALIGN_CENTER);
    lv_label_set_text(speed_label, "speed");
	lv_obj_set_style_text_color(speed_label, lv_palette_lighten(LV_PALETTE_GREY, 2),0);

	lfo_amp_arc = lv_arc_create(scr_main);
	lv_obj_set_size(lfo_amp_arc, 110, 110);
	lv_obj_set_pos(lfo_amp_arc, 345, 240);
	lv_arc_set_min_value(lfo_amp_arc, 0);
	lv_arc_set_max_value(lfo_amp_arc, 127);
	lv_arc_set_value(lfo_amp_arc, 64);
	lv_obj_add_style(lfo_amp_arc, &style_arc_bg, LV_PART_MAIN);
	lv_obj_add_style(lfo_amp_arc, &style_arc_indicator, LV_PART_INDICATOR);
	lv_obj_remove_style(lfo_amp_arc, NULL, LV_PART_KNOB);
	lv_obj_t * amp_label = lv_label_create(lfo_amp_arc);
	lv_obj_set_align(amp_label, LV_ALIGN_CENTER);
	lv_label_set_text(amp_label, "amp");
	lv_obj_set_style_text_color(amp_label, lv_palette_lighten(LV_PALETTE_GREY, 2),0);

	lfo_phase_arc = lv_arc_create(scr_main);
	lv_obj_set_size(lfo_phase_arc, 110, 110);
	lv_obj_set_pos(lfo_phase_arc, 630, 240);
	lv_arc_set_min_value(lfo_phase_arc, 0);
	lv_arc_set_max_value(lfo_phase_arc, 16);
	lv_arc_set_value(lfo_phase_arc, 0);
	lv_obj_add_style(lfo_phase_arc, &style_arc_bg, LV_PART_MAIN);
	lv_obj_add_style(lfo_phase_arc, &style_arc_indicator, LV_PART_INDICATOR);
	lv_obj_remove_style(lfo_phase_arc, NULL, LV_PART_KNOB);
	lv_obj_t * phase_label = lv_label_create(lfo_phase_arc);
	lv_obj_set_align(phase_label, LV_ALIGN_CENTER);
	lv_label_set_text(phase_label, "phase");
	lv_obj_set_style_text_color(phase_label, lv_palette_lighten(LV_PALETTE_GREY, 2),0);

	// add events to dials
	lv_obj_add_event_cb(lfo_speed_arc, lfo_speed_event_cb, LV_EVENT_VALUE_CHANGED, lv_arc_get_value);
	lv_obj_add_event_cb(lfo_amp_arc, lfo_amp_event_cb, LV_EVENT_VALUE_CHANGED, lv_arc_get_value);
	lv_obj_add_event_cb(lfo_phase_arc, lfo_phase_event_cb, LV_EVENT_VALUE_CHANGED, lv_arc_get_value);



	// Add labels to display dial values
	lfo_speed_label = lv_label_create(scr_main);
	lv_obj_set_size(lfo_speed_label, 60, 40);
	lv_obj_align_to(lfo_speed_label, lfo_speed_arc, LV_ALIGN_CENTER, 0, 60);
	// lv_obj_set_pos(lfo_speed_label, 60, 350);
	// lv_obj_set_align(lfo_speed_label, LV_ALIGN_CENTER);
	lv_obj_set_style_text_color(lfo_speed_label, lv_palette_lighten(LV_PALETTE_GREY, 2),0);
	lv_obj_set_style_text_align(lfo_speed_label, LV_TEXT_ALIGN_CENTER, 0);
	lv_label_set_text(lfo_speed_label, "");

	lfo_phase_label = lv_label_create(scr_main);
	lv_obj_set_size(lfo_phase_label, 60, 40);
	lv_obj_align_to(lfo_phase_label, lfo_phase_arc, LV_ALIGN_CENTER, 0, 60);
	// lv_obj_set_pos(lfo_speed_label, 60, 350);
	// lv_obj_set_align(lfo_speed_label, LV_ALIGN_CENTER);
	lv_obj_set_style_text_color(lfo_phase_label, lv_palette_lighten(LV_PALETTE_GREY, 2),0);
	lv_obj_set_style_text_align(lfo_phase_label, LV_TEXT_ALIGN_CENTER, 0);
	lv_label_set_text(lfo_phase_label, "");

	// keep the LFO dials hidden in the first tab
	lv_obj_add_flag(lfo_speed_arc, LV_OBJ_FLAG_HIDDEN);
	lv_obj_add_flag(lfo_amp_arc, LV_OBJ_FLAG_HIDDEN);
	lv_obj_add_flag(lfo_phase_arc, LV_OBJ_FLAG_HIDDEN);
	lv_obj_add_flag(lfo_speed_label, LV_OBJ_FLAG_HIDDEN);
	lv_obj_add_flag(lfo_phase_label, LV_OBJ_FLAG_HIDDEN);
}



static void GUI_effectsScreen()
{
	scr_effects = lv_obj_create(NULL);

	tabview_effects = lv_tabview_create(scr_effects);
	create_tabview(tabview_effects);

	/*Create trig area*/
	lv_obj_t * trigAreaEffects = lv_obj_create(scr_effects);
	lv_obj_add_style(trigAreaEffects, &trigArea_style, 0);
	lv_obj_remove_flag(trigAreaEffects, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CHECKABLE | LV_OBJ_FLAG_CLICKABLE);
	lv_obj_set_style_bg_color(trigAreaEffects, lv_palette_darken(LV_PALETTE_GREY, 4), 0);
	lv_obj_set_pos(trigAreaEffects, 20, 480 - TRIGGERAREAHEIGHT_SMALL);
	lv_obj_set_size(trigAreaEffects, trigAreaWidth - 40, TRIGGERAREAHEIGHT_SMALL);
	decorate_trigger_area(&trigDeco[1], trigAreaEffects);

	lv_obj_t * delayArea = lv_obj_create(scr_effects);
	lv_obj_add_style(delayArea, &trigArea_style, 0);
	lv_obj_remove_flag(delayArea, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CHECKABLE | LV_OBJ_FLAG_CLICKABLE);
	lv_obj_set_style_bg_color(delayArea, lv_palette_darken(LV_PALETTE_GREY, 4), 0);
	// lv_obj_set_style_opa(delayArea, 160,0);
	lv_obj_set_style_bg_opa(delayArea, 160, 0);
	lv_obj_set_style_border_opa(delayArea, 160, 0);
	lv_obj_set_pos(delayArea, 20, 80);
	lv_obj_set_size(delayArea, trigAreaWidth - 40, 130);
	lv_obj_set_style_radius(delayArea, 16, 0);

	lv_obj_t * reverbArea = lv_obj_create(scr_effects);
	lv_obj_add_style(reverbArea, &trigArea_style, 0);
	lv_obj_remove_flag(reverbArea, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CHECKABLE | LV_OBJ_FLAG_CLICKABLE);
	lv_obj_set_style_bg_color(reverbArea, lv_palette_darken(LV_PALETTE_GREY, 4), 0);
	// lv_obj_set_style_opa(reverbArea, 160,0);
	lv_obj_set_style_bg_opa(reverbArea, 160, 0);
	lv_obj_set_style_border_opa(reverbArea, 160, 0);
	lv_obj_set_pos(reverbArea, 20, 220);
	lv_obj_set_size(reverbArea, trigAreaWidth - 40, 130);
	lv_obj_set_style_radius(reverbArea, 16, 0);


	/*Create parameter dials*/
	delay_time_arc = lv_arc_create(scr_effects);
	lv_obj_set_size(delay_time_arc, 110, 110);
	lv_obj_set_pos(delay_time_arc, 260, 95);
	lv_arc_set_min_value(delay_time_arc, 0);
	lv_arc_set_max_value(delay_time_arc, 127);
	lv_arc_set_value(delay_time_arc, 63);
	lv_obj_add_style(delay_time_arc, &style_arc_bg, LV_PART_MAIN);
	lv_obj_add_style(delay_time_arc, &style_arc_indicator, LV_PART_INDICATOR);
	lv_obj_remove_style(delay_time_arc, NULL, LV_PART_KNOB);
	lv_obj_t * delay_time_label = lv_label_create(delay_time_arc);
	lv_obj_set_align(delay_time_label, LV_ALIGN_CENTER);
	lv_label_set_text(delay_time_label, "time");
	lv_obj_set_style_text_color(delay_time_label, lv_palette_lighten(LV_PALETTE_GREY, 2),0);

	delay_fbk_arc = lv_arc_create(scr_effects);
	lv_obj_set_size(delay_fbk_arc, 110, 110);
	lv_obj_set_pos(delay_fbk_arc, 445, 95);
	lv_arc_set_min_value(delay_fbk_arc, 0);
	lv_arc_set_max_value(delay_fbk_arc, 127);
	lv_arc_set_value(delay_fbk_arc, 63);
	lv_obj_add_style(delay_fbk_arc, &style_arc_bg, LV_PART_MAIN);
	lv_obj_add_style(delay_fbk_arc, &style_arc_indicator, LV_PART_INDICATOR);
	lv_obj_remove_style(delay_fbk_arc, NULL, LV_PART_KNOB);
	lv_obj_t * delay_fbk_label = lv_label_create(delay_fbk_arc);
	lv_obj_set_align(delay_fbk_label, LV_ALIGN_CENTER);
	lv_label_set_text(delay_fbk_label, "feedback");
	lv_obj_set_style_text_color(delay_fbk_label, lv_palette_lighten(LV_PALETTE_GREY, 2),0);

	delay_drywet_arc = lv_arc_create(scr_effects);
	lv_obj_set_size(delay_drywet_arc, 110, 110);
	lv_obj_set_pos(delay_drywet_arc, 630, 95);
	lv_arc_set_min_value(delay_drywet_arc, 0);
	lv_arc_set_max_value(delay_drywet_arc, 127);
	lv_arc_set_value(delay_drywet_arc, 63);
	lv_obj_add_style(delay_drywet_arc, &style_arc_bg, LV_PART_MAIN);
	lv_obj_add_style(delay_drywet_arc, &style_arc_indicator, LV_PART_INDICATOR);
	lv_obj_remove_style(delay_drywet_arc, NULL, LV_PART_KNOB);
	lv_obj_t * delay_drywet_label = lv_label_create(delay_drywet_arc);
	lv_obj_set_align(delay_drywet_label, LV_ALIGN_CENTER);
	lv_label_set_text(delay_drywet_label, "dry/wet");
	lv_obj_set_style_text_color(delay_drywet_label, lv_palette_lighten(LV_PALETTE_GREY, 2),0);

	rvb_time_arc = lv_arc_create(scr_effects);
	lv_obj_set_size(rvb_time_arc, 110, 110);
	lv_obj_set_pos(rvb_time_arc, 260, 235);
	lv_arc_set_min_value(rvb_time_arc, 0);
	lv_arc_set_max_value(rvb_time_arc, 127);
	lv_arc_set_value(rvb_time_arc, 63);
	lv_obj_add_style(rvb_time_arc, &style_arc_bg, LV_PART_MAIN);
	lv_obj_add_style(rvb_time_arc, &style_arc_indicator, LV_PART_INDICATOR);
	lv_obj_remove_style(rvb_time_arc, NULL, LV_PART_KNOB);
	lv_obj_t * rvb_time_label = lv_label_create(rvb_time_arc);
	lv_obj_set_align(rvb_time_label, LV_ALIGN_CENTER);
	lv_label_set_text(rvb_time_label, "time");
	lv_obj_set_style_text_color(rvb_time_label, lv_palette_lighten(LV_PALETTE_GREY, 2),0);

	rvb_fbk_arc = lv_arc_create(scr_effects);
	lv_obj_set_size(rvb_fbk_arc, 110, 110);
	lv_obj_set_pos(rvb_fbk_arc, 445, 235);
	lv_arc_set_min_value(rvb_fbk_arc, 0);
	lv_arc_set_max_value(rvb_fbk_arc, 127);
	lv_arc_set_value(rvb_fbk_arc, 63);
	lv_obj_add_style(rvb_fbk_arc, &style_arc_bg, LV_PART_MAIN);
	lv_obj_add_style(rvb_fbk_arc, &style_arc_indicator, LV_PART_INDICATOR);
	lv_obj_remove_style(rvb_fbk_arc, NULL, LV_PART_KNOB);
	lv_obj_t * rvb_fbk_label = lv_label_create(rvb_fbk_arc);
	lv_obj_set_align(rvb_fbk_label, LV_ALIGN_CENTER);
	lv_label_set_text(rvb_fbk_label, "feedback");
	lv_obj_set_style_text_color(rvb_fbk_label, lv_palette_lighten(LV_PALETTE_GREY, 2),0);

	rvb_drywet_arc = lv_arc_create(scr_effects);
	lv_obj_set_size(rvb_drywet_arc, 110, 110);
	lv_obj_set_pos(rvb_drywet_arc, 630, 235);
	lv_arc_set_min_value(rvb_drywet_arc, 0);
	lv_arc_set_max_value(rvb_drywet_arc, 127);
	lv_arc_set_value(rvb_drywet_arc, 63);
	lv_obj_add_style(rvb_drywet_arc, &style_arc_bg, LV_PART_MAIN);
	lv_obj_add_style(rvb_drywet_arc, &style_arc_indicator, LV_PART_INDICATOR);
	lv_obj_remove_style(rvb_drywet_arc, NULL, LV_PART_KNOB);
	lv_obj_t * rvb_drywet_label = lv_label_create(rvb_drywet_arc);
	lv_obj_set_align(rvb_drywet_label, LV_ALIGN_CENTER);
	lv_label_set_text(rvb_drywet_label, "amount");
	lv_obj_set_style_text_color(rvb_drywet_label, lv_palette_lighten(LV_PALETTE_GREY, 2),0);

	// add labels
	lv_obj_t * delay_label = lv_label_create(scr_effects);
	lv_obj_align_to(delay_label, delay_time_arc,LV_ALIGN_CENTER, -220, -16);
	lv_obj_set_style_text_font(delay_label, &lv_font_montserrat_32, 0);
	lv_label_set_text(delay_label, "DELAY");
	lv_obj_set_style_text_color(delay_label, lv_palette_darken(LV_PALETTE_GREY, 1),0);

	lv_obj_t * reverb_label = lv_label_create(scr_effects);
	lv_obj_align_to(reverb_label, rvb_time_arc, LV_ALIGN_CENTER, -220, -16);
	lv_obj_set_style_text_font(reverb_label, &lv_font_montserrat_32, 0);
	lv_label_set_text(reverb_label, "REVERB");
	lv_obj_set_style_text_color(reverb_label, lv_palette_darken(LV_PALETTE_GREY, 1),0);


	// add events to dials
	lv_obj_add_event_cb(delay_time_arc, delay_time_event_cb, LV_EVENT_VALUE_CHANGED, lv_arc_get_value);
	lv_obj_add_event_cb(delay_fbk_arc, delay_fbk_event_cb, LV_EVENT_VALUE_CHANGED, lv_arc_get_value);
	lv_obj_add_event_cb(delay_drywet_arc, delay_drywet_event_cb, LV_EVENT_VALUE_CHANGED, lv_arc_get_value);
	lv_obj_add_event_cb(rvb_time_arc, rvb_time_event_cb, LV_EVENT_VALUE_CHANGED, lv_arc_get_value);
	lv_obj_add_event_cb(rvb_fbk_arc, rvb_fbk_event_cb, LV_EVENT_VALUE_CHANGED, lv_arc_get_value);
	lv_obj_add_event_cb(rvb_drywet_arc, rvb_amount_event_cb, LV_EVENT_VALUE_CHANGED, lv_arc_get_value);
}

static void GUI_settingsScreen()
{
	scr_settings = lv_obj_create(NULL);

	tabview_settings = lv_tabview_create(scr_settings);
	create_tabview(tabview_settings);


	volume_arc = lv_arc_create(scr_settings);
	lv_obj_set_size(volume_arc, 160, 160);
	lv_obj_align(volume_arc, LV_ALIGN_LEFT_MID, 60, TABRHEIGHT / 2);   // left, centred in the area below the tab bar
	lv_arc_set_min_value(volume_arc, 0);
	lv_arc_set_max_value(volume_arc, 100);
	lv_arc_set_value(volume_arc, 80);
	lv_obj_add_style(volume_arc, &style_arc_bg, LV_PART_MAIN);
	lv_obj_add_style(volume_arc, &style_arc_indicator, LV_PART_INDICATOR);
	lv_obj_remove_style(volume_arc, NULL, LV_PART_KNOB);

	lv_obj_t * volume_label = lv_label_create(volume_arc);
	lv_obj_set_style_text_font(volume_label, &lv_font_montserrat_20, 0);
	lv_obj_set_align(volume_label, LV_ALIGN_CENTER);
	lv_label_set_text(volume_label, "volume");
	lv_obj_set_style_text_color(volume_label, lv_palette_lighten(LV_PALETTE_GREY, 2),0);

	lv_obj_add_event_cb(volume_arc, volume_event_cb, LV_EVENT_VALUE_CHANGED, lv_arc_get_value);

	/* stereo spread: 0 = all partials centred (mono), 100 = partials alternately left / right, full width */
	spread_slider = lv_slider_create(scr_settings);
	lv_obj_set_size(spread_slider, 280, 12);
	lv_obj_align(spread_slider, LV_ALIGN_LEFT_MID, 380, TABRHEIGHT / 2 - 90);  // upper row, 90 px above the volume arc's centre
	lv_slider_set_range(spread_slider, 0, 100);
	lv_slider_set_value(spread_slider, 0, LV_ANIM_OFF);
	lv_obj_set_ext_click_area(spread_slider, 14);
	lv_obj_set_style_bg_color(spread_slider, lv_palette_darken(LV_PALETTE_GREY, 3), LV_PART_MAIN);
	lv_obj_set_style_bg_color(spread_slider, lv_palette_main(LV_PALETTE_LIGHT_BLUE), LV_PART_INDICATOR);
	lv_obj_set_style_bg_color(spread_slider, lv_palette_lighten(LV_PALETTE_GREY, 1), LV_PART_KNOB);
	lv_obj_add_event_cb(spread_slider, spread_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

	lv_obj_t * spread_mono_label = lv_label_create(scr_settings);
	lv_label_set_text(spread_mono_label, "mono");
	lv_obj_set_style_text_font(spread_mono_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(spread_mono_label, lv_palette_darken(LV_PALETTE_GREY, 1), 0);
	lv_obj_align_to(spread_mono_label, spread_slider, LV_ALIGN_OUT_LEFT_MID, -14, 0);

	lv_obj_t * spread_wide_label = lv_label_create(scr_settings);
	lv_label_set_text(spread_wide_label, "wide");
	lv_obj_set_style_text_font(spread_wide_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(spread_wide_label, lv_palette_darken(LV_PALETTE_GREY, 1), 0);
	lv_obj_align_to(spread_wide_label, spread_slider, LV_ALIGN_OUT_RIGHT_MID, 14, 0);

	lv_obj_t * spread_label = lv_label_create(scr_settings);
	lv_label_set_text(spread_label, "spread");
	lv_obj_set_style_text_font(spread_label, &lv_font_montserrat_20, 0);
	lv_obj_set_style_text_color(spread_label, lv_palette_lighten(LV_PALETTE_GREY, 2), 0);
	lv_obj_align_to(spread_label, spread_slider, LV_ALIGN_OUT_TOP_MID, 0, -16);      // centred, 16 px above the slider

	/* pan motion: 0 = still, then 0.02 .. 2 Hz (exponential); the partials turn around their positions */
	motion_slider = lv_slider_create(scr_settings);
	lv_obj_set_size(motion_slider, 280, 12);
	lv_obj_align(motion_slider, LV_ALIGN_LEFT_MID, 380, TABRHEIGHT / 2);       // middle row, level with the arc's centre
	lv_slider_set_range(motion_slider, 0, 100);
	lv_slider_set_value(motion_slider, 0, LV_ANIM_OFF);
	lv_obj_set_ext_click_area(motion_slider, 14);
	lv_obj_set_style_bg_color(motion_slider, lv_palette_darken(LV_PALETTE_GREY, 3), LV_PART_MAIN);
	lv_obj_set_style_bg_color(motion_slider, lv_palette_main(LV_PALETTE_LIGHT_BLUE), LV_PART_INDICATOR);
	lv_obj_set_style_bg_color(motion_slider, lv_palette_lighten(LV_PALETTE_GREY, 1), LV_PART_KNOB);
	lv_obj_add_event_cb(motion_slider, motion_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

	lv_obj_t * motion_still_label = lv_label_create(scr_settings);
	lv_label_set_text(motion_still_label, "still");
	lv_obj_set_style_text_font(motion_still_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(motion_still_label, lv_palette_darken(LV_PALETTE_GREY, 1), 0);
	lv_obj_align_to(motion_still_label, motion_slider, LV_ALIGN_OUT_LEFT_MID, -14, 0);

	lv_obj_t * motion_fast_label = lv_label_create(scr_settings);
	lv_label_set_text(motion_fast_label, "fast");
	lv_obj_set_style_text_font(motion_fast_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(motion_fast_label, lv_palette_darken(LV_PALETTE_GREY, 1), 0);
	lv_obj_align_to(motion_fast_label, motion_slider, LV_ALIGN_OUT_RIGHT_MID, 14, 0);

	lv_obj_t * motion_label = lv_label_create(scr_settings);
	lv_label_set_text(motion_label, "motion");
	lv_obj_set_style_text_font(motion_label, &lv_font_montserrat_20, 0);
	lv_obj_set_style_text_color(motion_label, lv_palette_lighten(LV_PALETTE_GREY, 2), 0);
	lv_obj_align_to(motion_label, motion_slider, LV_ALIGN_OUT_TOP_MID, 0, -16);      // centred, 16 px above the slider

	/* pitch bend range for MIDI: +-1 .. +-12 semitones */
	lv_obj_t * bend_slider = lv_slider_create(scr_settings);
	lv_obj_set_size(bend_slider, 280, 12);
	lv_obj_align(bend_slider, LV_ALIGN_LEFT_MID, 380, TABRHEIGHT / 2 + 90);   // lower row
	lv_slider_set_range(bend_slider, 1, 12);
	lv_slider_set_value(bend_slider, 2, LV_ANIM_OFF);                        // the MIDI default, +-2
	lv_obj_set_ext_click_area(bend_slider, 14);
	lv_obj_set_style_bg_color(bend_slider, lv_palette_darken(LV_PALETTE_GREY, 3), LV_PART_MAIN);
	lv_obj_set_style_bg_color(bend_slider, lv_palette_main(LV_PALETTE_LIGHT_BLUE), LV_PART_INDICATOR);
	lv_obj_set_style_bg_color(bend_slider, lv_palette_lighten(LV_PALETTE_GREY, 1), LV_PART_KNOB);
	lv_obj_add_event_cb(bend_slider, bend_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

	lv_obj_t * bend_min_label = lv_label_create(scr_settings);
	lv_label_set_text(bend_min_label, "1");
	lv_obj_set_style_text_font(bend_min_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(bend_min_label, lv_palette_darken(LV_PALETTE_GREY, 1), 0);
	lv_obj_align_to(bend_min_label, bend_slider, LV_ALIGN_OUT_LEFT_MID, -14, 0);

	lv_obj_t * bend_max_label = lv_label_create(scr_settings);
	lv_label_set_text(bend_max_label, "12");
	lv_obj_set_style_text_font(bend_max_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(bend_max_label, lv_palette_darken(LV_PALETTE_GREY, 1), 0);
	lv_obj_align_to(bend_max_label, bend_slider, LV_ALIGN_OUT_RIGHT_MID, 14, 0);

	bend_label = lv_label_create(scr_settings);
	lv_label_set_text(bend_label, "bend +/-2");
	lv_obj_set_style_text_font(bend_label, &lv_font_montserrat_20, 0);
	lv_obj_set_style_text_color(bend_label, lv_palette_lighten(LV_PALETTE_GREY, 2), 0);
	lv_obj_align_to(bend_label, bend_slider, LV_ALIGN_OUT_TOP_MID, 0, -16);          // centred, 16 px above the slider


	/* oscilloscope on / off, under the volume arc */
	lv_obj_t * scope_switch = lv_switch_create(scr_settings);
	lv_obj_set_size(scope_switch, 56, 28);
	lv_obj_align_to(scope_switch, volume_arc, LV_ALIGN_OUT_BOTTOM_MID, 30, 24);
	lv_obj_set_style_bg_color(scope_switch, lv_palette_darken(LV_PALETTE_GREY, 3), LV_PART_MAIN);
	lv_obj_set_style_bg_color(scope_switch, lv_palette_main(LV_PALETTE_LIGHT_BLUE), LV_PART_INDICATOR | LV_STATE_CHECKED);
	lv_obj_add_event_cb(scope_switch, scope_switch_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

	lv_obj_t * scope_label = lv_label_create(scr_settings);
	lv_label_set_text(scope_label, "scope");
	lv_obj_set_style_text_font(scope_label, &lv_font_montserrat_20, 0);
	lv_obj_set_style_text_color(scope_label, lv_palette_lighten(LV_PALETTE_GREY, 2), 0);
	lv_obj_align_to(scope_label, scope_switch, LV_ALIGN_OUT_LEFT_MID, -14, 0);
}


/** Tab indices, in the order of create_tabview() */
enum { TAB_MAIN = 0, TAB_TIMBRE, TAB_LFO, TAB_EFFECTS, TAB_SETTINGS };

/* main tab: preset A/B row */
static void show_main_controls(bool show)
{
	lv_obj_set_flag(spectrum_a_label, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(spectrum_b_label, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(spectrum_a, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(spectrum_b, LV_OBJ_FLAG_HIDDEN, !show);
}

/* timbre tab: material (and later tilt) */
static void show_timbre_controls(bool show)
{
	lv_obj_set_flag(material_slider, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(material_label, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(material_glass_label, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(material_wood_label, LV_OBJ_FLAG_HIDDEN, !show);

	lv_obj_set_flag(tilt_slider, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(tilt_label, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(tilt_dark_label, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(tilt_bright_label, LV_OBJ_FLAG_HIDDEN, !show);

	lv_obj_set_flag(strike_slider, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(strike_label, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(strike_off_label, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(strike_middle_label, LV_OBJ_FLAG_HIDDEN, !show);
}

/* lfo tab: the three arcs and their labels */
static void show_lfo_controls(bool show)
{
	lv_obj_set_flag(lfo_speed_arc, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(lfo_amp_arc, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(lfo_phase_arc, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(lfo_speed_label, LV_OBJ_FLAG_HIDDEN, !show);
	lv_obj_set_flag(lfo_phase_label, LV_OBJ_FLAG_HIDDEN, !show);
}

/* trigger area on scr_main: full height on the main tab, small on timbre and lfo */
static void set_trigger_area_height(int32_t height)
{
	trigAreaHeight = height;
	trigAreaTop = 480 - trigAreaHeight;
	lv_obj_set_y(trigArea, trigAreaTop);
	lv_obj_set_height(trigArea, trigAreaHeight);
}

static void tabview_event_cb(lv_event_t * event)
{
	lv_obj_t * tabview = lv_event_get_target_obj(event);

	active_tab = lv_tabview_get_tab_active(tabview);

	switch ( active_tab )
	{
	default:
	case TAB_MAIN:      // scr_main: presets, full trigger area
		lv_screen_load(scr_main);
		set_trigger_area_height(TRIGGERAREAHEIGHT);
		show_main_controls(true);
		show_timbre_controls(false);
		show_lfo_controls(false);
		break;
	case TAB_TIMBRE:    // scr_main: timbre controls, small trigger area
		lv_screen_load(scr_main);
		set_trigger_area_height(TRIGGERAREAHEIGHT_SMALL);
		show_main_controls(false);
		show_timbre_controls(true);
		show_lfo_controls(false);
		break;
	case TAB_LFO:       // scr_main: lfo arcs, small trigger area
		lv_screen_load(scr_main);
		set_trigger_area_height(TRIGGERAREAHEIGHT_SMALL);
		show_main_controls(false);
		show_timbre_controls(false);
		show_lfo_controls(true);
		break;
	case TAB_EFFECTS:   // own screen, own (small) trigger area
		lv_screen_load(scr_effects);
		trigAreaHeight = TRIGGERAREAHEIGHT_SMALL;
		trigAreaTop = 480 - trigAreaHeight;
		break;
	case TAB_SETTINGS:  // own screen, no trigger area
		lv_screen_load(scr_settings);
		break;
	}

	// keep the tab bars of all screens in step
	lv_tabview_set_active(tabview_main, active_tab, LV_ANIM_OFF);
	lv_tabview_set_active(tabview_effects, active_tab, LV_ANIM_OFF);
	lv_tabview_set_active(tabview_settings, active_tab, LV_ANIM_OFF);
}



static void spectrum_a_event_cb(lv_event_t * event)
{
	lv_obj_t * dropdown = lv_event_get_target_obj(event);
	uint8_t selection = lv_dropdown_get_selected(dropdown);

	switch ( selection )
	{
	default:
	case Bell1:
		spectrum_load(&spectrum, Bell1Partials, ExpAmp, LEFT_SPECTRUM);
		filterbank_spectrumLoad(&filterbank, &spectrum);
		break;
	case Bell2:
		spectrum_load(&spectrum, Bell2Partials, ExpAmp, LEFT_SPECTRUM);
		filterbank_spectrumLoad(&filterbank, &spectrum);
		break;
	case Gong:
		spectrum_load(&spectrum, GongPartials, ExpAmp, LEFT_SPECTRUM);
		filterbank_spectrumLoad(&filterbank, &spectrum);
		break;
	case Chord:
		spectrum_load(&spectrum, ChordPartials, RampAmp, LEFT_SPECTRUM);
		filterbank_spectrumLoad(&filterbank, &spectrum);
		break;
	case Saw:
		spectrum_load(&spectrum, SawPartials, SawAmp, LEFT_SPECTRUM);
		filterbank_spectrumLoad(&filterbank, &spectrum);
		break;
	case Square:
		spectrum_load(&spectrum, SquarePartials, SquareAmp, LEFT_SPECTRUM);
		filterbank_spectrumLoad(&filterbank, &spectrum);
		break;
	case CB808:
		spectrum_load(&spectrum, CB808Partials, RampAmp, LEFT_SPECTRUM);
		filterbank_spectrumLoad(&filterbank, &spectrum);
		break;
	}
}

static void spectrum_b_event_cb(lv_event_t * event)
{
	lv_obj_t * dropdown = lv_event_get_target_obj(event);
	uint8_t selection = lv_dropdown_get_selected(dropdown);

	switch ( selection )
	{
	default:
	case Bell1:
		spectrum_load(&spectrum, Bell1Partials, ExpAmp, RIGHT_SPECTRUM);
		filterbank_spectrumLoad(&filterbank, &spectrum);
		break;
	case Bell2:
		spectrum_load(&spectrum, Bell2Partials, ExpAmp, RIGHT_SPECTRUM);
		filterbank_spectrumLoad(&filterbank, &spectrum);
		break;
	case Gong:
		spectrum_load(&spectrum, GongPartials, ExpAmp, RIGHT_SPECTRUM);
		filterbank_spectrumLoad(&filterbank, &spectrum);
		break;
	case Chord:
		spectrum_load(&spectrum, ChordPartials, RampAmp, RIGHT_SPECTRUM);
		filterbank_spectrumLoad(&filterbank, &spectrum);
		break;
	case Saw:
		spectrum_load(&spectrum, SawPartials, SawAmp, RIGHT_SPECTRUM);
		filterbank_spectrumLoad(&filterbank, &spectrum);
		break;
	case Square:
		spectrum_load(&spectrum, SquarePartials, SquareAmp, RIGHT_SPECTRUM);
		filterbank_spectrumLoad(&filterbank, &spectrum);
		break;
	case CB808:
		spectrum_load(&spectrum, CB808Partials, RampAmp, RIGHT_SPECTRUM);
		filterbank_spectrumLoad(&filterbank, &spectrum);
		break;
	}
}


static void lfo_speed_event_cb(lv_event_t * event)
{
	lv_obj_t * arc = lv_event_get_target_obj(event);
	float value = lv_arc_get_value(arc);

	value /= 127.0f;

	lfo_speed = expf(10.0f * value - 2); // range of speed between ~0.1Hz and ~3kHz
	lv_label_set_text_fmt(lfo_speed_label, "%.02f Hz", lfo_speed);
}


static void lfo_amp_event_cb(lv_event_t * event)
{
	lv_obj_t * arc = lv_event_get_target_obj(event);
	float value = lv_arc_get_value(arc);

	value /= 127.0f;

	lfo_amp = value; // range between 0. and 1.
}

static void lfo_phase_event_cb(lv_event_t * event)
{
	lv_obj_t * arc = lv_event_get_target_obj(event);
	float value = lv_arc_get_value(arc);

	value *= 0.0625f;

	lfo_phaseShift = value; // range between 0. and 1. in 1/16 steps
	lv_label_set_text_fmt(lfo_phase_label, "%d/16", (int)lv_arc_get_value(arc));
}



static void delay_time_event_cb(lv_event_t * event)
{
	lv_obj_t * arc = lv_event_get_target_obj(event);
	float value = lv_arc_get_value(arc);

	// value /= 127.0f;
	delay_time = scale(0.0f, 127.0f, 300, 32767, value);

	// delay_time = (uint32_t)(value * 32767.0f);

}


static void delay_fbk_event_cb(lv_event_t * event)
{
	lv_obj_t * arc = lv_event_get_target_obj(event);
	float value = lv_arc_get_value(arc);

	value /= 127.0f;

	delay_feedback = value;
}


static void delay_drywet_event_cb(lv_event_t * event)
{
	lv_obj_t * arc = lv_event_get_target_obj(event);
	float value = lv_arc_get_value(arc);

	value /= 127.0f;

	delay_wet = value;
}


static void rvb_time_event_cb(lv_event_t * event)
{
	lv_obj_t * arc = lv_event_get_target_obj(event);
	float value = lv_arc_get_value(arc);

	value /= 127.0f;

	reverb_time = value;
}

static void rvb_fbk_event_cb(lv_event_t * event)
{
	lv_obj_t * arc = lv_event_get_target_obj(event);

	float value = lv_arc_get_value(arc);

	value /= 127.0f;

	reverb_feedback = value;
}

static void rvb_amount_event_cb(lv_event_t * event)
{
	lv_obj_t * arc = lv_event_get_target_obj(event);

	float value = lv_arc_get_value(arc);

	value /= 127.0f;

	reverb_amount = value;
}


static void volume_event_cb(lv_event_t * event)
{
	lv_obj_t * arc = lv_event_get_target_obj(event);
	float value = lv_arc_get_value(arc);

	BSP_AUDIO_OUT_SetVolume(value);

}


static void material_event_cb(lv_event_t * event)
{
	lv_obj_t * slider = lv_event_get_target_obj(event);
	materialTarget = (float)lv_slider_get_value(slider) / 100.0f;   // -1 (glass) .. +1 (wood): the audio side smooths it
}

static void tilt_event_cb(lv_event_t * event)
{
	lv_obj_t * slider = lv_event_get_target_obj(event);
	const int32_t v = lv_slider_get_value(slider);          // -100 (dark) .. +100 (bright)
	// left half: 0 .. +1 (strike-normalised, dark); right half: 0 .. -0.5 (brighter, limited: highs get loud)
	tiltTarget = (v < 0) ? (float)(-v) / 100.0f : (float)(-v) / 200.0f;
}

static void strike_event_cb(lv_event_t * event)
{
	lv_obj_t * slider = lv_event_get_target_obj(event);
	const int32_t v = lv_slider_get_value(slider);          // 0 = off, 1 .. 100 = edge .. middle
	if (v == 0)
	{
		strikeDepthTarget = 0.0f;                           // off: the position stays, the weighting fades out
	}
	else
	{
		strikeDepthTarget = 1.0f;
		strikePosTarget = 0.03f + 0.47f * (float)(v - 1) / 99.0f;  // 0.03 (near the edge) .. 0.5 (middle)
	}
}

static void spread_event_cb(lv_event_t * event)
{
	lv_obj_t * slider = lv_event_get_target_obj(event);
	spreadTarget = (float)lv_slider_get_value(slider) / 100.0f;    // 0 (mono) .. 1 (full width)
}

static void motion_event_cb(lv_event_t * event)
{
	lv_obj_t * slider = lv_event_get_target_obj(event);
	const int32_t v = lv_slider_get_value(slider);                  // 0 .. 100
	// 0 = still; 1 .. 100 -> 0.02 .. 2 Hz, exponential (equal steps = equal speed ratios)
	panRateTarget = (v == 0) ? 0.0f : 0.02f * powf(100.0f, (float)v / 100.0f);
}

static void bend_event_cb(lv_event_t * event)
{
	lv_obj_t * slider = lv_event_get_target_obj(event);
	const int32_t v = lv_slider_get_value(slider);                  // 1 .. 12 semitones
	USB_MIDI_SetBendRange((int)v);
	lv_label_set_text_fmt(bend_label, "bend +/-%d", (int)v);
	lv_obj_align_to(bend_label, slider, LV_ALIGN_OUT_TOP_MID, 0, -16);   // re-centre: "+/-12" is wider
}

static void scope_switch_event_cb(lv_event_t * event)
{
	lv_obj_t * sw = lv_event_get_target_obj(event);
	GUI_setScope(lv_obj_has_state(sw, LV_STATE_CHECKED));
}


/************* MIDI control changes ************/

/**
 * Move a slider or arc to a MIDI value and run its own callback, as if the user had moved it:
 * the parameter, any label and the screen all follow, through the same code as a touch.
 * Symmetric ranges (-max .. +max) have their centre at MIDI value 64.
 */
static void set_widget_from_midi(lv_obj_t * obj, uint8_t value)
{
	if (obj == NULL)
		return;

	const bool is_arc = lv_obj_check_type(obj, &lv_arc_class);
	const int32_t min = is_arc ? lv_arc_get_min_value(obj) : lv_slider_get_min_value(obj);
	const int32_t max = is_arc ? lv_arc_get_max_value(obj) : lv_slider_get_max_value(obj);

	int32_t v;
	if (min == -max)
		v = ((int32_t)value - 64) * max / 63;                   // 0 -> -max, 64 -> 0, 127 -> +max
	else
		v = min + ((max - min) * (int32_t)value + 63) / 127;    // 0 -> min, 127 -> max, rounded
	v = (v < min) ? min : (v > max) ? max : v;

	if (is_arc)
		lv_arc_set_value(obj, v);
	else
		lv_slider_set_value(obj, v, LV_ANIM_OFF);

	lv_obj_send_event(obj, LV_EVENT_VALUE_CHANGED, NULL);      // runs the control's own callback
}

void GUI_setControl(gui_control_t control, uint8_t value)
{
	switch (control)
	{
		case GUI_CTRL_MORPH:
		{
			// no widget: the same as a finger in the partials area
			const float xfade = (float)value / 127.0f;
			spectrum_xfade(&spectrum, xfade);
			filterbank_spectrumLoad(&filterbank, &spectrum);
			GUI_refreshMorphCursor(xfade);
			break;
		}
		case GUI_CTRL_DECAY:
			// no widget: the same range as the height of a tap in the trigger area (5 short .. 10 long)
			filterbank.decay = 5.0f + 5.0f * (float)value / 127.0f;
			break;

		case GUI_CTRL_VOLUME:     set_widget_from_midi(volume_arc, value);      break;
		case GUI_CTRL_MATERIAL:   set_widget_from_midi(material_slider, value); break;
		case GUI_CTRL_TILT:       set_widget_from_midi(tilt_slider, value);     break;
		case GUI_CTRL_STRIKE:     set_widget_from_midi(strike_slider, value);   break;
		case GUI_CTRL_SPREAD:     set_widget_from_midi(spread_slider, value);   break;
		case GUI_CTRL_MOTION:     set_widget_from_midi(motion_slider, value);   break;
		case GUI_CTRL_LFO_SPEED:  set_widget_from_midi(lfo_speed_arc, value);   break;
		case GUI_CTRL_LFO_AMP:    set_widget_from_midi(lfo_amp_arc, value);     break;
		case GUI_CTRL_LFO_PHASE:  set_widget_from_midi(lfo_phase_arc, value);   break;
		case GUI_CTRL_DELAY_TIME: set_widget_from_midi(delay_time_arc, value);  break;
		case GUI_CTRL_DELAY_FBK:  set_widget_from_midi(delay_fbk_arc, value);   break;
		case GUI_CTRL_DELAY_WET:  set_widget_from_midi(delay_drywet_arc, value);break;
		case GUI_CTRL_RVB_TIME:   set_widget_from_midi(rvb_time_arc, value);    break;
		case GUI_CTRL_RVB_FBK:    set_widget_from_midi(rvb_fbk_arc, value);     break;
		case GUI_CTRL_RVB_AMOUNT: set_widget_from_midi(rvb_drywet_arc, value);  break;
		default: break;
	}
}


void GUI_selectSpectrum(uint8_t side, uint8_t index)
{
	lv_obj_t * dropdown = side ? spectrum_b : spectrum_a;
	if (dropdown == NULL || index >= lv_dropdown_get_option_count(dropdown))
		return;                                                 // no such spectrum: ignore

	lv_dropdown_set_selected(dropdown, index);
	lv_obj_send_event(dropdown, LV_EVENT_VALUE_CHANGED, NULL);  // runs the dropdown's own callback
}

/**
 * @brief Draw the morph position as an orange line growing from the left edge:
 *        0 % (preset A) = no line, 100 % (preset B) = full screen width
 * @param xfade morph position, 0..1
 */
void GUI_refreshMorphCursor(float xfade)
{
	const int32_t width = (int32_t)(clip(xfade, 0.0f, 1.0f) * 800.0f + 0.5f);
	lv_obj_set_width(morphCursor, width);
}



/** Expected squared amplitude of a band struck at frequency f, per unit band gain */
static float strikeLevel(float f)
{
	// noise lowpass response |H|^2 at f: (1 - a)^2 / (1 + a^2 - 2a cos(2 pi f / fs))
	const float a = NOISE_LP_A;
	const float lp2 = (1.0f - a) * (1.0f - a) / (1.0f + a * a - 2.0f * a * cosf(2.0f * 3.14159265f * f / FS));
	return STRIKE_K * f * f * lp2;
}

/** dB level (as a squared amplitude) to bar height, on the BAR_DB_TOP / BAR_DB_RANGE scale */
static int32_t levelToHeight(float level2)
{
	const float db = 10.0f * log10f(level2 + 1e-12f);
	const float h = fminf(fmaxf((db - BAR_DB_TOP) / BAR_DB_RANGE + 1.0f, 0.0f), 1.0f);
	return (int32_t)(maxPartialHeight * h);
}


void GUI_refreshPartials(lv_timer_t * timer)
{
	for (int i = 0; i < BANDS; i++)
	{
		// position: only shown if the bar fits within the partials area
		const int32_t x = (int32_t)((spectrum.freqRatios[i] - 1) * (partialsWidth / 12.0f) + PARTIALSAREA_X);
		const int32_t newX = (x < PARTIALSAREA_X + (int32_t)partialsWidth) ? x : -1;

		// outline: the level this partial is expected to reach on a strike, on the same dB scale as the fill
		const float f = freq.val * spectrum.freqRatios[i];
		const float w = filterbank.band_effgains[i] * ONEOVERBANDS;   // same weighting as the output, tilt included (LFO left out)
		const int32_t setH = (f < 0.45f * FS) ? levelToHeight(w * w * strikeLevel(f)) : 0;

		// fill: what is actually ringing now
		const int32_t levelH = levelToHeight(bandLevel[i]);

		// redraw only the bars that changed: their old column and their new one
		if (newX != barX[i] || setH != barSetH[i] || levelH != barLevelH[i])
		{
			invalidate_bar(barX[i]);
			barX[i] = newX;
			barSetH[i] = setH;
			barLevelH[i] = levelH;
			invalidate_bar(barX[i]);
		}
	}
}



static void create_tabview(lv_obj_t * tv)
{
/**************************** Draw tabs  ****************************/
	/*Create a Tab view object*/
	// lv_obj_t * tabview;
	uint32_t tab_count = 0;
	uint32_t i = 0;

	lv_obj_t * tabview = tv;

	lv_tabview_set_tab_bar_position(tabview, LV_DIR_TOP);
	lv_tabview_set_tab_bar_size(tabview, TABRHEIGHT);


	lv_obj_t * tab_buttons = lv_tabview_get_tab_bar(tabview);
	// lv_obj_set_style_bg_color(tab_buttons, lv_palette_main(LV_PALETTE_NONE), 0);
	lv_obj_set_style_text_color(tab_buttons, lv_palette_lighten(LV_PALETTE_GREY, 1), 0);


	// Add 5 tabs
	lv_obj_t * tab1 = lv_tabview_add_tab(tabview, "main");
	lv_obj_t * tab2 = lv_tabview_add_tab(tabview, "timbre");
	lv_obj_t * tab3 = lv_tabview_add_tab(tabview, "lfo");
	lv_obj_t * tab4 = lv_tabview_add_tab(tabview, "effects");
	lv_obj_t * tab5 = lv_tabview_add_tab(tabview, "settings");

	tab_count = lv_tabview_get_tab_count(tabview);

	for(i = 0; i < tab_count; i++) {
		lv_obj_t * button = lv_obj_get_child(tab_buttons, i);

		lv_obj_set_style_bg_color(button, lv_palette_main(LV_PALETTE_NONE), 0);
		lv_obj_set_style_bg_color(button, lv_palette_darken(LV_PALETTE_GREY, 4), LV_PART_MAIN | LV_STATE_CHECKED);
		lv_obj_set_style_text_color(button, lv_palette_lighten(LV_PALETTE_GREY, 5), LV_PART_MAIN | LV_STATE_CHECKED);
		lv_obj_set_style_border_side(button, LV_BORDER_SIDE_TOP, LV_PART_MAIN | LV_STATE_CHECKED);
		lv_obj_set_style_border_color(button, lv_palette_main(LV_PALETTE_ORANGE), LV_PART_MAIN | LV_STATE_CHECKED);
		lv_obj_set_style_border_width(button, 8, LV_PART_MAIN | LV_STATE_CHECKED);
	}

	// dark background on every tab page (the pages are the children of the tabview's content area)
	lv_obj_t * content = lv_tabview_get_content(tabview);
	for(i = 0; i < tab_count; i++) {
		lv_obj_set_style_bg_color(lv_obj_get_child(content, i), lv_palette_main(LV_PALETTE_NONE), 0);
	}

	lv_obj_remove_flag(lv_tabview_get_content(tabview), LV_OBJ_FLAG_SCROLLABLE);

	lv_obj_add_event_cb(tabview, tabview_event_cb, LV_EVENT_VALUE_CHANGED, lv_tabview_get_tab_active);
}
