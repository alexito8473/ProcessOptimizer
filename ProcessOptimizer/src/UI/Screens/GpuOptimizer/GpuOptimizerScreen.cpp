#include "GpuOptimizerScreen.h"
#include <imgui.h>
#include "../../Components/Widgets/Widgets.h"

namespace UI::Screens::GpuOptimizer
{
    GpuOptimizerCommand GpuOptimizerScreen::Render(
        const UI::Theme::UiPalette& palette,
        UI::Localization::Language language,
        const ::Optimization::OptimizerState& optimizer,
        bool serviceConnected)
    {
        GpuOptimizerCommand command;

        UI::Widgets::SectionTitle(
            "GPU Optimizer", nullptr, palette);

        UI::Widgets::BeginCard(
            "GpuOptimizerInfo", 0.0f, palette);
        UI::Widgets::MutedText(
            "Optimiza la GPU del proceso en primer plano: "
            "sube su prioridad y frena procesos de segundo "
            "plano que usan mucha GPU. Todo es reversible y "
            "no toca el juego ni el driver.",
            palette);
        UI::Widgets::EndCard();

        UI::Widgets::BeginCard(
            "GpuOptimizer", 0.0f, palette);

        const ::Optimization::GpuOptimizerSnapshot& snap =
            optimizer.gpuOptimizer;

        if (!serviceConnected)
        {
            UI::Widgets::Badge(
                "Servicio requerido",
                palette.Warning, palette);
            UI::Widgets::MutedText(
                "Conecta el servicio para activar.",
                palette);
            UI::Widgets::EndCard();
            return command;
        }

        ImGui::BeginDisabled(!serviceConnected);
        if (UI::Widgets::ToggleButton(
                snap.enabled
                    ? "Desactivar GPU Optimizer"
                    : "Activar GPU Optimizer",
                snap.enabled, palette))
        {
            command.toggle = true;
            command.enabled = !snap.enabled;
        }
        ImGui::EndDisabled();

        ImGui::SameLine();
        UI::Widgets::Badge(
            snap.enabled ? "Activo" : "Inactivo",
            snap.enabled
                ? palette.Success
                : palette.TextMuted,
            palette);

        ImGui::Spacing();
        ImGui::Text(
            "Procesos contenidos: %u",
            snap.containedProcesses);
        ImGui::Text(
            "Revertidos: %u",
            snap.revertedProcesses);
        ImGui::Text(
            "Uso GPU primer plano: %.1f%%",
            snap.foregroundGpuUsagePercent);

        if (!snap.adapterNames.empty())
        {
            ImGui::Spacing();
            ImGui::TextUnformatted("Adaptadores:");
            for (std::size_t i = 0;
                 i < snap.adapterNames.size(); ++i)
            {
                double usage = i < snap.adapterUsagePercent.size()
                    ? snap.adapterUsagePercent[i]
                    : 0.0;
                ImGui::Text(
                    "  %s: %.1f%%",
                    snap.adapterNames[i].c_str(),
                    usage);
            }
        }
        else
        {
            UI::Widgets::MutedText(
                "Sin datos de adaptadores (servicio en "
                "sesion 0 o sin GPU).",
                palette);
        }

        if (snap.hasTemperature)
        {
            ImGui::Text(
                "Temperatura: %.1f C",
                snap.temperatureCelsius);
        }
        else
        {
            UI::Widgets::MutedText(
                "Temperatura: no disponible (requiere "
                "adaptador NVIDIA/AMD/Intel).",
                palette);

        ImGui::Text(
            "Debug: service=%d enabled=%d",
            serviceConnected ? 1 : 0,
            snap.enabled ? 1 : 0);
        }

        if (!snap.status.empty())
            ImGui::TextUnformatted(snap.status.c_str());

        UI::Widgets::EndCard();
        return command;
    }
}
