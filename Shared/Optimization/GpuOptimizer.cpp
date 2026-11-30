#include "GpuOptimizer.h"

#include <algorithm>
#include <cstdio>

namespace Optimization
{
    namespace
    {
        typedef enum _D3DKMT_SCHEDULINGPRIORITYCLASS {
            D3DKMT_SCHEDULINGPRIORITYCLASS_IDLE = 0,
            D3DKMT_SCHEDULINGPRIORITYCLASS_BELOW_NORMAL = 1,
            D3DKMT_SCHEDULINGPRIORITYCLASS_NORMAL = 2,
            D3DKMT_SCHEDULINGPRIORITYCLASS_ABOVE_NORMAL = 3,
            D3DKMT_SCHEDULINGPRIORITYCLASS_HIGH = 4,
            D3DKMT_SCHEDULINGPRIORITYCLASS_REALTIME = 5
        } D3DKMT_SCHEDULINGPRIORITYCLASS;

        void TrySetForegroundGpuPriority(DWORD pid)
        {
            if (pid == 0)
                return;
            HMODULE gdi = GetModuleHandleW(L"gdi32.dll");
            if (!gdi)
                gdi = LoadLibraryW(L"gdi32.dll");
            if (!gdi)
                return;
            typedef LONG (WINAPI *PFN)(HANDLE, D3DKMT_SCHEDULINGPRIORITYCLASS);
            auto fn = reinterpret_cast<PFN>(
                GetProcAddress(gdi,
                    "D3DKMTSetProcessSchedulingPriorityClass"));
            if (!fn)
                return;
            HANDLE h = OpenProcess(
                PROCESS_SET_INFORMATION, FALSE, pid);
            if (!h)
                return;
            fn(h, D3DKMT_SCHEDULINGPRIORITYCLASS_ABOVE_NORMAL);
            CloseHandle(h);
        }

        std::string TargetText(
            DWORD processId, std::uint64_t startTime,
            const std::wstring& name)
        {
            char buffer[160]{};
            std::snprintf(
                buffer, sizeof(buffer),
                "%ls (PID %lu, inicio %llu)",
                name.c_str(), processId,
                static_cast<unsigned long long>(startTime));
            return buffer;
        }

        bool IsProtectedName(const std::wstring& name)
        {
            std::wstring lower = name;
            std::transform(lower.begin(), lower.end(),
                           lower.begin(), ::towlower);
            const wchar_t* protectedNames[] = {
                L"system", L"csrss.exe", L"winlogon.exe",
                L"services.exe", L"lsass.exe", L"svchost.exe",
                L"processoptimizer.service.exe",
                L"processoptimizer.ui.exe",
                L"processoptimizer.tray.exe",
                L"discord.exe", L"discordcanary.exe",
                L"discordptb.exe", L"zoom.exe", L"teams.exe",
                L"ms-teams.exe", L"slack.exe", L"skype.exe",
                L"obs64.exe", L"obs32.exe" };
            for (const wchar_t* n : protectedNames)
            {
                if (lower.find(n) != std::wstring::npos)
                    return true;
            }
            return false;
        }
    }

    GpuOptimizer::GpuOptimizer(Publisher publisher,
                               AuditPublisher auditPublisher)
        : publisher_(std::move(publisher)),
          auditPublisher_(std::move(auditPublisher))
    {
    }

    GpuOptimizer::~GpuOptimizer()
    {
        RestoreAll();
    }

