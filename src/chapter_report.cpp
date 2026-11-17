#include "chapter_report.h"

#include <cstdio>

namespace dolomites
{
namespace
{
class ReportWriter final
{
public:
    [[nodiscard]] bool Add(const char* line) noexcept
    {
        return Text.Count < REPORT_LINE_COUNT &&
               Text.Lines[Text.Count++].TryAssign(line) == ludus::foundation::StringStatus::Ok;
    }
    template <typename... Values>
    [[nodiscard]] bool Add(const char* format, Values... values) noexcept
    {
        char bytes[REPORT_LINE_BYTES + 1]{};
        const int count = std::snprintf(bytes, sizeof(bytes), format, values...);
        if (count < 0 || static_cast<usize>(count) > REPORT_LINE_BYTES || Text.Count >= REPORT_LINE_COUNT)
        {
            return false;
        }
        return Text.Lines[Text.Count++].TryAssign({bytes, static_cast<usize>(count)}) ==
               ludus::foundation::StringStatus::Ok;
    }
    [[nodiscard]] bool Resources(const char* label, const RecoveryResources& resources) noexcept
    {
        return Add("%s: day %u | daylight %u | fuel %u", label, resources.Day, resources.Daylight, resources.Fuel);
    }
    ShelterText Text;
};

[[nodiscard]] const char* GetChoiceName(RecoveryChoice choice) noexcept
{
    switch (choice)
    {
        case RecoveryChoice::Warm:
            return "Warm recovery";
        case RecoveryChoice::Continue:
            return "Continue with current load";
        case RecoveryChoice::Overnight:
            return "Cold overnight rest";
        case RecoveryChoice::Finish:
            return "Finish without heating";
        case RecoveryChoice::None:
            return "Choose recovery";
    }
    return "Choose recovery";
}

[[nodiscard]] bool WriteOutcome(const TrailState& state, ReportWriter& inoutWriter) noexcept
{
    const RecoveryState& recovery = state.Recovery;
    if (state.ReportPage == 0)
    {
        return inoutWriter.Add("Chapter complete - outcome (1/3)") &&
               inoutWriter.Add("Playing: %s | bag: %s",
                               state.Profile == PlayableProfile::Widow ? "Irish widow" : "Ghanaian technician",
                               state.Holder == BagHolder::Player ? "player" : "companion") &&
               inoutWriter.Add("Final: day %u | daylight %u | fuel %u", state.Day, state.Daylight, state.Fuel) &&
               inoutWriter.Add("Adults recovered | girl recovered | all three sheltered") &&
               inoutWriter.Add("Completed legs: %zu / %zu | overnight delays: %u",
                               state.CompletedCount,
                               CHAPTER_LEG_COUNT,
                               state.Day - 1) &&
               inoutWriter.Add("Shutter: %s | cord: %s",
                               state.Shutter == ShutterPhase::Repaired ? "repaired" : "skipped (-1 fuel)",
                               state.Cord == RepairCord::Used      ? "used"
                               : state.Cord == RepairCord::Carried ? "packed"
                                                                   : "left on shelf") &&
               inoutWriter.Add("Next departure: no adult pause or girl recovery outstanding.") &&
               inoutWriter.Add("Every overnight rest delays arrival by one calendar day.") &&
               inoutWriter.Add("Tab Cost breakdown / shelter decisions | R Restart chapter");
    }
    if (state.ReportPage == 1)
    {
        const CompletedLeg& first = state.Ledger[0];
        const CompletedLeg& second = state.Ledger[1];
        return inoutWriter.Add("Chapter report - leg arrivals (2/3)") &&
               inoutWriter.Add("Refuge -> hut: %s | bag: %s",
                               first.FirstRoute == Route::Short ? "short" : "long",
                               first.Holder == BagHolder::Player ? "player" : "companion") &&
               inoutWriter.Add("Arrival: day %u | daylight %u | fuel %u", first.Day, first.Daylight, first.Fuel) &&
               inoutWriter.Add("First route: -%u daylight | tired: player %s, companion %s",
                               first.RouteDaylightSpent,
                               first.doesPlayerNeedRest == true ? "yes" : "no",
                               first.doesCompanionNeedRest == true ? "yes" : "no") &&
               inoutWriter.Add("Hut -> lower shelter: %s | bag: %s",
                               second.NextRoute == OnwardRoute::Marked ? "verified marked" : "service",
                               second.Holder == BagHolder::Player ? "player" : "companion") &&
               inoutWriter.Add("Arrival: day %u | daylight %u | fuel %u", second.Day, second.Daylight, second.Fuel) &&
               inoutWriter.Add("Onward daylight: route %u + adult pause %u + girl rest %u = %u",
                               second.RouteDaylightSpent,
                               second.AdultPauseDaylightSpent,
                               second.GirlRestDaylightSpent,
                               second.DaylightSpent) &&
               inoutWriter.Add("Girl at arrival: %s",
                               second.doesGirlNeedRest == true ? "needed lower-shelter recovery"
                                                               : "recovered at the alcove") &&
               inoutWriter.Add("Travel paid once. See page 3 for shelter recovery and overnight delays.") &&
               inoutWriter.Add("Tab Shelter decisions | R Restart chapter");
    }
    if (inoutWriter.Add("Chapter report - shelter decisions (3/3)") == false)
    {
        return false;
    }
    for (usize index = 0; index < recovery.Count; ++index)
    {
        const RecoveryRecord& record = recovery.Records[index];
        if (inoutWriter.Add("%s: %s",
                            record.Site == RecoverySite::Maintenance ? "Hut" : "Lower",
                            GetChoiceName(record.Choice)) == false ||
            inoutWriter.Add("Day %u->%u | daylight %u->%u | fuel %u->%u",
                            record.Before.Day,
                            record.After.Day,
                            record.Before.Daylight,
                            record.After.Daylight,
                            record.Before.Fuel,
                            record.After.Fuel) == false)
        {
            return false;
        }
    }
    return inoutWriter.Add("Warm hut: -1 fuel, -1 daylight. Warm lower: -1 fuel if needed.") &&
           inoutWriter.Add("Cold overnight: no fuel; next day starts with %u daylight.", DAYLIGHT_RULES.Initial) &&
           inoutWriter.Add("Tab Final outcome | R Restart chapter");
}
} // namespace

bool ShelterText::operator==(const ShelterText& other) const noexcept
{
    if (Count != other.Count || isModal != other.isModal)
    {
        return false;
    }
    for (usize index = 0; index < Count; ++index)
    {
        if (Lines[index].GetView() != other.Lines[index].GetView())
        {
            return false;
        }
    }
    return true;
}

bool MakeShelterText(const TrailState& state, ShelterText& outText) noexcept
{
    ReportWriter writer;
    const RecoveryState& recovery = state.Recovery;
    bool isReady = true;
    if (recovery.hasFinished == true)
    {
        writer.Text.isModal = true;
        isReady = WriteOutcome(state, writer);
    }
    else if (recovery.hasPending == true)
    {
        writer.Text.isModal = true;
        const RecoveryResources& after = recovery.After;
        const uint32 pauseCost = after.isPlayerTired == true || after.isCompanionTired == true ? FATIGUE_PAUSE_COST : 0;
        isReady =
            writer.Add("%s - %s",
                       state.Phase == ChapterPhase::MaintenanceHut ? "Hut" : "Lower shelter",
                       GetChoiceName(recovery.Choice)) &&
            writer.Resources("Before", recovery.Before) && writer.Resources("After confirmation", after) &&
            writer.Add("Adults after: player %s | companion %s",
                       after.isPlayerTired == true ? "needs rest" : "ready",
                       after.isCompanionTired == true ? "needs rest" : "ready") &&
            writer.Add("Girl after: %s", after.isGirlTired == true ? "still needs recovery" : "no rest outstanding") &&
            (state.Phase == ChapterPhase::LowerShelter
                 ? writer.Add("Confirm recovery to finish the chapter and see its outcome.")
                 : writer.Add("Next routes: marked %u + pause %u; service %u + pause %u.",
                              MARKED_LINE_COST,
                              pauseCost,
                              SERVICE_PATH_COST,
                              pauseCost) &&
                       writer.Add(state.hasVerifiedMarkedLine == true
                                      ? "Marked line verified against the girl's landmark."
                                      : "Marked line unverified. Listen to the girl before taking it.")) &&
            writer.Add("Nothing spent yet. F Confirm / Q Cancel | T / G Show again");
    }
    else
    {
        switch (recovery.Status)
        {
            case RecoveryStatus::NoFuel:
                isReady = writer.Add("No fuel for heating. N Preview free cold overnight recovery.");
                break;
            case RecoveryStatus::NoDaylight:
                isReady = writer.Add("No daylight for warm recovery. N Preview an overnight rest.");
                break;
            case RecoveryStatus::NeedsRecovery:
                isReady = writer.Add("Girl still needs recovery. B Preview heating / N Cold overnight.");
                break;
            case RecoveryStatus::AlreadyApplied:
                isReady = writer.Add("That shelter choice was already accepted; no repeat charge.");
                break;
            case RecoveryStatus::Stale:
                isReady = writer.Add("The proposal changed. B / V / N Choose again before F.");
                break;
            case RecoveryStatus::Applied:
                isReady = writer.Add("Accepted: %s. B Warm / V Continue / N Overnight", GetChoiceName(recovery.Choice));
                break;
            case RecoveryStatus::Idle:
            case RecoveryStatus::Preview:
                break;
        }
    }
    if (isReady == true)
    {
        outText = writer.Text;
    }
    return isReady;
}
} // namespace dolomites
