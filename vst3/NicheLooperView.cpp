#include "NicheLooperView.h"

#include "pluginterfaces/base/futils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#ifdef None
#undef None
#endif
#ifdef Status
#undef Status
#endif
#ifdef Bool
#undef Bool
#endif
#ifdef True
#undef True
#endif
#ifdef False
#undef False
#endif

#include <cairo/cairo.h>
#include <cairo/cairo-xlib.h>

namespace nichelooper {

using namespace Steinberg;

namespace {

struct Rgb {
    double r, g, b;
};

// Widder Bordeauxrot dark-red studio palette
constexpr Rgb kBgTop{0x4E / 255.0, 0x13 / 255.0, 0x24 / 255.0};
constexpr Rgb kBgMain{0x2A / 255.0, 0x0B / 255.0, 0x14 / 255.0};
constexpr Rgb kBgBottom{0x19 / 255.0, 0x05 / 255.0, 0x0B / 255.0};
constexpr Rgb kBgCard{0x3E / 255.0, 0x13 / 255.0, 0x21 / 255.0};
constexpr Rgb kBgCardAlt{0x2E / 255.0, 0x0D / 255.0, 0x18 / 255.0};
constexpr Rgb kBorder{0x6D / 255.0, 0x29 / 255.0, 0x40 / 255.0};
constexpr Rgb kTextMain{0xFF / 255.0, 0xF7 / 255.0, 0xF9 / 255.0};
constexpr Rgb kTextMuted{0xC9 / 255.0, 0xA3 / 255.0, 0xAE / 255.0};
constexpr Rgb kBtnNeutral{0x4A / 255.0, 0x19 / 255.0, 0x2A / 255.0};
constexpr Rgb kRed{0xE5 / 255.0, 0x48 / 255.0, 0x4D / 255.0};
constexpr Rgb kOrange{0xE8 / 255.0, 0x96 / 255.0, 0x3D / 255.0};
constexpr Rgb kGreen{0x46 / 255.0, 0xA7 / 255.0, 0x58 / 255.0};
constexpr Rgb kCyan{0xE6 / 255.0, 0xAC / 255.0, 0x6E / 255.0}; // Warm Gold accent (Widder Bordeaux secondary)
constexpr Rgb kAccent{0xBF / 255.0, 0x2C / 255.0, 0x4E / 255.0}; // Bordeaux Crimson primary
constexpr Rgb kAmber{0xFB / 255.0, 0xBF / 255.0, 0x24 / 255.0};

constexpr Rgb kBarPalette[12] = {
    {0x38 / 255.0, 0xBD / 255.0, 0xF8 / 255.0}, // T1 Cyan
    {0xFB / 255.0, 0x92 / 255.0, 0x3C / 255.0}, // T2 Orange
    {0x34 / 255.0, 0xD3 / 255.0, 0x99 / 255.0}, // T3 Emerald
    {0xF4 / 255.0, 0x72 / 255.0, 0xB6 / 255.0}, // T4 Pink
    {0xA7 / 255.0, 0x8B / 255.0, 0xFA / 255.0}, // T5 Violet
    {0xFA / 255.0, 0xCC / 255.0, 0x15 / 255.0}, // T6 Yellow
    {0xFB / 255.0, 0x71 / 255.0, 0x85 / 255.0}, // T7 Rose
    {0x2D / 255.0, 0xD4 / 255.0, 0xBF / 255.0}, // T8 Teal
    {0x81 / 255.0, 0x8C / 255.0, 0xF8 / 255.0}, // T9 Indigo
    {0xA3 / 255.0, 0xE6 / 255.0, 0x35 / 255.0}, // T10 Lime
    {0xF5 / 255.0, 0x9E / 255.0, 0x0B / 255.0}, // T11 Amber
    {0x0E / 255.0, 0xA5 / 255.0, 0xE9 / 255.0}, // T12 Sky
};

constexpr int32_t kAutoLoopChoices[] = {0, 1, 2, 4, 6, 8, 12, 16, 24, 32};
constexpr int32_t kVisibleCols = 16;
constexpr int32_t kVisibleRows = 8;

// Matrix coordinates (shared between draw and mouse hit-testing)
constexpr double kMatrixLabelX = 26.0;
constexpr double kMatrixLabelW = 92.0;
constexpr double kMatrixGridX = 124.0;
constexpr double kMatrixGridW = 768.0; // 16 * 48 px
constexpr double kMatrixColW = kMatrixGridW / kVisibleCols;
constexpr double kMatrixHeaderY = 286.0;
constexpr double kMatrixHeaderH = 24.0;
constexpr double kMatrixBodyY = 314.0;
constexpr double kMatrixRowH = 30.0;
constexpr double kMatrixBodyH = kVisibleRows * kMatrixRowH;

Rgb barColor(int32_t barIndex) {
    return kBarPalette[std::abs(barIndex) % 12];
}

void setSource(cairo_t* cr, Rgb c, double alpha = 1.0) {
    cairo_set_source_rgba(cr, c.r, c.g, c.b, alpha);
}

void roundedRectPath(cairo_t* cr, double x, double y, double w, double h, double r) {
    const double rad = std::min(r, std::min(w, h) * 0.5);
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - rad, y + rad, rad, -M_PI * 0.5, 0.0);
    cairo_arc(cr, x + w - rad, y + h - rad, rad, 0.0, M_PI * 0.5);
    cairo_arc(cr, x + rad, y + h - rad, rad, M_PI * 0.5, M_PI);
    cairo_arc(cr, x + rad, y + rad, rad, M_PI, M_PI * 1.5);
    cairo_close_path(cr);
}

void fillRoundedRect(cairo_t* cr, double x, double y, double w, double h, double r,
                     Rgb c, double alpha = 1.0) {
    roundedRectPath(cr, x, y, w, h, r);
    setSource(cr, c, alpha);
    cairo_fill(cr);
}

void strokeRoundedRect(cairo_t* cr, double x, double y, double w, double h, double r,
                       Rgb c, double lw = 1.0, double alpha = 1.0) {
    roundedRectPath(cr, x, y, w, h, r);
    setSource(cr, c, alpha);
    cairo_set_line_width(cr, lw);
    cairo_stroke(cr);
}

void drawText(cairo_t* cr, const char* text, double x, double y, double size,
              Rgb c, bool bold = false, double alpha = 1.0) {
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, size);
    setSource(cr, c, alpha);
    cairo_move_to(cr, x, y);
    cairo_show_text(cr, text);
}

void drawTextCentered(cairo_t* cr, const char* text, double x, double y, double w, double h,
                      double size, Rgb c, bool bold = false, double alpha = 1.0) {
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, size);
    cairo_text_extents_t ext{};
    cairo_text_extents(cr, text, &ext);
    const double tx = x + (w - ext.width) * 0.5 - ext.x_bearing;
    const double ty = y + (h - ext.height) * 0.5 - ext.y_bearing;
    setSource(cr, c, alpha);
    cairo_move_to(cr, tx, ty);
    cairo_show_text(cr, text);
}

void drawMeter(cairo_t* cr, const char* label, float peak, double x, double y, double w) {
    drawText(cr, label, x, y + 10.0, 10.0, kTextMuted, true);
    const double bx = x + 26.0;
    const double bw = w - 26.0;
    fillRoundedRect(cr, bx, y + 2.0, bw, 9.0, 4.0, kBtnNeutral);
    const double norm = std::clamp(static_cast<double>(peak), 0.0, 1.0);
    if (norm > 0.005) {
        const Rgb mc = (norm > 0.90) ? kRed : (norm > 0.72 ? kAmber : kGreen);
        fillRoundedRect(cr, bx, y + 2.0, std::max(4.0, bw * norm), 9.0, 4.0, mc);
    }
}

