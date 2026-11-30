#pragma once

#include "../../Localization/Localization.h"
#include "../../Theme/Theme.h"
#include "Optimization/OptimizationTypes.h"

namespace UI::Screens::GpuOptimizer
{
    struct GpuOptimizerCommand
    {
        bool toggle = false;
        bool enabled = false;
    };

    class GpuOptimizerScreen
    {
    public:
        static GpuOptimizerCommand Render(
            const UI::Theme::UiPalette& palette,
            UI::Localization::Language language,
            const ::Optimization::OptimizerState& optimizer,
            bool serviceConnected);
    };
}
