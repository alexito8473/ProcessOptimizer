#pragma once

#include "OptimizationTypes.h"
#include "Monitoring/ProcessMonitor/ProcessInfo.h"
#include <Windows.h>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace Optimization
{
    class GpuOptimizer
    {
    public:
        using Publisher =
            std::function<void(const GpuOptimizerSnapshot&)>;
        using AuditPublisher =
            std::function<void(const AuditEntry&)>;

        GpuOptimizer(Publisher publisher,
                     AuditPublisher auditPublisher);
        ~GpuOptimizer();

        GpuOptimizer(const GpuOptimizer&) = delete;
        GpuOptimizer& operator=(const GpuOptimizer&) = delete;

        void SetEnabled(bool enabled);
        void OnProcesses(const ProcessSnapshot& snapshot,
                         DWORD foregroundPid);
        void RestoreAll();
        GpuOptimizerSnapshot Snapshot() const;
        void SetAdapterMetrics(
            const std::vector<double>& usage,
            const std::vector<double>& temp,
            const std::vector<std::string>& names);

        void PublishSnapshot();
        void PublishSnapshotLocked();

    private:
        struct InstanceKey
        {
            DWORD processId = 0;
            std::uint64_t startTime = 0;
            bool operator<(const InstanceKey& o) const
            {
                if (processId != o.processId)
                    return processId < o.processId;
                return startTime < o.startTime;
            }
        };
        struct Backup
        {
            std::wstring name;
            int priority = 0;
            bool hasPriority = false;
        };

        bool IsProtected(const std::wstring& name) const;
        bool Contain(const ProcessInfo& process);
        void Restore(const InstanceKey& key, const Backup& backup);

        Publisher publisher_;
        AuditPublisher auditPublisher_;
        mutable std::mutex mutex_;
        bool enabled_ = false;
        std::map<InstanceKey, Backup> backups_;
        std::uint32_t contained_ = 0;
        std::uint32_t reverted_ = 0;
        double foregroundGpu_ = 0.0;
        std::vector<double> adapterUsage_;
        std::vector<double> adapterTemp_;
        std::vector<std::string> adapterNames_;
        std::string status_ = "Desactivado";
    };
}