void drawSlider(cairo_t* cr, const char* label, double value, double x, double y, double w) {
    drawText(cr, label, x, y + 13.0, 10.5, kTextMuted, true);
    const double sx = x + 64.0;
    const double sw = w - 104.0;
    const double cy = y + 9.0;
    fillRoundedRect(cr, sx, cy - 3.0, sw, 6.0, 3.0, kBtnNeutral);
    const double v = std::clamp(value, 0.0, 1.0);
    fillRoundedRect(cr, sx, cy - 3.0, std::max(6.0, sw * v), 6.0, 3.0, kCyan);
    cairo_arc(cr, sx + sw * v, cy, 6.0, 0.0, 2.0 * M_PI);
    setSource(cr, kTextMain);
    cairo_fill(cr);

    char pct[16];
    std::snprintf(pct, sizeof(pct), "%d%%", static_cast<int>(std::lround(v * 100.0)));
    drawText(cr, pct, sx + sw + 8.0, y + 13.0, 10.5, kTextMain, false);
}

int32_t nextGrooveForSig(int32_t currentGroove, int32_t sigIndex, int32_t dir) {
    std::vector<int32_t> matching;
    for (int32_t i = 0; i < RhythmSection::kNumGrooves; ++i) {
        if (RhythmSection::grooveTimeSignature(i) == sigIndex) {
            matching.push_back(i);
        }
    }
    if (matching.empty()) {
        return 0;
    }
    auto it = std::find(matching.begin(), matching.end(), currentGroove);
    if (it == matching.end()) {
        return matching.front();
    }
    const int32_t idx = static_cast<int32_t>(it - matching.begin());
    const int32_t n = static_cast<int32_t>(matching.size());
    return matching[(idx + dir + n) % n];
}

int32_t firstGrooveForSig(int32_t sigIndex) {
    for (int32_t i = 0; i < RhythmSection::kNumGrooves; ++i) {
        if (RhythmSection::grooveTimeSignature(i) == sigIndex) {
            return i;
        }
    }
    return 0;
}

void formatMaskLabel(uint32_t mask, int32_t recBars, char* out, size_t outSize) {
    int32_t bars[LooperEngine::kMaxBars]{};
    int32_t count = 0;
    for (int32_t b = 0; b < std::min(recBars, LooperEngine::kMaxBars); ++b) {
        if ((mask & LooperEngine::barBit(b)) != 0u) {
            bars[count++] = b;
        }
    }
    if (count == 0) {
        std::snprintf(out, outSize, "PAUSE");
    } else if (count == 1) {
        std::snprintf(out, outSize, "T%d", bars[0] + 1);
    } else if (count == 2) {
        std::snprintf(out, outSize, "T%d+T%d", bars[0] + 1, bars[1] + 1);
    } else {
        std::snprintf(out, outSize, "T%d+T%d…(%d)", bars[0] + 1, bars[1] + 1, count);
    }
}

} // namespace

NicheLooperView::NicheLooperView(NicheLooperPlugin* plugin)
    : CPluginView(nullptr), mPlugin(plugin) {
    rect = ViewRect(0, 0, kWidth, kHeight);
}

NicheLooperView::~NicheLooperView() {
    removed();
}

tresult PLUGIN_API NicheLooperView::queryInterface(const TUID iid, void** obj) {
    QUERY_INTERFACE(iid, obj, Linux::IEventHandler::iid, Linux::IEventHandler)
    QUERY_INTERFACE(iid, obj, Linux::ITimerHandler::iid, Linux::ITimerHandler)
    return CPluginView::queryInterface(iid, obj);
}

tresult PLUGIN_API NicheLooperView::isPlatformTypeSupported(FIDString type) {
    if (type != nullptr && std::strcmp(type, kPlatformTypeX11EmbedWindowID) == 0) {
        return kResultTrue;
    }
    return kResultFalse;
}

tresult PLUGIN_API NicheLooperView::attached(void* parent, FIDString type) {
    if (isPlatformTypeSupported(type) != kResultTrue || parent == nullptr) {
        return kResultFalse;
    }
    if (mDisplay != nullptr) {
        removed();
    }

    Display* dpy = XOpenDisplay(nullptr);
    if (dpy == nullptr) {
        return kResultFalse;
    }

    const Window parentWin = static_cast<Window>(reinterpret_cast<uintptr_t>(parent));
    const Window win = XCreateSimpleWindow(dpy, parentWin, 0, 0, kWidth, kHeight, 0, 0, 0x111318);
    if (win == 0) {
        XCloseDisplay(dpy);
        return kResultFalse;
    }

    XSelectInput(dpy, win,
                 ExposureMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
                     KeyPressMask | StructureNotifyMask);
    XMapWindow(dpy, win);
    XFlush(dpy);

    cairo_surface_t* backSurf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, kWidth, kHeight);
    cairo_t* backCr = cairo_create(backSurf);
    Visual* visual = DefaultVisual(dpy, DefaultScreen(dpy));
    cairo_surface_t* frontSurf = cairo_xlib_surface_create(dpy, win, visual, kWidth, kHeight);

    mDisplay = dpy;
    mWindow = static_cast<unsigned long>(win);
    mBackSurface = backSurf;
    mBackCr = backCr;
    mFrontSurface = frontSurf;

    if (plugFrame != nullptr) {
        Linux::IRunLoop* rl = nullptr;
        if (plugFrame->queryInterface(Linux::IRunLoop::iid, reinterpret_cast<void**>(&rl)) ==
                kResultOk &&
            rl != nullptr) {
            mRunLoop = owned(rl);
            mRunLoop->registerEventHandler(this, ConnectionNumber(dpy));
            mRunLoop->registerTimer(this, 33);
        }
    }

    paint();
    return CPluginView::attached(parent, type);
}

tresult PLUGIN_API NicheLooperView::removed() {
    if (mRunLoop != nullptr) {
        mRunLoop->unregisterTimer(this);
        mRunLoop->unregisterEventHandler(this);
        mRunLoop = nullptr;
    }
    if (mBackCr != nullptr) {
        cairo_destroy(static_cast<cairo_t*>(mBackCr));
        mBackCr = nullptr;
    }
    if (mBackSurface != nullptr) {
        cairo_surface_destroy(static_cast<cairo_surface_t*>(mBackSurface));
        mBackSurface = nullptr;
    }
    if (mFrontSurface != nullptr) {
        cairo_surface_destroy(static_cast<cairo_surface_t*>(mFrontSurface));
        mFrontSurface = nullptr;
    }
    if (mWindow != 0 && mDisplay != nullptr) {
        XDestroyWindow(static_cast<Display*>(mDisplay), static_cast<Window>(mWindow));
        mWindow = 0;
    }
    if (mDisplay != nullptr) {
        XCloseDisplay(static_cast<Display*>(mDisplay));
        mDisplay = nullptr;
    }
    return CPluginView::removed();
}

tresult PLUGIN_API NicheLooperView::onWheel(float distance) {
    if (mPlugin == nullptr) {
        return kResultFalse;
    }
    const int32_t bars = mPlugin->looper().recordedBars();
    const int32_t maxOffset = std::max(0, bars - kVisibleRows);
    mRowOffset = std::clamp(mRowOffset + (distance < 0.0f ? 1 : -1), 0, maxOffset);
    paint();
    return kResultTrue;
}

void PLUGIN_API NicheLooperView::onFDIsSet(Linux::FileDescriptor /*fd*/) {
    pumpEvents();
}

void PLUGIN_API NicheLooperView::onTimer() {
    pumpEvents();
    paint();
}

