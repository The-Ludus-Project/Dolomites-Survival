#pragma once

#include "resource_rules.h"

namespace dolomites
{
enum class RecoverySite : uint8
{
    Maintenance,
    Lower
};
enum class RecoveryChoice : uint8
{
    None,
    Warm,
    Continue,
    Overnight,
    Finish
};
enum class RecoveryStatus : uint8
{
    Idle,
    Preview,
    Applied,
    NoFuel,
    NoDaylight,
    NeedsRecovery,
    AlreadyApplied,
    Stale
};

struct RecoveryResources final
{
    uint32 Day = 1;
    uint32 Daylight = DAYLIGHT_RULES.Initial;
    uint32 Fuel = INITIAL_FUEL;
    bool isPlayerTired = false;
    bool isCompanionTired = false;
    bool isGirlTired = false;
    [[nodiscard]] bool operator==(const RecoveryResources&) const noexcept = default;
};

struct RecoveryContext final
{
    RecoverySite Site = RecoverySite::Maintenance;
    RecoveryResources Resources{};
    uint32 Generation = 0;
    [[nodiscard]] bool operator==(const RecoveryContext&) const noexcept = default;
};

struct RecoveryRecord final
{
    RecoverySite Site = RecoverySite::Maintenance;
    RecoveryChoice Choice = RecoveryChoice::None;
    RecoveryResources Before{};
    RecoveryResources After{};
    [[nodiscard]] bool operator==(const RecoveryRecord&) const noexcept = default;
};

// At most three different maintenance choices and one final shelter choice.
inline constexpr usize RECOVERY_RECORD_CAPACITY = 4;
struct RecoveryState final
{
    RecoveryChoice Choice = RecoveryChoice::None;
    RecoveryStatus Status = RecoveryStatus::Idle;
    RecoveryResources Before{};
    RecoveryResources After{};
    RecoveryRecord Records[RECOVERY_RECORD_CAPACITY]{};
    usize Count = 0;
    bool hasPending = false;
    bool hasFinished = false;
    [[nodiscard]] bool operator==(const RecoveryState& other) const noexcept;
};

// Owns proposal identity, revalidation, once-only recovery records and the final outcome.
// The chapter supplies current resources and applies the accepted output atomically.
class Recovery final
{
public:
    void Reset() noexcept;
    void Cancel() noexcept;
    void Offer(RecoveryChoice choice, const RecoveryContext& context) noexcept;
    [[nodiscard]] bool Accept(const RecoveryContext& context, RecoveryResources& outResources) noexcept;
    [[nodiscard]] const RecoveryState& GetState() const noexcept;

private:
    RecoveryState mState;
    RecoveryContext mContext;
};
} // namespace dolomites