    void GpuOptimizer::SetEnabled(bool enabled)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (enabled_ == enabled)
                return;
            enabled_ = enabled;
            if (!enabled)
            {
                for (const auto& entry : backups_)
                    Restore(entry.first, entry.second);
                backups_.clear();
                contained_ = 0;
                status_ = "Desactivado";
            }
            else
            {
                status_ = "Activado: contencion GPU conservadora";
            }
        }
        PublishSnapshot();
    }

    void GpuOptimizer::OnProcesses(
        const ProcessSnapshot& snapshot,
        DWORD foregroundPid)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!enabled_)
            return;

        foregroundGpu_ = 0.0;
        for (const auto& p : snapshot.processes)
        {
            if (p.processId == foregroundPid)
                foregroundGpu_ = p.gpuUsagePercent;
        }
        if (enabled_ && foregroundPid != 0)
            TrySetForegroundGpuPriority(foregroundPid);

        std::set<InstanceKey> wanted;
        for (const auto& process : snapshot.processes)
        {
            if (process.processId == 0 ||
                process.processId == foregroundPid ||
                IsProtectedName(process.name) ||
                process.gpuUsagePercent < 5.0)
            {
                continue;
            }
            wanted.insert({ process.processId,
                           process.startTime100ns });
        }

        // Restore stale
        for (auto it = backups_.begin();
             it != backups_.end();)
        {
            if (wanted.count(it->first) == 0)
            {
                Restore(it->first, it->second);
                it = backups_.erase(it);
                ++reverted_;
            }
            else
                ++it;
        }

        // Contain new
        for (const auto& process : snapshot.processes)
        {
            InstanceKey key{ process.processId,
                             process.startTime100ns };
            if (wanted.count(key) == 0 ||
                backups_.find(key) != backups_.end())
                continue;
            if (Contain(process))
                ++contained_;
        }

        contained_ = static_cast<std::uint32_t>(
            backups_.size());
        status_ = contained_ == 0
            ? "Sin procesos GPU ruidosos"
            : "Contencion GPU activa sobre " +
                  std::to_string(contained_) +
                  " proceso(s)";
        PublishSnapshotLocked();
    }

    void GpuOptimizer::RestoreAll()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& entry : backups_)
            Restore(entry.first, entry.second);
        backups_.clear();
        contained_ = 0;
        status_ = "Todo restaurado";
        PublishSnapshotLocked();
    }

    void GpuOptimizer::SetAdapterMetrics(
        const std::vector<double>& usage,
        const std::vector<double>& temp,
        const std::vector<std::string>& names)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        adapterUsage_ = usage;
        adapterTemp_ = temp;
        adapterNames_ = names;
        PublishSnapshotLocked();
    }

    GpuOptimizerSnapshot GpuOptimizer::Snapshot() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        GpuOptimizerSnapshot s{};
        s.enabled = enabled_;
        s.containedProcesses = contained_;
        s.revertedProcesses = reverted_;
        s.foregroundGpuUsagePercent = foregroundGpu_;
        s.adapterUsagePercent = adapterUsage_;
        s.adapterTemperatureCelsius = adapterTemp_;
        s.adapterNames = adapterNames_;
        s.status = status_;
        return s;
    }

    bool GpuOptimizer::IsProtected(
        const std::wstring& name) const
    {
        return IsProtectedName(name);
    }

    bool GpuOptimizer::Contain(const ProcessInfo& process)
    {
        HANDLE handle = OpenProcess(
            PROCESS_QUERY_LIMITED_INFORMATION |
                PROCESS_SET_INFORMATION,
            FALSE, process.processId);
        if (!handle)
            return false;

        InstanceKey key{ process.processId,
                         process.startTime100ns };
        Backup backup;
        backup.name = process.name;

        const int currentPriority = GetPriorityClass(handle);
        if (currentPriority != 0 &&
            currentPriority > BELOW_NORMAL_PRIORITY_CLASS)
        {
            backup.hasPriority = true;
            backup.priority = currentPriority;
            if (SetPriorityClass(
                    handle, BELOW_NORMAL_PRIORITY_CLASS))
            {
                CloseHandle(handle);
                backups_[key] = backup;
                if (auditPublisher_)
                {
                    AuditEntry entry{};
                    entry.timeMs = GetTickCount64();
                    entry.action = "Contencion GPU";
                    entry.target = TargetText(
                        key.processId, key.startTime,
                        backup.name);
                    entry.detail =
                        "Prioridad baja (GPU ruidosa)";
                    auditPublisher_(entry);
                }
                return true;
            }
        }
        CloseHandle(handle);
        return false;
    }

    void GpuOptimizer::Restore(
        const InstanceKey& key, const Backup& backup)
    {
        HANDLE handle = OpenProcess(
            PROCESS_QUERY_LIMITED_INFORMATION |
                PROCESS_SET_INFORMATION,
            FALSE, key.processId);
        if (!handle)
            return;
        if (backup.hasPriority)
            SetPriorityClass(handle, backup.priority);
        CloseHandle(handle);
    }

    void GpuOptimizer::PublishSnapshot()
    {
        auto snap = Snapshot();
        if (publisher_)
            publisher_(snap);
    }

    void GpuOptimizer::PublishSnapshotLocked()
    {
        // assumes mutex held
        GpuOptimizerSnapshot s{};
        s.enabled = enabled_;
        s.containedProcesses = contained_;
        s.revertedProcesses = reverted_;
        s.foregroundGpuUsagePercent = foregroundGpu_;
        s.adapterUsagePercent = adapterUsage_;
        s.adapterTemperatureCelsius = adapterTemp_;
        s.adapterNames = adapterNames_;
        s.status = status_;
        if (publisher_)
            publisher_(s);
    }

}