void NicheLooperView::pumpEvents() {
    if (mDisplay == nullptr) {
        return;
    }
    Display* dpy = static_cast<Display*>(mDisplay);
    bool needPaint = false;
    while (XPending(dpy) > 0) {
        XEvent ev{};
        XNextEvent(dpy, &ev);
        switch (ev.type) {
            case Expose:
                needPaint = true;
                break;
            case ButtonPress:
                if (ev.xbutton.button == Button4) {
                    onWheel(1.0f);
                } else if (ev.xbutton.button == Button5) {
                    onWheel(-1.0f);
                } else {
                    handleMouseDown(static_cast<double>(ev.xbutton.x),
                                    static_cast<double>(ev.xbutton.y), ev.xbutton.button);
                    needPaint = true;
                }
                break;
            case MotionNotify:
                handleMouseMove(static_cast<double>(ev.xmotion.x),
                                static_cast<double>(ev.xmotion.y));
                needPaint = true;
                break;
            case ButtonRelease:
                handleMouseUp();
                needPaint = true;
                break;
            case KeyPress: {
                KeySym ks = XLookupKeysym(&ev.xkey, 0);
                handleKeyPress(static_cast<unsigned long>(ks));
                needPaint = true;
                break;
            }
            default:
                break;
        }
    }
    if (needPaint) {
        paint();
    }
}

