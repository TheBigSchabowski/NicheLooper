#pragma once

#include "NicheLooperPlugin.h"
#include "public.sdk/source/common/pluginview.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace nichelooper {

class NicheLooperView final : public Steinberg::CPluginView,
                              public Steinberg::Linux::IEventHandler,
                              public Steinberg::Linux::ITimerHandler {
public:
    static constexpr int32_t kWidth = 920;
    static constexpr int32_t kHeight = 620;

    explicit NicheLooperView(NicheLooperPlugin* plugin);
    ~NicheLooperView() override;

    // IPlugView
    Steinberg::tresult PLUGIN_API isPlatformTypeSupported(Steinberg::FIDString type) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API attached(void* parent, Steinberg::FIDString type) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API removed() SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API onWheel(float distance) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API canResize() SMTG_OVERRIDE { return Steinberg::kResultFalse; }

    // Linux::IEventHandler
    void PLUGIN_API onFDIsSet(Steinberg::Linux::FileDescriptor fd) SMTG_OVERRIDE;

    // Linux::ITimerHandler
    void PLUGIN_API onTimer() SMTG_OVERRIDE;

    // COM interfaces
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) SMTG_OVERRIDE;
    Steinberg::uint32 PLUGIN_API addRef() SMTG_OVERRIDE { return Steinberg::CPluginView::addRef(); }
    Steinberg::uint32 PLUGIN_API release() SMTG_OVERRIDE { return Steinberg::CPluginView::release(); }

private:
    enum class DragMode {
        None,
        LoopGainSlider,
        RhythmVolSlider,
        MatrixPaint,
    };

    struct HitRegion {
        double x = 0.0;
        double y = 0.0;
        double w = 0.0;
        double h = 0.0;
        std::function<void()> onClick;
        bool contains(double px, double py) const {
            return px >= x && px <= x + w && py >= y && py <= y + h;
        }
    };

    void pumpEvents();
    void paint();
    void handleMouseDown(double x, double y, unsigned int button);
    void handleMouseMove(double x, double y);
    void handleMouseUp();
    void handleKeyPress(unsigned long keysym);
    void updateSliderFromX(double x);
    void paintMatrixCellAt(double x, double y, bool isInitialClick, bool rightButton);

    NicheLooperPlugin* mPlugin = nullptr;
    Steinberg::IPtr<Steinberg::Linux::IRunLoop> mRunLoop;

    // Opaque handles to keep X11/Cairo headers out of the header file
    void* mDisplay = nullptr;       // Display*
    unsigned long mWindow = 0;      // Window
    void* mBackSurface = nullptr;   // cairo_surface_t*
    void* mBackCr = nullptr;        // cairo_t*
    void* mFrontSurface = nullptr;  // cairo_surface_t*

    std::vector<HitRegion> mHits;

    DragMode mDragMode = DragMode::None;
    double mLoopSliderX = 0.0;
    double mLoopSliderW = 1.0;
    double mRhythmSliderX = 0.0;
    double mRhythmSliderW = 1.0;

    int32_t mSelectedStep = 0;
    int32_t mStepPage = 0;      // 0 = steps 1..16, 1 = steps 17..32
    int32_t mRowOffset = 0;     // vertical scroll offset in matrix
    int32_t mDragRow = -1;
    int8_t mDragPaintValue = LooperEngine::kEmptyStep;
    int32_t mLastPaintCol = -1;
};

} // namespace nichelooper
