/* Regression tests for the mouse window->canvas mapping.  The bug this guards
 * against: on a Retina MacBook the standalone mapping used window points while
 * the renderer scaled in output pixels and floored the scale to an integer for
 * the 320x200 game canvas, so clicks on the tiny navigation arrows never
 * landed.  renderer_map_point() is the shared inverse of the presentation
 * transform; these checks pin the cases the old math got wrong. */
#include "renderer.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static SDL_malloc_func original_malloc;
static size_t fail_allocation_size;
static unsigned failed_allocations;

static void *SDLCALL test_malloc(size_t size) {
    if (fail_allocation_size && size == fail_allocation_size) {
        fail_allocation_size = 0u;
        ++failed_allocations;
        return NULL;
    }
    return original_malloc(size);
}

static void test_present_allocation_failure(void) {
    SDL_calloc_func calloc_fn;
    SDL_realloc_func realloc_fn;
    SDL_free_func free_fn;
    SDL_GetOriginalMemoryFunctions(&original_malloc, &calloc_fn, &realloc_fn, &free_fn);
    assert(SDL_SetMemoryFunctions(test_malloc, calloc_fn, realloc_fn, free_fn));
    assert(SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy"));
    assert(SDL_Init(SDL_INIT_VIDEO));
    OpenCaptiveRenderer r = {0};
    r.window = SDL_CreateWindow("renderer test", 320, 200, SDL_WINDOW_HIDDEN);
    assert(r.window);
    r.renderer = SDL_CreateRenderer(r.window, "software");
    assert(r.renderer);
    static uint32_t pixels[320 * 200];
    r.canvas_width = 320; r.canvas_height = 200;
    r.texture_width = 960; r.texture_height = 600;
    r.hd_upscale = true; r.upscale_factor = 3;
    r.framebuffer = SDL_CreateTexture(r.renderer, SDL_PIXELFORMAT_ARGB8888,
                                      SDL_TEXTUREACCESS_STREAMING, 960, 600);
    assert(r.framebuffer);
    fail_allocation_size = 960u * 600u * sizeof(uint32_t);
    renderer_present(&r, pixels);
    assert(failed_allocations == 1u && fail_allocation_size == 0u);
    renderer_present(&r, pixels);
    assert(r.upscale_buffer && r.upscale_capacity == 960u * 600u);
    uint32_t *upscale_buffer = r.upscale_buffer;
    fail_allocation_size = 960u * 600u * sizeof(uint32_t);
    renderer_present(&r, pixels);
    assert(r.upscale_buffer == upscale_buffer && fail_allocation_size != 0u);
    fail_allocation_size = 0u;
    renderer_set_effects(&r, false, true, false, 50, 50, 50);
    renderer_present(&r, pixels);
    assert(r.effects_buffer && r.effects_capacity == 960u * 600u);
    uint32_t *effects_buffer = r.effects_buffer;
    renderer_present(&r, pixels);
    assert(r.effects_buffer == effects_buffer);
    renderer_set_effects(&r, false, false, false, 50, 50, 50);
    SDL_DestroyTexture(r.framebuffer);
    r.hd_upscale = false; r.widescreen = true;
    r.texture_width = 384; r.texture_height = 200;
    r.framebuffer = SDL_CreateTexture(r.renderer, SDL_PIXELFORMAT_ARGB8888,
                                      SDL_TEXTUREACCESS_STREAMING, 384, 200);
    assert(r.framebuffer);
    fail_allocation_size = 384u * 200u * sizeof(uint32_t);
    renderer_present(&r, pixels);
    assert(failed_allocations == 2u && fail_allocation_size == 0u);
    renderer_present(&r, pixels);
    assert(r.wide_buffer && r.wide_capacity == 384u * 200u);
    uint32_t *wide_buffer = r.wide_buffer;
    pixels[0] = 0xff123456u;
    pixels[319] = 0xffabcdefu;
    renderer_present(&r, pixels);
    assert(r.wide_buffer == wide_buffer);
    assert(r.wide_buffer[0] == pixels[0] && r.wide_buffer[383] == pixels[319]);
    pixels[0] = 0xff654321u;
    renderer_present(&r, pixels);
    assert(r.wide_buffer[0] == pixels[0]);
    renderer_shutdown(&r);
    assert(!r.upscale_buffer && !r.wide_buffer && !r.effects_buffer);
    SDL_Quit();
}

static int near(float a, float b) { return fabsf(a - b) < 0.5f; }

/* Retina, integer-scaled game canvas: 1280x800-point window, 2560x1600-pixel
 * output, 320x200 canvas == texture, integer scaling on.  A click at the canvas
 * centre (window point 640,400) must map to canvas (160,100), not drift by the
 * 2x HiDPI factor. */
static void test_retina_integer_scaled_game_canvas(void) {
    float cx = -1, cy = -1;
    bool ok = renderer_map_point(1280, 800, 2560, 1600, 320, 200, 320, 200,
                                 true, 640.0f, 400.0f, &cx, &cy);
    assert(ok);
    assert(near(cx, 160.0f) && near(cy, 100.0f));

    /* The up-arrow hit box (canvas x 218..236, y 65..83) must be reachable.
     * 1 canvas pixel == 8 output pixels == 4 window points here, so its centre
     * (227,74) sits at window point (227*4, 74*4) = (908,296). */
    ok = renderer_map_point(1280, 800, 2560, 1600, 320, 200, 320, 200,
                            true, 908.0f, 296.0f, &cx, &cy);
    assert(ok);
    assert(cx >= 218.0f && cx < 236.0f && cy >= 65.0f && cy < 83.0f);
    /* HD and native textures must occupy the same integer-sized canvas. */
    float native_x, native_y;
    assert(renderer_map_point(1360, 840, 1360, 840, 320, 200, 320, 200,
                              true, 440.0f, 316.0f, &native_x, &native_y));
    assert(renderer_map_point(1360, 840, 1360, 840, 960, 600, 320, 200,
                              true, 440.0f, 316.0f, &cx, &cy));
    assert(near(cx, native_x) && near(cy, native_y));
    assert(near(cx, 100.0f) && near(cy, 74.0f));
}

/* Non-integer window: 1000x700-point window, same in pixels (no HiDPI), 320x200
 * integer-scaled canvas.  Scale floors 700/200=3.5 -> 3, so the image is
 * 960x600 letterboxed at offset (20,50).  A click in the letterbox bar must be
 * rejected, and a click at the image's top-left must map to canvas (0,0). */
static void test_letterbox_integer_scale_offset(void) {
    float cx = -1, cy = -1;
    /* Top-left of the presented image is at window (20,50). */
    bool ok = renderer_map_point(1000, 700, 1000, 700, 320, 200, 320, 200,
                                 true, 20.0f, 50.0f, &cx, &cy);
    assert(ok);
    assert(near(cx, 0.0f) && near(cy, 0.0f));

    /* A point in the top letterbox bar (above y=50) is outside the image. */
    ok = renderer_map_point(1000, 700, 1000, 700, 320, 200, 320, 200,
                            true, 500.0f, 10.0f, &cx, &cy);
    assert(!ok);
}

/* The 960x600 launcher canvas is larger than 640x400, so integer flooring must
 * NOT apply even when integer_scaling is on: it fills the window fractionally.
 * A 1280x800 window has scale 1.333; the canvas centre maps to (480,300). */
static void test_launcher_canvas_not_floored(void) {
    float cx = -1, cy = -1;
    bool ok = renderer_map_point(1280, 800, 1280, 800, 960, 600, 960, 600,
                                 true, 640.0f, 400.0f, &cx, &cy);
    assert(ok);
    assert(near(cx, 480.0f) && near(cy, 300.0f));
}

/* Widescreen presentation stretches the canvas to the texture width.
 * Check off-centre controls as well as the centre on a HiDPI display. */
static void test_widescreen_texture_maps_to_canvas(void) {
    float cx = -1, cy = -1;
    bool ok = renderer_map_point(1536, 800, 3072, 1600, 384, 200, 320, 200,
                                 false, 768.0f, 400.0f, &cx, &cy);
    assert(ok && near(cx, 160.0f) && near(cy, 100.0f));
    ok = renderer_map_point(1536, 800, 3072, 1600, 384, 200, 320, 200,
                            false, 288.0f, 296.0f, &cx, &cy);
    assert(ok && near(cx, 60.0f) && near(cy, 74.0f));
    /* The 3x upload fits at 8x per canvas pixel. Widescreen stretches
     * horizontally to the full window, with 8x vertical scaling. */
    ok = renderer_map_point(1536, 800, 3072, 1600, 1152, 600, 320, 200,
                            true, 288.0f, 296.0f, &cx, &cy);
    assert(ok && near(cx, 60.0f) && near(cy, 74.0f));
    ok = renderer_map_point(1536, 800, 3072, 1600, 384, 200, 320, 200,
                            false, 768.0f, -1.0f, &cx, &cy);
    assert(!ok);
}

/* The actual Captive HD path uploads a 3x xBRZ framebuffer.  The navigation
 * controls remain in the original 320x200 coordinate system. */
static void test_hd_upscale_maps_to_canvas(void) {
    float cx = -1, cy = -1;
    bool ok = renderer_map_point(960, 600, 960, 600, 960, 600, 320, 200,
                                 true, 681.0f, 222.0f, &cx, &cy);
    assert(ok);
    assert(cx >= 218.0f && cx < 236.0f && cy >= 65.0f && cy < 83.0f);
}

static void test_crt_sampling_maps_visible_pixels(void) {
    float cx = -1, cy = -1;
    bool ok = renderer_map_point_with_curvature(320, 200, 320, 200,
        320, 200, 320, 200, false, true, 159.5f, 99.5f, &cx, &cy);
    assert(ok && near(cx, 159.5f) && near(cy, 99.5f));
    ok = renderer_map_point_with_curvature(320, 200, 320, 200,
        320, 200, 320, 200, false, true, 80.0f, 50.0f, &cx, &cy);
    assert(ok && cx < 80.0f && cy < 50.0f);
    assert(near(cx, 77.64f) && near(cy, 48.52f));
    /* The curved corner samples outside the source and is black. */
    ok = renderer_map_point_with_curvature(320, 200, 320, 200,
        320, 200, 320, 200, false, true, 0.0f, 0.0f, &cx, &cy);
    assert(!ok);
}

static void test_nonfinite_pointer_positions_are_rejected(void) {
    float x = 12.0f, y = 34.0f;
    const float invalid[] = {NAN, INFINITY, -INFINITY};
    for (unsigned i = 0u; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        assert(!renderer_map_point(640, 400, 640, 400, 320, 200, 320, 200,
                                   true, invalid[i], 100.0f, &x, &y));
        assert(!renderer_map_point_with_curvature(640, 400, 640, 400,
            320, 200, 320, 200, true, true, 100.0f, invalid[i], &x, &y));
        assert(x == 12.0f && y == 34.0f);
    }
}

int main(void) {
    test_retina_integer_scaled_game_canvas();
    test_letterbox_integer_scale_offset();
    test_launcher_canvas_not_floored();
    test_widescreen_texture_maps_to_canvas();
    test_hd_upscale_maps_to_canvas();
    test_crt_sampling_maps_visible_pixels();
    test_nonfinite_pointer_positions_are_rejected();
    test_present_allocation_failure();
    printf("All renderer_map tests passed\n");
    return 0;
}