void NicheLooperView::paint() {
    if (mBackCr == nullptr || mFrontSurface == nullptr || mDisplay == nullptr || mPlugin == nullptr) {
        return;
    }

    cairo_t* cr = static_cast<cairo_t*>(mBackCr);
    mHits.clear();

    auto addButton = [&](double x, double y, double w, double h, const char* label,
                         Rgb fill, Rgb border, Rgb txt, double fontSize,
                         std::function<void()> cb, bool bold = true) {
        fillRoundedRect(cr, x, y, w, h, 7.0, fill);
        strokeRoundedRect(cr, x, y, w, h, 7.0, border, 1.0);
        drawTextCentered(cr, label, x, y, w, h, fontSize, txt, bold);
        mHits.push_back(HitRegion{x, y, w, h, std::move(cb)});
    };

    LooperEngine& looper = mPlugin->looper();
    const LooperState st = looper.state();
    const int32_t recBars = looper.recordedBars();
    const int32_t arrLen = looper.arrangementLength();
    const int32_t curStep = looper.currentArrangementStep();
    const int32_t barFrames = looper.barLengthFrames();
    const int32_t barFrame = looper.currentBarFrame();
    const int32_t bpm = mPlugin->effectiveBpm();

    const int32_t sigIdx = static_cast<int32_t>(std::lround(
        mPlugin->getParamNorm(kParamTimeSig) * (RhythmSection::kNumTimeSignatures - 1)));
    const int32_t grooveIdx = static_cast<int32_t>(std::lround(
        mPlugin->getParamNorm(kParamGroove) * (RhythmSection::kNumGrooves - 1)));
    const int32_t autoBars = static_cast<int32_t>(
        std::lround(mPlugin->getParamNorm(kParamAutoLoopBars) * LooperEngine::kMaxBars));
    const bool dryThru = mPlugin->getParamNorm(kParamDryThru) >= 0.5;
    const bool loopMute = mPlugin->getParamNorm(kParamLoopMute) >= 0.5;
    const double loopGain = mPlugin->getParamNorm(kParamLoopGain);
    const bool hostSync = mPlugin->getParamNorm(kParamHostSync) >= 0.5;
    const bool metronomeOn = mPlugin->getParamNorm(kParamMetronome) >= 0.5;
    const bool drumsOn = mPlugin->getParamNorm(kParamDrums) >= 0.5;
    const bool drumsMute = mPlugin->getParamNorm(kParamDrumsMute) >= 0.5;
    const bool countInOn = mPlugin->getParamNorm(kParamCountIn) >= 0.5;
    const int32_t countInBars = static_cast<int32_t>(std::lround(
        LooperEngine::kMinCountInBars +
        mPlugin->getParamNorm(kParamCountInBars) *
            (LooperEngine::kMaxCountInBars - LooperEngine::kMinCountInBars)));
    const double rhythmVol = mPlugin->getParamNorm(kParamRhythmVol);

    const int32_t maxRowOff = std::max(0, recBars - kVisibleRows);
    mRowOffset = std::clamp(mRowOffset, 0, maxRowOff);
    if (arrLen > 0) {
        mSelectedStep = std::clamp(mSelectedStep, 0, arrLen - 1);
    } else {
        mSelectedStep = 0;
    }

    // Background vertical gradient (Widder Bordeauxrot)
    cairo_pattern_t* bgGrad = cairo_pattern_create_linear(0.0, 0.0, 0.0, kHeight);
    cairo_pattern_add_color_stop_rgb(bgGrad, 0.0, kBgTop.r, kBgTop.g, kBgTop.b);
    cairo_pattern_add_color_stop_rgb(bgGrad, 0.45, kBgMain.r, kBgMain.g, kBgMain.b);
    cairo_pattern_add_color_stop_rgb(bgGrad, 1.0, kBgBottom.r, kBgBottom.g, kBgBottom.b);
    cairo_set_source(cr, bgGrad);
    cairo_paint(cr);
    cairo_pattern_destroy(bgGrad);

    // ---- ROW 1: HEADER (y: 10..54) ----
    fillRoundedRect(cr, 14.0, 10.0, kWidth - 28.0, 44.0, 9.0, kBgCard);
    strokeRoundedRect(cr, 14.0, 10.0, kWidth - 28.0, 44.0, 9.0, kBorder);

    drawText(cr, "NICHELOOPER", 28.0, 38.0, 17.0, kTextMain, true);
    fillRoundedRect(cr, 166.0, 21.0, 48.0, 22.0, 5.0, kCyan, 0.18);
    strokeRoundedRect(cr, 166.0, 21.0, 48.0, 22.0, 5.0, kCyan, 1.0, 0.6);
    drawTextCentered(cr, "VST3", 166.0, 21.0, 48.0, 22.0, 10.5, kCyan, true);

    const char* stName = "LEER";
    Rgb stCol = kTextMuted;
    switch (st) {
        case LooperState::Empty: stName = "LEER"; stCol = kTextMuted; break;
        case LooperState::CountIn: stName = "EINZÄHLER"; stCol = kAmber; break;
        case LooperState::Recording: stName = "AUFNAHME"; stCol = kRed; break;
        case LooperState::Playing: stName = "PLAY"; stCol = kGreen; break;
        case LooperState::Overdubbing: stName = "OVERDUB"; stCol = kOrange; break;
        case LooperState::Stopped: stName = "STOPP"; stCol = kCyan; break;
    }
    fillRoundedRect(cr, 230.0, 19.0, 106.0, 26.0, 6.0, stCol, 0.20);
    strokeRoundedRect(cr, 230.0, 19.0, 106.0, 26.0, 6.0, stCol, 1.2);
    drawTextCentered(cr, stName, 230.0, 19.0, 106.0, 26.0, 11.5, stCol, true);

    const int32_t beats = RhythmSection::beatsPerBar(sigIdx);
    const int32_t fpb = bpm > 0 ? 48000 * 60 / bpm : 0;
    const int32_t fpBar = fpb * beats;

    char taktInfo[96];
    if (arrLen > 0 && (st == LooperState::Playing || st == LooperState::Overdubbing)) {
        const uint32_t mask = looper.arrangementStepMask(curStep);
        char maskLbl[48];
        formatMaskLabel(mask, recBars, maskLbl, sizeof(maskLbl));
        std::snprintf(taktInfo, sizeof(taktInfo), "SCHRITT %d/%d  (%s)",
                      curStep + 1, arrLen, maskLbl);
    } else if (st == LooperState::CountIn) {
        if (countInBars > 1) {
            const int32_t bar = std::clamp(looper.countInBar() + 1, 1, countInBars);
            std::snprintf(taktInfo, sizeof(taktInfo), "EINZÄHLER  TAKT %d/%d", bar, countInBars);
        } else {
            std::snprintf(taktInfo, sizeof(taktInfo), "EINZÄHLER  1 TAKT");
        }
    } else if (st == LooperState::Recording && autoBars > 0 && fpBar > 0) {
        const int32_t recBar = std::clamp(looper.positionFrames() / fpBar + 1, 1, autoBars);
        std::snprintf(taktInfo, sizeof(taktInfo), "AUFNAHME  TAKT %d/%d", recBar, autoBars);
    } else if (st == LooperState::Recording && autoBars > 0) {
        std::snprintf(taktInfo, sizeof(taktInfo), "AUFNAHME  ZIEL: %d TAKTE", autoBars);
    } else if (recBars > 0) {
        std::snprintf(taktInfo, sizeof(taktInfo), "%d TAKTE AUFGENOMMEN", recBars);
    } else {
        std::snprintf(taktInfo, sizeof(taktInfo), "BEREIT (%s)",
                      autoBars > 0 ? "AUTO-LOOP" : "FREI");
    }
    drawText(cr, taktInfo, 354.0, 37.0, 12.0, kTextMain, true);

    // Beat LEDs
    int32_t curBeat = -1;
    if (barFrames > 0 && (st == LooperState::Playing || st == LooperState::Overdubbing)) {
        curBeat = std::clamp(static_cast<int32_t>(
                                 (static_cast<int64_t>(barFrame) * beats) / barFrames),
                             0, beats - 1);
    } else if ((st == LooperState::CountIn || st == LooperState::Recording) && fpb > 0) {
        curBeat = (looper.positionFrames() / fpb) % beats;
    }
    const double ledStartX = 562.0;
    for (int32_t b = 0; b < beats; ++b) {
        const double lx = ledStartX + b * 18.0;
        const bool lit = (b == curBeat);
        const Rgb lc = lit ? (b == 0 ? kAmber : kCyan) : kBtnNeutral;
        cairo_arc(cr, lx, 32.0, 5.5, 0.0, 2.0 * M_PI);
        setSource(cr, lc, lit ? 1.0 : 0.7);
        cairo_fill(cr);
    }

    drawMeter(cr, "IN", mPlugin->inPeak(), 686.0, 18.0, 102.0);
    drawMeter(cr, "OUT", mPlugin->outPeak(), 794.0, 18.0, 102.0);

    // ---- ROW 2: TRANSPORT & 32-BAR SELECTOR (y: 62..154) ----
    fillRoundedRect(cr, 14.0, 62.0, 434.0, 92.0, 9.0, kBgCard);
    strokeRoundedRect(cr, 14.0, 62.0, 434.0, 92.0, 9.0, kBorder);

    const bool isRec = (st == LooperState::Recording || st == LooperState::CountIn);
    const bool isOvd = (st == LooperState::Overdubbing);
    const bool isPlay = (st == LooperState::Playing || st == LooperState::Overdubbing);

    addButton(24.0, 72.0, 100.0, 40.0, isRec ? "STOP REC" : "REC / LOOP",
              isRec ? kRed : Rgb{0.42, 0.14, 0.14}, kRed, kTextMain, 12.0,
              [this] { mPlugin->triggerCommandFromUi(LooperCommand::Record); });

    addButton(132.0, 72.0, 96.0, 40.0, "OVERDUB",
              isOvd ? kOrange : Rgb{0.38, 0.24, 0.08}, kOrange, kTextMain, 12.0,
              [this] { mPlugin->triggerCommandFromUi(LooperCommand::Overdub); });

    addButton(236.0, 72.0, 100.0, 40.0, isPlay ? "STOP" : "PLAY",
              isPlay ? kGreen : Rgb{0.14, 0.34, 0.18}, kGreen, kTextMain, 12.0,
              [this] {
                  const LooperState cur = mPlugin->looper().state();
                  if (cur == LooperState::Playing || cur == LooperState::Overdubbing ||
                      cur == LooperState::Recording || cur == LooperState::CountIn) {
                      mPlugin->triggerCommandFromUi(LooperCommand::Stop);
                  } else {
                      mPlugin->triggerCommandFromUi(LooperCommand::Play);
                  }
              });

    addButton(344.0, 72.0, 94.0, 40.0, "CLEAR", kBtnNeutral, kBorder, kTextMain, 12.0,
              [this] {
                  mPlugin->triggerCommandFromUi(LooperCommand::Clear);
                  mRowOffset = 0;
                  mStepPage = 0;
                  mSelectedStep = 0;
              });

    addButton(24.0, 120.0, 100.0, 26.0, loopMute ? "LOOP: STUMM" : "LOOP MUTE",
              loopMute ? kRed : kBtnNeutral, loopMute ? kRed : kBorder, kTextMain, 10.5,
              [this, loopMute] {
                  mPlugin->setParamFromUi(kParamLoopMute, loopMute ? 0.0 : 1.0);
              });

    addButton(132.0, 120.0, 96.0, 26.0, dryThru ? "DRY THRU: AN" : "DRY THRU: AUS",
              dryThru ? Rgb{0.11, 0.30, 0.42} : kBtnNeutral,
              dryThru ? kCyan : kBorder, kTextMain, 10.5,
              [this, dryThru] {
                  mPlugin->setParamFromUi(kParamDryThru, dryThru ? 0.0 : 1.0);
              });

    mLoopSliderX = 244.0;
    mLoopSliderW = 194.0;
    drawSlider(cr, "LOOP VOL", loopGain, mLoopSliderX, 124.0, mLoopSliderW);

    // Right Card: Auto-Loop Takte up to 32
    fillRoundedRect(cr, 456.0, 62.0, 450.0, 92.0, 9.0, kBgCard);
    strokeRoundedRect(cr, 456.0, 62.0, 450.0, 92.0, 9.0, kBorder);

    drawText(cr, "AUTO-LOOP TAKTE (BIS 32)", 470.0, 82.0, 11.0, kTextMuted, true);
    char autoLbl[32];
    if (autoBars == 0) {
        std::snprintf(autoLbl, sizeof(autoLbl), "FREI");
    } else {
        std::snprintf(autoLbl, sizeof(autoLbl), "%d %s", autoBars,
                      autoBars == 1 ? "TAKT" : "TAKTE");
    }
    drawText(cr, autoLbl, 704.0, 82.0, 12.0, kCyan, true);

    addButton(828.0, 68.0, 30.0, 22.0, "−", kBtnNeutral, kBorder, kTextMain, 13.0,
              [this, autoBars] {
                  const int32_t next = std::clamp(autoBars - 1, 0, LooperEngine::kMaxBars);
                  mPlugin->setParamFromUi(
                      kParamAutoLoopBars,
                      static_cast<double>(next) / LooperEngine::kMaxBars);
              });
    addButton(864.0, 68.0, 30.0, 22.0, "+", kBtnNeutral, kBorder, kTextMain, 13.0,
              [this, autoBars] {
                  const int32_t next = std::clamp(autoBars + 1, 0, LooperEngine::kMaxBars);
                  mPlugin->setParamFromUi(
                      kParamAutoLoopBars,
                      static_cast<double>(next) / LooperEngine::kMaxBars);
              });

    double px = 470.0;
    for (int32_t choice : kAutoLoopChoices) {
        const double pw = (choice == 0) ? 46.0 : 38.0;
        const bool sel = (autoBars == choice);
        char lbl[12];
        if (choice == 0) {
            std::snprintf(lbl, sizeof(lbl), "FREI");
        } else {
            std::snprintf(lbl, sizeof(lbl), "%d", choice);
        }
        addButton(px, 102.0, pw, 36.0, lbl,
                  sel ? Rgb{0.12, 0.34, 0.46} : kBtnNeutral,
                  sel ? kCyan : kBorder, sel ? kCyan : kTextMain, 11.5,
                  [this, choice] {
                      mPlugin->setParamFromUi(
                          kParamAutoLoopBars,
                          static_cast<double>(choice) / LooperEngine::kMaxBars);
                  });
        px += pw + 4.5;
    }

    // ---- ROW 3: RHYTHM & SYNC (y: 162..228) ----
    fillRoundedRect(cr, 14.0, 162.0, kWidth - 28.0, 64.0, 9.0, kBgCard);
    strokeRoundedRect(cr, 14.0, 162.0, kWidth - 28.0, 64.0, 9.0, kBorder);

    addButton(22.0, 174.0, 48.0, 40.0, hostSync ? "SYNC" : "MAN",
              hostSync ? kAccent : kBtnNeutral,
              hostSync ? kCyan : kBorder, kTextMain, 10.5,
              [this, hostSync] {
                  mPlugin->setParamFromUi(kParamHostSync, hostSync ? 0.0 : 1.0);
              });

    addButton(74.0, 180.0, 22.0, 28.0, "−", kBtnNeutral, kBorder, kTextMain, 13.0,
              [this, bpm] {
                  mPlugin->setParamFromUi(kParamHostSync, 0.0);
                  const int32_t nb = std::clamp(bpm - 1, RhythmSection::kMinBpm,
                                                RhythmSection::kMaxBpm);
                  mPlugin->setParamFromUi(
                      kParamBpm,
                      static_cast<double>(nb - RhythmSection::kMinBpm) /
                          (RhythmSection::kMaxBpm - RhythmSection::kMinBpm));
              });
    char bpmText[16];
    std::snprintf(bpmText, sizeof(bpmText), "%d", bpm);
    fillRoundedRect(cr, 99.0, 174.0, 44.0, 40.0, 6.0, kBgCardAlt);
    strokeRoundedRect(cr, 99.0, 174.0, 44.0, 40.0, 6.0, kBorder);
    drawTextCentered(cr, bpmText, 99.0, 172.0, 44.0, 26.0, 13.0, kTextMain, true);
    drawTextCentered(cr, "BPM", 99.0, 195.0, 44.0, 16.0, 8.5, kTextMuted, true);
    addButton(146.0, 180.0, 22.0, 28.0, "+", kBtnNeutral, kBorder, kTextMain, 13.0,
              [this, bpm] {
                  mPlugin->setParamFromUi(kParamHostSync, 0.0);
                  const int32_t nb = std::clamp(bpm + 1, RhythmSection::kMinBpm,
                                                RhythmSection::kMaxBpm);
                  mPlugin->setParamFromUi(
                      kParamBpm,
                      static_cast<double>(nb - RhythmSection::kMinBpm) /
                          (RhythmSection::kMaxBpm - RhythmSection::kMinBpm));
              });

    // Time Signature pills
    for (int32_t s = 0; s < RhythmSection::kNumTimeSignatures; ++s) {
        const double sx = 174.0 + s * 33.0;
        const bool sel = (s == sigIdx);
        addButton(sx, 176.0, 31.0, 36.0, RhythmSection::timeSignatureName(s),
                  sel ? kAccent : kBtnNeutral,
                  sel ? kCyan : kBorder, kTextMain, 10.0,
                  [this, s] {
                      mPlugin->setParamFromUi(
                          kParamTimeSig,
                          static_cast<double>(s) / (RhythmSection::kNumTimeSignatures - 1));
                      const int32_t fg = firstGrooveForSig(s);
                      mPlugin->setParamFromUi(
                          kParamGroove,
                          static_cast<double>(fg) / (RhythmSection::kNumGrooves - 1));
                  });
    }

    // Groove selector
    addButton(310.0, 180.0, 20.0, 28.0, "<", kBtnNeutral, kBorder, kTextMain, 12.0,
              [this, grooveIdx, sigIdx] {
                  const int32_t ng = nextGrooveForSig(grooveIdx, sigIdx, -1);
                  mPlugin->setParamFromUi(
                      kParamGroove,
                      static_cast<double>(ng) / (RhythmSection::kNumGrooves - 1));
              });
    fillRoundedRect(cr, 332.0, 174.0, 122.0, 40.0, 6.0, kBgCardAlt);
    strokeRoundedRect(cr, 332.0, 174.0, 122.0, 40.0, 6.0, kBorder);
    drawTextCentered(cr, RhythmSection::grooveName(grooveIdx),
                     334.0, 174.0, 118.0, 40.0, 10.0, kTextMain, false);
    addButton(456.0, 180.0, 20.0, 28.0, ">", kBtnNeutral, kBorder, kTextMain, 12.0,
              [this, grooveIdx, sigIdx] {
                  const int32_t ng = nextGrooveForSig(grooveIdx, sigIdx, 1);
                  mPlugin->setParamFromUi(
                      kParamGroove,
                      static_cast<double>(ng) / (RhythmSection::kNumGrooves - 1));
              });

    addButton(482.0, 176.0, 46.0, 36.0, "CLICK",
              metronomeOn ? kAccent : kBtnNeutral,
              metronomeOn ? kCyan : kBorder, kTextMain, 10.0,
              [this, metronomeOn] {
                  mPlugin->setParamFromUi(kParamMetronome, metronomeOn ? 0.0 : 1.0);
              });

    addButton(532.0, 176.0, 50.0, 36.0, "DRUMS",
              drumsOn ? Rgb{0.14, 0.34, 0.18} : kBtnNeutral,
              drumsOn ? kGreen : kBorder, drumsOn ? kGreen : kTextMain, 10.0,
              [this, drumsOn] {
                  mPlugin->setParamFromUi(kParamDrums, drumsOn ? 0.0 : 1.0);
              });

    addButton(586.0, 176.0, 46.0, 36.0, "MUTE",
              drumsMute ? kRed : kBtnNeutral,
              drumsMute ? kRed : kBorder, kTextMain, 10.0,
              [this, drumsMute] {
                  mPlugin->setParamFromUi(kParamDrumsMute, drumsMute ? 0.0 : 1.0);
              });

    addButton(636.0, 176.0, 50.0, 36.0, "COUNT",
              countInOn ? Rgb{0.38, 0.24, 0.08} : kBtnNeutral,
              countInOn ? kAmber : kBorder, countInOn ? kAmber : kTextMain, 10.0,
              [this, countInOn] {
                  mPlugin->setParamFromUi(kParamCountIn, countInOn ? 0.0 : 1.0);
              });

    char cntBarLbl[8];
    std::snprintf(cntBarLbl, sizeof(cntBarLbl), "%dT", countInBars);
    addButton(689.0, 176.0, 32.0, 36.0, cntBarLbl,
              countInOn ? Rgb{0.34, 0.16, 0.22} : kBtnNeutral,
              countInOn ? kCyan : kBorder, countInOn ? kCyan : kTextMuted, 10.5,
              [this, countInBars] {
                  const int32_t next = (countInBars >= LooperEngine::kMaxCountInBars)
                                           ? LooperEngine::kMinCountInBars
                                           : (countInBars + 1);
                  const double norm = static_cast<double>(next - LooperEngine::kMinCountInBars) /
                                      (LooperEngine::kMaxCountInBars - LooperEngine::kMinCountInBars);
                  mPlugin->setParamFromUi(kParamCountInBars, norm);
              });

    mRhythmSliderX = 728.0;
    mRhythmSliderW = 170.0;
    drawSlider(cr, "RHY VOL", rhythmVol, mRhythmSliderX, 185.0, mRhythmSliderW);

    // ---- ROW 4: HYDROGEN-STYLE TAKT-SEQUENCER (y: 236..608) ----
    fillRoundedRect(cr, 14.0, 236.0, kWidth - 28.0, 372.0, 9.0, kBgCard);
    strokeRoundedRect(cr, 14.0, 236.0, kWidth - 28.0, 372.0, 9.0, kBorder);

    // Toolbar
    drawText(cr, "TAKT-SEQUENCER", 26.0, 261.0, 12.5, kTextMain, true);
    char seqSub[64];
    if (recBars > 0) {
        std::snprintf(seqSub, sizeof(seqSub), "Aufnahme: %d %s  •  Ablauf: %d %s",
                      recBars, recBars == 1 ? "Takt" : "Takte",
                      arrLen, arrLen == 1 ? "Schritt" : "Schritte");
    } else {
        std::snprintf(seqSub, sizeof(seqSub), "Tippe Felder zum Wiederholen & Verschieben");
    }
    drawText(cr, seqSub, 152.0, 261.0, 11.0, kTextMuted, false);

    // Length stepper
    drawText(cr, "ABLAUF", 448.0, 261.0, 10.0, kTextMuted, true);
    addButton(496.0, 245.0, 24.0, 24.0, "−", kBtnNeutral, kBorder, kTextMain, 13.0,
              [this, arrLen] {
                  if (arrLen > 1) {
                      mPlugin->looper().setArrangementLength(arrLen - 1);
                  }
              });
    char lenTxt[12];
    std::snprintf(lenTxt, sizeof(lenTxt), "%d", arrLen);
    fillRoundedRect(cr, 523.0, 245.0, 30.0, 24.0, 5.0, kBgCardAlt);
    drawTextCentered(cr, lenTxt, 523.0, 245.0, 30.0, 24.0, 11.5, kCyan, true);
    addButton(556.0, 245.0, 24.0, 24.0, "+", kBtnNeutral, kBorder, kTextMain, 13.0,
              [this, arrLen] {
                  if (mPlugin->looper().recordedBars() > 0 &&
                      arrLen < LooperEngine::kMaxArrangementSteps) {
                      mPlugin->looper().setArrangementLength(arrLen + 1);
                  }
              });

    // Step edit buttons (move left, move right, duplicate, mute/clear, reset 1:1)
    addButton(594.0, 245.0, 30.0, 24.0, "←", kBtnNeutral, kBorder, kTextMain, 12.0,
              [this] {
                  if (mSelectedStep > 0) {
                      mPlugin->looper().moveArrangementStep(mSelectedStep, mSelectedStep - 1);
                      --mSelectedStep;
                      mStepPage = mSelectedStep / kVisibleCols;
                  }
              });
    addButton(628.0, 245.0, 30.0, 24.0, "→", kBtnNeutral, kBorder, kTextMain, 12.0,
              [this] {
                  const int32_t len = mPlugin->looper().arrangementLength();
                  if (mSelectedStep + 1 < len) {
                      mPlugin->looper().moveArrangementStep(mSelectedStep, mSelectedStep + 1);
                      ++mSelectedStep;
                      mStepPage = mSelectedStep / kVisibleCols;
                  }
              });
    addButton(662.0, 245.0, 34.0, 24.0, "+×", kBtnNeutral, kBorder, kCyan, 11.5,
              [this] {
                  const int32_t len = mPlugin->looper().arrangementLength();
                  if (mPlugin->looper().recordedBars() > 0 &&
                      len < LooperEngine::kMaxArrangementSteps) {
                      mPlugin->looper().duplicateArrangementStep(mSelectedStep);
                      mSelectedStep = std::min(mSelectedStep + 1,
                                               mPlugin->looper().arrangementLength() - 1);
                      mStepPage = mSelectedStep / kVisibleCols;
                  }
              });
    addButton(700.0, 245.0, 30.0, 24.0, "✕", kBtnNeutral, kBorder, kRed, 11.5,
              [this] {
                  if (mPlugin->looper().arrangementLength() > 0) {
                      mPlugin->looper().setArrangementStepMask(mSelectedStep, 0u);
                  }
              });
    addButton(734.0, 245.0, 38.0, 24.0, "1:1", kBtnNeutral, kBorder, kTextMain, 10.5,
              [this] {
                  mPlugin->looper().resetArrangement();
                  mSelectedStep = 0;
                  mStepPage = 0;
              });

    // Page switcher 1-16 / 17-32
    addButton(784.0, 245.0, 52.0, 24.0, "1–16",
              mStepPage == 0 ? Rgb{0.12, 0.34, 0.46} : kBtnNeutral,
              mStepPage == 0 ? kCyan : kBorder,
              mStepPage == 0 ? kCyan : kTextMuted, 10.5,
              [this] { mStepPage = 0; });
    addButton(840.0, 245.0, 54.0, 24.0, "17–32",
              mStepPage == 1 ? Rgb{0.12, 0.34, 0.46} : kBtnNeutral,
              mStepPage == 1 ? kCyan : kBorder,
              mStepPage == 1 ? kCyan : kTextMuted, 10.5,
              [this] { mStepPage = 1; });

    // Row scroll buttons if > 8 bars
    if (recBars > kVisibleRows) {
        addButton(kMatrixLabelX, kMatrixHeaderY, 44.0, kMatrixHeaderH, "▲",
                  kBtnNeutral, kBorder, mRowOffset > 0 ? kTextMain : kTextMuted, 10.0,
                  [this] { mRowOffset = std::max(0, mRowOffset - 1); });
        addButton(kMatrixLabelX + 48.0, kMatrixHeaderY, 44.0, kMatrixHeaderH, "▼",
                  kBtnNeutral, kBorder,
                  mRowOffset + kVisibleRows < recBars ? kTextMain : kTextMuted, 10.0,
                  [this, recBars] {
                      mRowOffset = std::min(std::max(0, recBars - kVisibleRows), mRowOffset + 1);
                  });
    } else {
        fillRoundedRect(cr, kMatrixLabelX, kMatrixHeaderY, kMatrixLabelW, kMatrixHeaderH, 5.0,
                        kBgCardAlt);
        drawTextCentered(cr, "AUFNAHME", kMatrixLabelX, kMatrixHeaderY, kMatrixLabelW,
                         kMatrixHeaderH, 9.5, kTextMuted, true);
    }

    // Step column headers (1..16 or 17..32)
    const int32_t stepOffset = mStepPage * kVisibleCols;
    const double barProgress =
        (barFrames > 0) ? std::clamp(static_cast<double>(barFrame) / barFrames, 0.0, 1.0) : 0.0;

    for (int32_t c = 0; c < kVisibleCols; ++c) {
        const int32_t step = stepOffset + c;
        const double cx = kMatrixGridX + c * kMatrixColW + 2.0;
        const double cw = kMatrixColW - 4.0;
        const bool activeCol = (step < arrLen);
        const bool isSelected = (activeCol && step == mSelectedStep);
        const bool isPlayingStep =
            (activeCol && step == curStep &&
             (st == LooperState::Playing || st == LooperState::Overdubbing));

        Rgb hdrBg = activeCol ? kBgCardAlt : kBgMain;
        if (isPlayingStep) {
            hdrBg = Rgb{0.12, 0.34, 0.22};
        }
        fillRoundedRect(cr, cx, kMatrixHeaderY, cw, kMatrixHeaderH, 5.0, hdrBg);
        if (isPlayingStep && barProgress > 0.0) {
            fillRoundedRect(cr, cx + 2.0, kMatrixHeaderY + kMatrixHeaderH - 4.0,
                            std::max(4.0, (cw - 4.0) * barProgress), 3.0, 1.5, kGreen);
        }
        if (isSelected) {
            strokeRoundedRect(cr, cx, kMatrixHeaderY, cw, kMatrixHeaderH, 5.0, kAmber, 1.5);
        } else if (isPlayingStep) {
            strokeRoundedRect(cr, cx, kMatrixHeaderY, cw, kMatrixHeaderH, 5.0, kGreen, 1.2);
        }

        char numBuf[8];
        std::snprintf(numBuf, sizeof(numBuf), "%d", step + 1);
        drawTextCentered(cr, numBuf, cx, kMatrixHeaderY, cw, kMatrixHeaderH, 10.5,
                         isPlayingStep ? kGreen
                                       : (isSelected ? kAmber
                                                     : (activeCol ? kTextMain : kTextMuted)),
                         true, activeCol ? 1.0 : 0.45);

        mHits.push_back(HitRegion{cx, kMatrixHeaderY, cw, kMatrixHeaderH, [this, step, arrLen] {
            if (step < arrLen) {
                mSelectedStep = step;
            }
        }});
    }

    // Matrix body
    if (recBars <= 0) {
        fillRoundedRect(cr, kMatrixLabelX, kMatrixBodyY, 866.0, kMatrixBodyH, 8.0, kBgCardAlt);
        strokeRoundedRect(cr, kMatrixLabelX, kMatrixBodyY, 866.0, kMatrixBodyH, 8.0, kBorder);
        drawTextCentered(cr,
                         "Noch kein Loop aufgenommen — wähle oben 1–32 Takte und drücke REC / LOOP.",
                         kMatrixLabelX, kMatrixBodyY + 60.0, 866.0, 32.0, 13.0, kTextMain, true);
        drawTextCentered(cr,
                         "Danach erscheinen hier deine Takte als bunte Hydrogen-Felder zum Wiederholen & Verschieben.",
                         kMatrixLabelX, kMatrixBodyY + 98.0, 866.0, 28.0, 11.5, kTextMuted, false);
    } else {
        std::array<float, LooperEngine::kMaxBars> barLevels{};
        looper.computeBarLevels(barLevels.data(), LooperEngine::kMaxBars);

        for (int32_t r = 0; r < kVisibleRows; ++r) {
            const int32_t barIdx = mRowOffset + r;
            if (barIdx >= recBars) {
                break;
            }
            const double ry = kMatrixBodyY + r * kMatrixRowH + 2.0;
            const double rh = kMatrixRowH - 4.0;
            const Rgb bc = barColor(barIdx);

            // Row header badge + bar level meter
            fillRoundedRect(cr, kMatrixLabelX, ry, kMatrixLabelW, rh, 6.0, kBgCardAlt);
            strokeRoundedRect(cr, kMatrixLabelX, ry, kMatrixLabelW, rh, 6.0, bc, 1.0, 0.55);
            fillRoundedRect(cr, kMatrixLabelX + 5.0, ry + 5.0, 10.0, rh - 10.0, 3.0, bc);
            char barLbl[16];
            std::snprintf(barLbl, sizeof(barLbl), "T%d", barIdx + 1);
            drawText(cr, barLbl, kMatrixLabelX + 20.0, ry + 17.5, 11.5, kTextMain, true);

            const double lvl = std::clamp(static_cast<double>(barLevels[barIdx]), 0.0, 1.0);
            fillRoundedRect(cr, kMatrixLabelX + 50.0, ry + 10.0, 34.0, 6.0, 3.0, kBtnNeutral);
            if (lvl > 0.01) {
                fillRoundedRect(cr, kMatrixLabelX + 50.0, ry + 10.0,
                                std::max(3.0, 34.0 * lvl), 6.0, 3.0, bc);
            }

            // Matrix pads across 16 visible columns
            for (int32_t c = 0; c < kVisibleCols; ++c) {
                const int32_t step = stepOffset + c;
                const double cx = kMatrixGridX + c * kMatrixColW + 2.0;
                const double cw = kMatrixColW - 4.0;
                const bool activeCol = (step < arrLen);
                const uint32_t mask = activeCol ? looper.arrangementStepMask(step) : 0u;
                const bool filled = activeCol && ((mask & LooperEngine::barBit(barIdx)) != 0u);
                const bool isPlayhead =
                    (activeCol && step == curStep &&
                     (st == LooperState::Playing || st == LooperState::Overdubbing));

                if (filled) {
                    fillRoundedRect(cr, cx, ry, cw, rh, 6.0, bc, isPlayhead ? 1.0 : 0.84);
                    // Inner highlight LED bar (Hydrogen pad feel)
                    fillRoundedRect(cr, cx + 6.0, ry + 4.0, cw - 12.0, 4.0, 2.0,
                                    kTextMain, isPlayhead ? 0.85 : 0.45);
                    if (isPlayhead) {
                        strokeRoundedRect(cr, cx, ry, cw, rh, 6.0, kTextMain, 2.0);
                    } else if (step == mSelectedStep) {
                        strokeRoundedRect(cr, cx, ry, cw, rh, 6.0, kAmber, 1.5);
                    }
                } else {
                    const Rgb cellBg = activeCol
                                           ? ((c % 4 == 0) ? Rgb{0.14, 0.17, 0.23}
                                                           : Rgb{0.11, 0.14, 0.19})
                                           : Rgb{0.08, 0.09, 0.12};
                    fillRoundedRect(cr, cx, ry, cw, rh, 6.0, cellBg);
                    if (isPlayhead) {
                        strokeRoundedRect(cr, cx, ry, cw, rh, 6.0, kGreen, 1.2, 0.7);
                    } else if (activeCol && step == mSelectedStep) {
                        strokeRoundedRect(cr, cx, ry, cw, rh, 6.0, kAmber, 1.0, 0.55);
                    } else if (activeCol) {
                        strokeRoundedRect(cr, cx, ry, cw, rh, 6.0, kBorder, 0.8, 0.7);
                    }
                }
            }
        }
    }

    // ---- BOTTOM SEQUENCE OVERVIEW STRIP (y: 564..598) ----
    fillRoundedRect(cr, 26.0, 564.0, 868.0, 34.0, 7.0, kBgCardAlt);
    strokeRoundedRect(cr, 26.0, 564.0, 868.0, 34.0, 7.0, kBorder);
    if (arrLen > 0) {
        const double stripX = 32.0;
        const double stripW = 856.0;
        const double chipW = std::min(44.0, stripW / arrLen - 3.0);
        for (int32_t s = 0; s < arrLen; ++s) {
            const double sx = stripX + s * (chipW + 3.0);
            const uint32_t mask = looper.arrangementStepMask(s);
            int32_t activeBars[LooperEngine::kMaxBars]{};
            int32_t activeCount = 0;
            for (int32_t b = 0; b < std::min(recBars, LooperEngine::kMaxBars); ++b) {
                if ((mask & LooperEngine::barBit(b)) != 0u) {
                    activeBars[activeCount++] = b;
                }
            }
            const bool isPlay =
                (s == curStep && (st == LooperState::Playing || st == LooperState::Overdubbing));
            const bool isSel = (s == mSelectedStep);
            if (activeCount <= 1) {
                const Rgb sc = (activeCount == 1) ? barColor(activeBars[0]) : kBtnNeutral;
                fillRoundedRect(cr, sx, 569.0, chipW, 24.0, 5.0, sc,
                                activeCount == 1 ? 0.88 : 0.6);
            } else {
                const int32_t bands = std::min(activeCount, 4);
                const double bh = 24.0 / bands;
                for (int32_t bi = 0; bi < bands; ++bi) {
                    fillRoundedRect(cr, sx, 569.0 + bi * bh, chipW, bh, 2.0,
                                    barColor(activeBars[bi]), 0.90);
                }
            }
            if (isPlay) {
                strokeRoundedRect(cr, sx, 569.0, chipW, 24.0, 5.0, kTextMain, 2.0);
            } else if (isSel) {
                strokeRoundedRect(cr, sx, 569.0, chipW, 24.0, 5.0, kAmber, 1.5);
            }
            char chipLbl[24];
            if (activeCount == 0) {
                std::snprintf(chipLbl, sizeof(chipLbl), "—");
            } else if (activeCount == 1) {
                std::snprintf(chipLbl, sizeof(chipLbl), "%d", activeBars[0] + 1);
            } else if (activeCount == 2 && chipW >= 24.0) {
                std::snprintf(chipLbl, sizeof(chipLbl), "%d+%d",
                              activeBars[0] + 1, activeBars[1] + 1);
            } else {
                std::snprintf(chipLbl, sizeof(chipLbl), "%d×", activeCount);
            }
            drawTextCentered(cr, chipLbl, sx, 569.0, chipW, 24.0,
                             (chipW < 24.0 || activeCount > 1) ? 9.0 : 11.0,
                             activeCount > 0 ? kBgMain : kTextMuted, true);
            mHits.push_back(HitRegion{sx, 569.0, chipW, 24.0, [this, s] {
                mSelectedStep = s;
                mStepPage = s / kVisibleCols;
            }});
        }
    } else {
        drawTextCentered(cr, "ABLAUF-VORSCHAU", 26.0, 564.0, 868.0, 34.0, 10.5, kTextMuted, true);
    }

    // Blit backbuffer image surface to X11 window
    cairo_surface_flush(static_cast<cairo_surface_t*>(mBackSurface));
    cairo_t* frontCr = cairo_create(static_cast<cairo_surface_t*>(mFrontSurface));
    cairo_set_source_surface(frontCr, static_cast<cairo_surface_t*>(mBackSurface), 0.0, 0.0);
    cairo_paint(frontCr);
    cairo_destroy(frontCr);
    cairo_surface_flush(static_cast<cairo_surface_t*>(mFrontSurface));
    XFlush(static_cast<Display*>(mDisplay));
}

