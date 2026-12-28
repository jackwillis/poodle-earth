// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// Exercise the real X11 adapter and server event queue. Only allocation outcomes are substituted.
#define main x11_program_main
// Compile the adapter itself so ConfigureNotify and allocation order cannot diverge from the app.
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include "../src/platform/x11/main.cpp"
#undef main
#include "check.hpp"
#include <new>

// Linker --wrap requires these exact symbol names.
// NOLINTNEXTLINE(bugprone-reserved-identifier)
extern "C" void* __real_malloc(std::size_t);
// NOLINTNEXTLINE(bugprone-reserved-identifier)
extern "C" XImage* __real_XCreateImage(Display*, Visual*, unsigned, int, int, char*, unsigned,
                                       unsigned, int, int);

namespace {
enum class Failure : std::uint8_t { Disabled, Pixels, Coverage, Image, ImageData };
Failure failure = Failure::Disabled;
unsigned array_attempts = 0;
const RefineRunner* retiring_runner = nullptr;
const void* retiring_pixels = nullptr;
XImage* retiring_image = nullptr;
unsigned retired_resources = 0;
bool retired_while_active = false;
bool inject = false, native_pending = false;
struct Allocation {
    void* pointer = nullptr;
};
std::array<Allocation, 128> arrays{};
struct Image {
    XImage* pointer = nullptr;
    int (*destroy)(XImage*) = nullptr;
};
std::array<Image, 8> images{};
unsigned live_arrays() {
    return static_cast<unsigned>(
        std::count_if(arrays.begin(), arrays.end(), [](auto a) { return a.pointer != nullptr; }));
}
unsigned live_images() {
    return static_cast<unsigned>(
        std::count_if(images.begin(), images.end(), [](auto a) { return a.pointer != nullptr; }));
}
void release_array(void* pointer) noexcept {
    if (retiring_runner && pointer == retiring_pixels) {
        ++retired_resources;
        retired_while_active |= retiring_runner->active();
    }
    for (auto& a : arrays)
        if (a.pointer == pointer)
            a = {};
    std::free(pointer);
}
int destroy_image(XImage* pointer) {
    if (retiring_runner && pointer == retiring_image) {
        ++retired_resources;
        retired_while_active |= retiring_runner->active();
    }
    for (auto& image : images) {
        if (image.pointer == pointer) {
            const auto destroy = image.destroy;
            image = {};
            return destroy(pointer);
        }
    }
    std::abort();
}
} // namespace

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    if (inject) {
        ++array_attempts;
        if ((failure == Failure::Pixels && array_attempts == 1) ||
            (failure == Failure::Coverage && array_attempts == 2))
            return nullptr;
    }
    void* pointer = __real_malloc(size == 0 ? 1 : size);
    if (pointer)
        for (auto& a : arrays)
            if (!a.pointer) {
                a.pointer = pointer;
                return pointer;
            }
    if (pointer)
        std::abort();
    return nullptr;
}
void operator delete[](void* pointer) noexcept {
    release_array(pointer);
}
void operator delete[](void* pointer, std::size_t) noexcept {
    release_array(pointer);
}
void operator delete[](void* pointer, const std::nothrow_t&) noexcept {
    release_array(pointer);
}

// NOLINTNEXTLINE(bugprone-reserved-identifier)
extern "C" void* __wrap_malloc(std::size_t size) {
    if (native_pending) {
        native_pending = false;
        if (inject && failure == Failure::ImageData)
            return nullptr;
    }
    return __real_malloc(size);
}
// NOLINTNEXTLINE(bugprone-reserved-identifier)
extern "C" XImage* __wrap_XCreateImage(Display* d, Visual* v, unsigned depth, int format,
                                       int offset, char* data, unsigned width, unsigned height,
                                       int pad, int stride) {
    if (inject && failure == Failure::Image)
        return nullptr;
    auto* result =
        __real_XCreateImage(d, v, depth, format, offset, data, width, height, pad, stride);
    if (result) {
        for (auto& image : images)
            if (!image.pointer) {
                image = {result, result->f.destroy_image};
                result->f.destroy_image = destroy_image;
                native_pending = true; // the adapter's next malloc is this image's pixel storage
                return result;
            }
        std::abort();
    }
    return result;
}

