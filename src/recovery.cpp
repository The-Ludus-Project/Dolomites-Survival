#include "recovery.h"

namespace dolomites
{
bool RecoveryState::operator==(const RecoveryState& other) const noexcept
{
    if (Choice != other.Choice || Status != other.Status || Before != other.Before || After != other.After ||
        Count != other.Count || hasPending != other.hasPending || hasFinished != other.hasFinished)
    {
        return false;
    }
    for (usize index = 0; index < RECOVERY_RECORD_CAPACITY; ++index)
    {
        if (Records[index] != other.Records[index])
        {
            return false;
        }
    }
    return true;
}

void Recovery::Reset() noexcept
{
    mState = {};
    mContext = {};
}
void Recovery::Cancel() noexcept
{
    mState.Choice = RecoveryChoice::None;
    mState.Status = RecoveryStatus::Idle;
    mState.hasPending = false;
}
const RecoveryState& Recovery::GetState() const noexcept
{
    return mState;
}

void Recovery::Offer(RecoveryChoice choice, const RecoveryContext& context) noexcept
{
    if (mState.hasFinished == true)
    {
        return;
    }
    Cancel();
    mContext = context;
    mState.Choice = choice;
    mState.Before = context.Resources;
    mState.After = context.Resources;
    for (usize index = 0; index < mState.Count; ++index)
    {
        const RecoveryRecord& record = mState.Records[index];
        if (record.Site == context.Site && record.Choice == choice)
        {
            mState.Status = RecoveryStatus::AlreadyApplied;
            return;
        }
    }
    RecoveryResources& after = mState.After;
    const bool isLower = context.Site == RecoverySite::Lower;
    const bool isAnyoneTired =
        after.isPlayerTired == true || after.isCompanionTired == true || after.isGirlTired == true;
    if (choice == RecoveryChoice::None || (choice == RecoveryChoice::Continue && isLower == true) ||
        (choice == RecoveryChoice::Finish && isLower == false))
    {
        return;
    }
    if (choice == RecoveryChoice::Finish && isAnyoneTired == true)
    {
        mState.Status = RecoveryStatus::NeedsRecovery;
        return;
    }
    if (choice == RecoveryChoice::Warm)
    {
        // A recovered group finishes without heating an empty shelter.
        if (isLower == true && isAnyoneTired == false)
        {
            mState.Choice = RecoveryChoice::Finish;
        }
        else
        {
            if (after.Fuel < WARM_FUEL_COST)
            {
                mState.Status = RecoveryStatus::NoFuel;
                return;
            }
            if (isLower == false && after.Daylight < WARM_DAYLIGHT_COST)
            {
                mState.Status = RecoveryStatus::NoDaylight;
                return;
            }
            after.Fuel -= WARM_FUEL_COST;
            if (isLower == false)
            {
                after.Daylight -= WARM_DAYLIGHT_COST;
            }
            after.isPlayerTired = false;
            after.isCompanionTired = false;
            if (isLower == true)
            {
                after.isGirlTired = false;
            }
        }
    }
    if (choice == RecoveryChoice::Overnight)
    {
        ++after.Day;
        after.Daylight = DAYLIGHT_RULES.Initial;
        after.isPlayerTired = false;
        after.isCompanionTired = false;
        if (isLower == true)
        {
            after.isGirlTired = false;
        }
    }
    mState.Status = RecoveryStatus::Preview;
    mState.hasPending = true;
}

bool Recovery::Accept(const RecoveryContext& context, RecoveryResources& outResources) noexcept
{
    if (mState.hasPending == false || mState.hasFinished == true)
    {
        return false;
    }
    mState.hasPending = false;
    if (context != mContext || mState.Count >= RECOVERY_RECORD_CAPACITY)
    {
        mState.Status = RecoveryStatus::Stale;
        return false;
    }
    mState.Records[mState.Count++] =
    {
        .Site = context.Site,
        .Choice = mState.Choice,
        .Before = mState.Before,
        .After = mState.After,
    };
    outResources = mState.After;
    mState.hasFinished = context.Site == RecoverySite::Lower;
    mState.Status = RecoveryStatus::Applied;
    return true;
}
} // namespace dolomites