void NicheLooperView::updateSliderFromX(double x) {
    if (mPlugin == nullptr) {
        return;
    }
    if (mDragMode == DragMode::LoopGainSlider) {
        const double sx = mLoopSliderX + 64.0;
        const double sw = std::max(1.0, mLoopSliderW - 104.0);
        const double norm = std::clamp((x - sx) / sw, 0.0, 1.0);
        mPlugin->setParamFromUi(kParamLoopGain, norm);
    } else if (mDragMode == DragMode::RhythmVolSlider) {
        const double sx = mRhythmSliderX + 64.0;
        const double sw = std::max(1.0, mRhythmSliderW - 104.0);
        const double norm = std::clamp((x - sx) / sw, 0.0, 1.0);
        mPlugin->setParamFromUi(kParamRhythmVol, norm);
    }
}

void NicheLooperView::paintMatrixCellAt(double x, double y, bool isInitialClick, bool rightButton) {
    if (mPlugin == nullptr) {
        return;
    }
    LooperEngine& looper = mPlugin->looper();
    const int32_t recBars = looper.recordedBars();
    if (recBars <= 0) {
        return;
    }
    if (x < kMatrixGridX || x >= kMatrixGridX + kMatrixGridW ||
        y < kMatrixBodyY || y >= kMatrixBodyY + kMatrixBodyH) {
        return;
    }
    const int32_t col = std::clamp(static_cast<int32_t>((x - kMatrixGridX) / kMatrixColW),
                                   0, kVisibleCols - 1);
    const int32_t row = std::clamp(static_cast<int32_t>((y - kMatrixBodyY) / kMatrixRowH),
                                   0, kVisibleRows - 1);
    const int32_t step = mStepPage * kVisibleCols + col;
    const int32_t barIdx = mRowOffset + row;
    if (barIdx >= recBars || step >= LooperEngine::kMaxArrangementSteps) {
        return;
    }

    if (isInitialClick) {
        mSelectedStep = step;
        if (step >= looper.arrangementLength()) {
            looper.setArrangementLength(step + 1);
        }
        if (rightButton) {
            const uint32_t curMask = looper.arrangementStepMask(step);
            if ((curMask & LooperEngine::barBit(barIdx)) != 0u) {
                looper.setArrangementStepBar(step, barIdx, false);
            } else {
                looper.setArrangementStepMask(step, 0u);
            }
            mDragPaintValue = 0;
        } else {
            const bool active =
                (looper.arrangementStepMask(step) & LooperEngine::barBit(barIdx)) != 0u;
            const bool enable = !active;
            looper.setArrangementStepBar(step, barIdx, enable);
            mDragPaintValue = enable ? 1 : 0;
        }
        mDragRow = barIdx;
        mLastPaintCol = step;
        mDragMode = DragMode::MatrixPaint;
    } else if (mDragMode == DragMode::MatrixPaint && step != mLastPaintCol) {
        if (mDragPaintValue == 0 && step >= looper.arrangementLength()) {
            mLastPaintCol = step;
            return;
        }
        if (step >= looper.arrangementLength()) {
            looper.setArrangementLength(step + 1);
        }
        looper.setArrangementStepBar(step, mDragRow, mDragPaintValue != 0);
        mSelectedStep = step;
        mLastPaintCol = step;
    }
}