namespace {
struct ResizeTest {
    static Framebuffer& frame(App& app) {
        if (!app.fb_)
            std::abort();
        return *app.fb_;
    }
    static void drain(App& app) {
        XSync(app.dpy_, False);
        while (XPending(app.dpy_)) {
            XEvent event{};
            XNextEvent(app.dpy_, &event);
            CHECK(!app.handle(event));
        }
    }
    static void render(App& app) {
        if (app.need_redraw_) {
            app.present();
            app.need_redraw_ = false;
        }
    }
    static void resize(App& app, int width, int height) {
        XResizeWindow(app.dpy_, app.win_, static_cast<unsigned>(width + StyleWindow::kWidth),
                      static_cast<unsigned>(height));
        drain(app); // real ConfigureNotify delivered by Xvfb, not a direct Resize message
    }
    static std::uint64_t pixels(App& app, int width, int height) {
        XSync(app.dpy_, False);
        auto* image = XGetImage(app.dpy_, app.win_, 0, 0, static_cast<unsigned>(width),
                                static_cast<unsigned>(height), AllPlanes, ZPixmap);
        CHECK(image != nullptr);
        if (!image)
            return 0;
        std::uint64_t hash = 1469598103934665603ULL;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                hash = (hash ^ XGetPixel(image, x, y)) * 1099511628211ULL;
        XDestroyImage(image);
        return hash;
    }
    static void expose(App& app) {
        XClearArea(app.dpy_, app.win_, 0, 0, 0, 0, True);
        drain(app); // real Expose; the retained frame must be uploaded again
    }
    // #358: a window manager shrinks the window before the app sees its ConfigureNotify. The
    // read-back of a frame larger than the window must be skipped, not end the process, and a
    // real mismatch must still fail.
    static void verify_race(Display* display, const Scene& scene, ElevationPacks& packs) {
        Options options;
        options.width = 320;
        options.height = 240;
        options.verify_pixels = true;
        App app(display, scene, packs, options);
        CHECK(app.init());
        XMoveWindow(display, app.win_, 0, 0);
        drain(app);
        render(app);
        expose(app);
        CHECK(app.pixels_ok_ && app.verified_frames_ > 0 && app.verify_skipped_ == 0);
        const auto verified = app.verified_frames_;
        // One row shorter on the server, as KWin did; the event is not processed here.
        XResizeWindow(display, app.win_, static_cast<unsigned>(320 + StyleWindow::kWidth), 239U);
        XSync(display, False);
        CHECK(frame(app).height() == 240);
        CHECK(app.verify_window()); // skipped: neither a mismatch nor a fatal BadMatch
        CHECK(app.verified_frames_ == verified && app.verify_skipped_ == 1);
        // Back to the accepted size. The app now handles both ConfigureNotify events (239, then
        // 240 rows), renders and publishes; its own uploads verify again on the way.
        XResizeWindow(display, app.win_, static_cast<unsigned>(320 + StyleWindow::kWidth), 240U);
        drain(app);
        render(app);
        expose(app);
        CHECK(app.pixels_ok_ && frame(app).height() == 240);
        // Verification resumed: the uploads at the accepted size compared and matched.
        CHECK(app.verified_frames_ > verified && app.verify_skipped_ == 1);
    }
    static void key(App& app, KeySym sym) {
        XEvent event{};
        event.xkey.type = KeyPress;
        event.xkey.display = app.dpy_;
        event.xkey.window = app.win_;
        event.xkey.keycode = XKeysymToKeycode(app.dpy_, sym);
        XSendEvent(app.dpy_, app.win_, False, KeyPressMask, &event);
        drain(app);
    }
    // How many of the sidebar's panes are on screen, by the server's account.
    static unsigned panes(App& app) {
        Window root = 0, parent = 0, *children = nullptr;
        unsigned count = 0, mapped = 0;
        XQueryTree(app.dpy_, app.win_, &root, &parent, &children, &count);
        for (unsigned i = 0; i < count; ++i) {
            XWindowAttributes attributes{};
            XGetWindowAttributes(app.dpy_, children[i], &attributes);
            mapped += attributes.map_state == IsViewable ? 1U : 0U;
        }
        if (children)
            XFree(children);
        return mapped;
    }
    // The sidebar (#404): hiding it gives the globe its columns when there is memory for them, and
    // otherwise leaves everything as it was.
    static void sidebar(Display* display, const Scene& scene, ElevationPacks& packs) {
        constexpr int kSide = StyleWindow::kWidth;
        Options options;
        options.width = 320;
        options.height = 240;
        App app(display, scene, packs, options);
        CHECK(app.init());
        XMoveWindow(display, app.win_, 0, 0);
        XMoveWindow(display, app.toolbar_, 0, 400);
        drain(app);
        app.apply(PickResolved{{Selection::Kind::Country, 3}});
        render(app);
        CHECK(panes(app) == 3 && app.window_width_ == 320 + kSide);
        app.apply(Tick{1000});
        app.apply(Tick{1150});
        app.apply(Tick{1151});
        CHECK(app.runner_.active());
        app.refine_step();
        expose(app);
        const auto model = app.model_;
        const std::string card(app.info_.card().title);
        const auto laid_out = [&](bool shown, int width, int height) {
            const auto& info = app.model_.information;
            return info.open == shown && info.shown == shown && panes(app) == (shown ? 3U : 0U) &&
                   app.model_.camera.width == width && app.model_.camera.height == height &&
                   frame(app).width() == width && frame(app).height() == height &&
                   app.image_->width == width;
        };

        for (auto point :
             {Failure::Pixels, Failure::Coverage, Failure::Image, Failure::ImageData}) {
            const auto before = pixels(app, 320, 240);
            const auto* job = app.runner_.job();
            const auto* framebuffer = frame(app).data();
            const auto* image = app.image_;
            const auto wake = app.wake_at_ms_;
            const auto arrays_before = live_arrays(), images_before = live_images();
            failure = point;
            array_attempts = 0;
            inject = true;
            key(app, XK_i);
            inject = false;
            CHECK(array_attempts != 0);
            CHECK(laid_out(true, 320, 240) && app.model_.generation == model.generation);
            CHECK(app.runner_.active() && app.runner_.job() == job && app.wake_at_ms_ == wake);
            CHECK(frame(app).data() == framebuffer && app.image_ == image);
            CHECK(!app.need_redraw_ && app.frame_valid_ && app.info_.card().title == card);
            CHECK(live_arrays() == arrays_before && live_images() == images_before);
            expose(app);
            CHECK(pixels(app, 320, 240) == before);
        }

        // Accepted: the running job stops before the buffers it uses go.
        retiring_runner = &app.runner_;
        retiring_pixels = frame(app).data();
        retiring_image = app.image_;
        retired_resources = 0;
        retired_while_active = false;
        key(app, XK_i);
        retiring_runner = nullptr;
        CHECK(retired_resources == 2 && !retired_while_active);
        CHECK(laid_out(false, 320 + kSide, 240) && app.window_width_ == 320 + kSide);
        CHECK(app.model_.generation == model.generation + 1);
        CHECK(app.model_.selection == model.selection && app.info_.card().title == card);
        CHECK(app.model_.camera.radius_px == model.camera.radius_px);
        render(app);
        const auto wide = pixels(app, 320 + kSide, 240);
        expose(app);
        CHECK(pixels(app, 320 + kSide, 240) == wide);

        // A native resize while it is hidden: all of the window is the globe's.
        XResizeWindow(display, app.win_, 500, 300);
        drain(app);
        CHECK(laid_out(false, 500, 300));
        // A window too narrow for both: the request to show it is refused.
        XResizeWindow(display, app.win_, 180, 200);
        drain(app);
        CHECK(laid_out(false, 180, 200));
        key(app, XK_i);
        CHECK(laid_out(false, 180, 200));
        key(app, XK_h); // the list of keys has no other place, so it is refused with it
        CHECK(laid_out(false, 180, 200) && !app.model_.information.controls);
        CHECK(app.info_.card().title == card);

        // A refused native grow, then hiding: the globe gets the window as it really is.
        XResizeWindow(display, app.win_, 320 + kSide, 240);
        drain(app);
        key(app, XK_h);
        CHECK(laid_out(true, 320, 240) && app.model_.information.controls);
        key(app, XK_Escape);
        CHECK(laid_out(true, 320, 240) && app.info_.card().title == card);
        failure = Failure::Pixels;
        array_attempts = 0;
        inject = true;
        XResizeWindow(display, app.win_, 600, 300);
        drain(app);
        inject = false;
        CHECK(laid_out(true, 320, 240));
        key(app, XK_i);
        CHECK(laid_out(false, 600, 300));
        key(app, XK_i);
        CHECK(laid_out(true, 600 - kSide, 300));
        // Refused down to the size the globe already has: hiding then needs no new buffers.
        failure = Failure::Pixels;
        array_attempts = 0;
        inject = true;
        XResizeWindow(display, app.win_, 600 - kSide, 300);
        drain(app);
        render(app);
        key(app, XK_i);
        inject = false;
        CHECK(laid_out(false, 600 - kSide, 300) && app.frame_valid_);

        // In the middle of a drag, by the toolbar's button.
        XResizeWindow(display, app.win_, 600, 300);
        drain(app);
        render(app);
        app.apply(PointerDown{5000, 200, 150});
        app.apply(PointerMove{5010, 230, 150});
        XEvent press{};
        press.xbutton.type = ButtonPress;
        press.xbutton.display = display;
        press.xbutton.window = app.toolbar_;
        press.xbutton.button = Button1;
        press.xbutton.x = 20;
        press.xbutton.y = App::kSidebarButtonY + 10;
        XSendEvent(display, app.toolbar_, False, ButtonPressMask, &press);
        drain(app);
        CHECK(laid_out(true, 600 - kSide, 300));
        app.apply(PointerUp{5020});
        render(app);
        CHECK(app.frame_valid_ && !presentation_held(app.model_));
        CHECK(app.model_.selection == model.selection);

        // Two other children of the window, one on screen and one not: the sidebar does not own
        // them.
        const Window up = XCreateSimpleWindow(display, app.win_, 0, 0, 1, 1, 0, 0, 0);
        const Window down = XCreateSimpleWindow(display, app.win_, 0, 0, 1, 1, 0, 0, 0);
        XMapWindow(display, up);
        const auto state = [&](Window window) {
            XWindowAttributes attributes{};
            XGetWindowAttributes(display, window, &attributes);
            return attributes.map_state;
        };
        key(app, XK_i);
        CHECK(!app.model_.information.shown && state(up) == IsViewable);
        CHECK(state(down) == IsUnmapped);
        key(app, XK_i);
        CHECK(app.model_.information.shown && state(up) == IsViewable);
        CHECK(state(down) == IsUnmapped);
        XDestroyWindow(display, up);
        XDestroyWindow(display, down);
        CHECK(laid_out(true, 600 - kSide, 300));

        // A script resizes the window and hides the sidebar before the server has answered.
        app.script_ = {Resize{300, 200}, SetShown{Shown::Information, false}};
        CHECK(!app.play_script());
        CHECK(app.model_.camera.width == 300 + kSide && app.model_.camera.height == 200);
        drain(app);
        CHECK(laid_out(false, 300 + kSide, 200));
    }
    // What the sidebar shows, by the server's account.
    static std::uint64_t sidebar_pixels(App& app) {
        // Handling one event can show a pane, and its Expose arrives after `drain` has looked.
        drain(app);
        constexpr int kSide = StyleWindow::kWidth;
        const int height = app.window_height_;
        auto* image =
            XGetImage(app.dpy_, app.win_, app.model_.camera.width, 0, static_cast<unsigned>(kSide),
                      static_cast<unsigned>(height), AllPlanes, ZPixmap);
        CHECK(image != nullptr);
        if (!image)
            return 0;
        std::uint64_t hash = 1469598103934665603ULL;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < kSide; ++x)
                hash = (hash ^ XGetPixel(image, x, y)) * 1099511628211ULL;
        XDestroyImage(image);
        return hash;
    }
    // A click in the sidebar, at a height measured from its top.
    static void click_sidebar(App& app, int y) {
        const int x = app.model_.camera.width + 40;
        Window pane = 0, below = 0;
        int x_in = 0, y_in = 0;
        XTranslateCoordinates(app.dpy_, app.win_, app.win_, x, y, &x_in, &y_in, &pane);
        CHECK(pane != 0);
        if (!pane)
            return;
        XTranslateCoordinates(app.dpy_, app.win_, pane, x, y, &x_in, &y_in, &below);
        XEvent press{};
        press.xbutton.type = ButtonPress;
        press.xbutton.display = app.dpy_;
        press.xbutton.window = pane;
        press.xbutton.button = Button1;
        press.xbutton.x = x_in;
        press.xbutton.y = y_in;
        XSendEvent(app.dpy_, pane, False, ButtonPressMask, &press);
        drain(app);
    }
    // Hiding the sidebar hides the look and unit controls and changes neither setting. Settings
    // changed meanwhile are the ones the controls show, and act on, when it is opened again.
    static void hidden_controls(Display* display, const Scene& scene, ElevationPacks& packs) {
        constexpr int kMapRow = 20, kMetricRow = StyleWindow::kHeight + 30;
        Options options;
        options.width = 320;
        options.height = 240;
        App app(display, scene, packs, options);
        CHECK(app.init());
        XMoveWindow(display, app.win_, 0, 0);
        XMoveWindow(display, app.toolbar_, 0, 400);
        drain(app);
        const auto change_look = [&] { app.apply(CommandIssued{1000, Command::CycleStyle}); };
        const auto set_units = [&](Units units) {
            auto prefs = app.model_.prefs;
            prefs.units = units;
            app.apply(SetPreferences{prefs});
        };
        const auto settings = [&](TerrainStyle style, Units units) {
            return app.model_.terrain_style == style && app.model_.prefs.units == units;
        };
        CHECK(settings(TerrainStyle::Map, Units::Metric));
        const auto first = sidebar_pixels(app);

        // The sidebar as it looks when each setting is changed in plain sight.
        change_look();
        drain(app);
        const auto relief = sidebar_pixels(app);
        set_units(Units::Imperial);
        drain(app);
        const auto both = sidebar_pixels(app);
        CHECK(settings(TerrainStyle::Relief, Units::Imperial));
        CHECK(relief != first && both != relief && both != first);

        // Hidden and opened again with nothing changed.
        key(app, XK_i);
        CHECK(panes(app) == 0 && settings(TerrainStyle::Relief, Units::Imperial));
        key(app, XK_i);
        CHECK(panes(app) == 3 && settings(TerrainStyle::Relief, Units::Imperial));
        CHECK(sidebar_pixels(app) == both);

        // Both controls still work, and go back to where they started.
        click_sidebar(app, kMapRow);
        click_sidebar(app, kMetricRow);
        CHECK(settings(TerrainStyle::Map, Units::Metric) && sidebar_pixels(app) == first);

        // Changed while hidden.
        key(app, XK_i);
        change_look();
        set_units(Units::Imperial);
        drain(app);
        CHECK(panes(app) == 0 && settings(TerrainStyle::Relief, Units::Imperial));
        key(app, XK_i);
        CHECK(panes(app) == 3 && settings(TerrainStyle::Relief, Units::Imperial));
        CHECK(sidebar_pixels(app) == both);
        // A control that still held the old setting would take these clicks for no change.
        click_sidebar(app, kMapRow);
        click_sidebar(app, kMetricRow);
        CHECK(settings(TerrainStyle::Map, Units::Metric) && sidebar_pixels(app) == first);
    }
    static void run(Display* display, const Scene& scene, ElevationPacks& packs, Failure point,
                    int requested_width, int requested_height) {
        Options options;
        options.width = 320;
        options.height = 240;
        App app(display, scene, packs, options);
        CHECK(app.init());
        XMoveWindow(display, app.win_, 0, 0);
        XMoveWindow(display, app.toolbar_, 620, 0);
        drain(app);
        render(app);
        // Keep an actual partially executed job across the refusal. No timer sleeps are needed.
        app.apply(Tick{1000});
        app.apply(Tick{1150});
        app.apply(Tick{1151});
        CHECK(app.runner_.active());
        app.refine_step();
        CHECK(app.runner_.active());
        expose(app); // publish the current partial frame before comparing subsequent repaints
        const auto model = app.model_;
        const auto* framebuffer = frame(app).data();
        auto* image = app.image_;
        const auto* job = app.runner_.job();
        const auto progress = job->progress();
        const auto wake = app.wake_at_ms_;
        const auto arrays_before = live_arrays(), images_before = live_images();
        const int visible_width = std::min(320, requested_width);
        const int visible_height = std::min(240, requested_height);
        const auto before = pixels(app, visible_width, visible_height);
        failure = point;
        array_attempts = 0;
        inject = true;
        resize(app, requested_width, requested_height);
        inject = false;
        CHECK(array_attempts == (point == Failure::Pixels ? 1U : 2U));
        std::printf("failure=%d model=%dx%d buffer=%dx%d generation=%llu -> %llu\n",
                    static_cast<int>(point), app.model_.camera.width, app.model_.camera.height,
                    frame(app).width(), frame(app).height(),
                    static_cast<unsigned long long>(model.generation),
                    static_cast<unsigned long long>(app.model_.generation));
        CHECK(app.model_.camera.width == 320 && app.model_.camera.height == 240);
        CHECK(app.model_.generation == model.generation);
        CHECK(app.model_.refine_active == model.refine_active);
        CHECK(app.runner_.active() && app.runner_.job() == job);
        CHECK(app.runner_.job()->progress() == progress);
        CHECK(app.wake_at_ms_ == wake);
        CHECK(!app.need_redraw_ && app.frame_valid_);
        CHECK(frame(app).data() == framebuffer && app.image_ == image);
        CHECK(live_arrays() == arrays_before && live_images() == images_before);
        expose(app);
        CHECK(pixels(app, visible_width, visible_height) == before);
        CHECK(app.model_.generation == model.generation && app.runner_.active());
        // A refused native grow leaves the old viewport at (0,0); new area stays background.
        if (requested_height > 240) {
            auto* margin = XGetImage(display, app.win_, 0, 280, 1, 1, AllPlanes, ZPixmap);
            CHECK(margin && XGetPixel(margin, 0, 0) == BlackPixel(display, DefaultScreen(display)));
            if (margin)
                XDestroyImage(margin);
        }
        // Progress is quantized during line setup; allow a bounded number of continuations.
        for (unsigned i = 0;
             i < 4096 && app.runner_.active() && app.runner_.job()->progress() == progress; ++i)
            app.refine_step();
        CHECK(app.runner_.job()->progress() > progress);
        XEvent key{};
        key.xkey.type = KeyPress;
        key.xkey.display = display;
        key.xkey.window = app.win_;
        key.xkey.keycode = XKeysymToKeycode(display, XK_Right);
        XSendEvent(display, app.win_, False, KeyPressMask, &key);
        drain(app);
        CHECK(app.model_.generation > model.generation);
        CHECK(!app.runner_.active());
        render(app);
        const auto navigated = pixels(app, visible_width, visible_height);
        CHECK(navigated != before);
        expose(app);
        CHECK(pixels(app, visible_width, visible_height) == navigated);
        // Success must cancel an active continuation before either old resource is released.
        const auto input_time = app.model_.stage_since_ms;
        app.apply(Tick{input_time + kSettleDelayMs});
        app.apply(Tick{input_time + kSettleDelayMs + kRefineDelayMs});
        CHECK(app.runner_.active());
        retiring_runner = &app.runner_;
        retiring_pixels = frame(app).data();
        retiring_image = app.image_;
        retired_resources = 0;
        retired_while_active = false;
        // A distinct native size sends another ConfigureNotify and retries allocation normally.
        const auto before_success = app.model_.generation;
        resize(app, 410, 310);
        retiring_runner = nullptr;
        CHECK(app.model_.generation == before_success + 1);
        CHECK(retired_resources == 2 && !retired_while_active);
        CHECK(app.model_.camera.width == 410 && app.model_.camera.height == 310);
        CHECK(frame(app).width() == 410 && frame(app).height() == 310);
        CHECK(app.image_->width == 410 && app.image_->height == 310);
        CHECK(!app.runner_.active());
        render(app);
        const auto recovered = pixels(app, 410, 310);
        expose(app);
        CHECK(pixels(app, 410, 310) == recovered);
    }
};
} // namespace

int main() {
    auto* display = XOpenDisplay(nullptr);
    if (!display)
        return 2;
    const auto atlas = Atlas::parse(kEmbeddedAtlasData, kEmbeddedAtlasSize);
    const auto scene = atlas ? Scene::create(*atlas) : std::nullopt;
    ElevationPacks packs;
    if (!scene || !packs.initialize(kEmbeddedElevationData, kEmbeddedElevationSize))
        return 2;
    ResizeTest::verify_race(display, *scene, packs);
    const auto baseline_arrays = live_arrays();
    ResizeTest::sidebar(display, *scene, packs);
    CHECK(live_arrays() == baseline_arrays && live_images() == 0);
    ResizeTest::hidden_controls(display, *scene, packs);
    CHECK(live_arrays() == baseline_arrays && live_images() == 0);
    for (auto point : {Failure::Pixels, Failure::Coverage, Failure::Image, Failure::ImageData}) {
        for (const auto size : {std::pair{400, 300}, std::pair{280, 200}}) {
            ResizeTest::run(display, *scene, packs, point, size.first, size.second);
            CHECK(live_arrays() == baseline_arrays && live_images() == 0);
        }
    }
    XCloseDisplay(display);
    return TEST_MAIN_RESULT();
}
