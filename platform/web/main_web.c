/* LEADMATRIX Emscripten WebAssembly Bridge for Browser Simulator (FM-1_752) */
#include "lmx/engine.h"
#include "lmx/ui.h"
#include <stdint.h>
#include <string.h>

static lmx_engine_t g_eng;
static lmx_ui_t     g_ui;
static uint16_t     g_fb565[LMX_UI_W * LMX_UI_H];
static uint8_t      g_fb_rgba[LMX_UI_W * LMX_UI_H * 4u];

static void convert_fb565_to_rgba(void)
{
    for (uint32_t i = 0u; i < LMX_UI_W * LMX_UI_H; ++i) {
        uint16_t c = g_fb565[i];
        uint8_t r = (uint8_t)(((c >> 11) & 0x1Fu) * 255u / 31u);
        uint8_t g = (uint8_t)(((c >> 5)  & 0x3Fu) * 255u / 63u);
        uint8_t b = (uint8_t)(( c        & 0x1Fu) * 255u / 31u);
        g_fb_rgba[i * 4u + 0u] = r;
        g_fb_rgba[i * 4u + 1u] = g;
        g_fb_rgba[i * 4u + 2u] = b;
        g_fb_rgba[i * 4u + 3u] = 255u;
    }
}

void lmx_web_init(uint32_t sample_rate)
{
    lmx_engine_init(&g_eng, sample_rate ? sample_rate : 44100u);
    lmx_ui_init(&g_ui, g_fb565);
    lmx_ui_render(&g_ui, &g_eng);
    convert_fb565_to_rgba();
    lmx_gfx_clear_dirty(&g_ui.gfx);
}

void lmx_web_process(float *out_lr, uint32_t frames)
{
    lmx_engine_process(&g_eng, out_lr, frames);
}

void lmx_web_service(uint32_t dt_ms)
{
    lmx_ui_service(&g_ui, &g_eng, dt_ms);
}

void lmx_web_render(void)
{
    lmx_ui_render(&g_ui, &g_eng);
    if (g_ui.gfx.dirty) {
        convert_fb565_to_rgba();
        lmx_gfx_clear_dirty(&g_ui.gfx);
    }
}

uint8_t *lmx_web_fb_rgba(void) { return g_fb_rgba; }
void lmx_web_button(uint32_t btn, uint32_t pressed) { lmx_ui_on_button(&g_ui, &g_eng, (uint16_t)btn, pressed != 0u); }
void lmx_web_key(uint32_t key, uint32_t pressed) { lmx_ui_on_key(&g_ui, &g_eng, (uint16_t)key, pressed != 0u); }
void lmx_web_encoder(uint32_t enc, int32_t delta) { lmx_ui_on_encoder(&g_ui, &g_eng, (uint16_t)enc, (int16_t)delta); }
uint32_t lmx_web_btn_led(uint32_t btn) { return lmx_ui_btn_led(&g_ui, &g_eng, (uint16_t)btn); }
uint32_t lmx_web_key_led(uint32_t key) { return lmx_ui_key_led(&g_ui, &g_eng, (uint16_t)key); }

int main(void) { return 0; }