void NicheLooperView::handleMouseDown(double x, double y, unsigned int button) {
    if (button == Button3) {
        paintMatrixCellAt(x, y, true, true);
        return;
    }
    if (button != Button1) {
        return;
    }

    // Check sliders first
    if (x >= mLoopSliderX + 56.0 && x <= mLoopSliderX + mLoopSliderW - 32.0 &&
        y >= 118.0 && y <= 148.0) {
        mDragMode = DragMode::LoopGainSlider;
        updateSliderFromX(x);
        return;
    }
    if (x >= mRhythmSliderX + 56.0 && x <= mRhythmSliderX + mRhythmSliderW - 32.0 &&
        y >= 178.0 && y <= 212.0) {
        mDragMode = DragMode::RhythmVolSlider;
        updateSliderFromX(x);
        return;
    }

    // Check matrix grid
    if (x >= kMatrixGridX && x < kMatrixGridX + kMatrixGridW &&
        y >= kMatrixBodyY && y < kMatrixBodyY + kMatrixBodyH) {
        paintMatrixCellAt(x, y, true, false);
        return;
    }

    // Check buttons / hit regions
    for (auto it = mHits.rbegin(); it != mHits.rend(); ++it) {
        if (it->contains(x, y)) {
            if (it->onClick) {
                it->onClick();
            }
            return;
        }
    }
}

void NicheLooperView::handleMouseMove(double x, double y) {
    if (mDragMode == DragMode::LoopGainSlider || mDragMode == DragMode::RhythmVolSlider) {
        updateSliderFromX(x);
    } else if (mDragMode == DragMode::MatrixPaint) {
        paintMatrixCellAt(x, y, false, false);
    }
}

void NicheLooperView::handleMouseUp() {
    mDragMode = DragMode::None;
    mDragRow = -1;
    mLastPaintCol = -1;
}

void NicheLooperView::handleKeyPress(unsigned long keysym) {
    if (mPlugin == nullptr) {
        return;
    }
    const LooperState st = mPlugin->looper().state();
    switch (keysym) {
        case XK_space:
            if (st == LooperState::Empty || st == LooperState::Stopped) {
                mPlugin->triggerCommandFromUi(LooperCommand::Record);
            } else {
                mPlugin->triggerCommandFromUi(LooperCommand::Stop);
            }
            break;
        case XK_r:
        case XK_R:
            mPlugin->triggerCommandFromUi(LooperCommand::Record);
            break;
        case XK_o:
        case XK_O:
            mPlugin->triggerCommandFromUi(LooperCommand::Overdub);
            break;
        case XK_p:
        case XK_P:
            if (st == LooperState::Playing || st == LooperState::Overdubbing ||
                st == LooperState::Recording) {
                mPlugin->triggerCommandFromUi(LooperCommand::Stop);
            } else {
                mPlugin->triggerCommandFromUi(LooperCommand::Play);
            }
            break;
        case XK_x:
        case XK_X:
            mPlugin->triggerCommandFromUi(LooperCommand::Stop);
            break;
        case XK_c:
        case XK_C:
            mPlugin->triggerCommandFromUi(LooperCommand::Clear);
            break;
        case XK_m:
        case XK_M: {
            const bool muted = mPlugin->getParamNorm(kParamDrumsMute) >= 0.5;
            mPlugin->setParamFromUi(kParamDrumsMute, muted ? 0.0 : 1.0);
            break;
        }
        case XK_n:
        case XK_N: {
            const bool muted = mPlugin->getParamNorm(kParamLoopMute) >= 0.5;
            mPlugin->setParamFromUi(kParamLoopMute, muted ? 0.0 : 1.0);
            break;
        }
        default:
            break;
    }
}

} // namespace nichelooper
