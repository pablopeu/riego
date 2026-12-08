#include <unity.h>
#include <initializer_list>
#include "controller.h"
#include "access.h"
#include "program_store.h"
#include "portal_dns.h"
#include "recovery_button.h"

namespace {
constexpr int64_t Day = 20793;
constexpr int64_t Turn = Day * DaySeconds - BuenosAiresOffset + 390 * 60;

Schedule recorded;
ResumePoint recordedResume;
bool allowSave;
int saves;
uint8_t zone;
uint32_t dayAtFirstValve;
Controller *active;

bool save(const Schedule &value, const ResumePoint &resume) {
    ++saves;
    if (!allowSave) return false;
    recorded = value;
    recordedResume = resume;
    return true;
}

void outputs(uint8_t value) {
    if (value == 1) dayAtFirstValve = recorded.lastDay;
    zone = value;
}

Schedule enabled() {
    Schedule program;
    program.enabled = 1;
    program.zone1 = program.zone2 = 1;
    return program;
}

void tick(uint32_t ms, int64_t wall, bool correction = false) {
    active->tick(ms, wall, correction);
}

void startAutomatic(Controller &irrigation, uint32_t start = 1000) {
    active = &irrigation;
    tick(start - 100, Turn - 1);
    tick(start, Turn);
    TEST_ASSERT_EQUAL(1, zone);
}

void offlineSequenceAndGap() {
    Controller irrigation(enabled(), save, outputs);
    startAutomatic(irrigation);
    TEST_ASSERT_EQUAL(Day, dayAtFirstValve);
    tick(60999, InvalidTime);
    TEST_ASSERT_EQUAL(1, zone);
    tick(61000, InvalidTime);
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_EQUAL(static_cast<int>(Phase::Gap), static_cast<int>(irrigation.phase()));
    tick(61999, InvalidTime);
    TEST_ASSERT_EQUAL(0, zone);
    tick(62000, InvalidTime);
    TEST_ASSERT_EQUAL(2, zone);
    tick(122000, InvalidTime);
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_EQUAL(2, saves);
}

void naturalAutomaticCompletionHappensOnceAfterBothZones() {
    Controller irrigation(enabled(), save, outputs);
    const auto tickCycle = [&](uint32_t ms, int64_t wall) {
        return static_cast<int>(irrigation.tick(ms, wall));
    };
    const auto none = static_cast<int>(Cycle::None);
    TEST_ASSERT_EQUAL(none, tickCycle(0, Turn - 1));
    TEST_ASSERT_EQUAL(none, tickCycle(1000, Turn));
    TEST_ASSERT_EQUAL(none, tickCycle(61000, Turn + 60));
    TEST_ASSERT_EQUAL(none, tickCycle(62000, Turn + 61));
    TEST_ASSERT_EQUAL(none, tickCycle(121999, Turn + 120));
    TEST_ASSERT_EQUAL(static_cast<int>(Cycle::Automatic), tickCycle(122000, Turn + 121));
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_EQUAL(none, tickCycle(180000, Turn + 179));
    TEST_ASSERT_EQUAL(none, tickCycle(240000, Turn + 239));
}

void stoppedAndRebootedCyclesDoNotReportCompletion() {
    Controller irrigation(enabled(), save, outputs);
    startAutomatic(irrigation);
    irrigation.apply({Action::Stop}, 2000, Turn + 1);
    TEST_ASSERT_EQUAL(static_cast<int>(Cycle::None), static_cast<int>(irrigation.tick(130000, Turn + 129)));

    Controller restarted(recorded, save, outputs);
    TEST_ASSERT_EQUAL(static_cast<int>(Cycle::None), static_cast<int>(restarted.tick(0, Turn + 2)));
    TEST_ASSERT_EQUAL(static_cast<int>(Cycle::None), static_cast<int>(restarted.tick(130000, Turn + 132)));

    restarted.apply({Action::Manual, 1}, 140000, Turn + 140);
    TEST_ASSERT_EQUAL(static_cast<int>(Cycle::Manual), static_cast<int>(restarted.tick(200000, Turn + 200)));
    TEST_ASSERT_EQUAL(static_cast<int>(Cycle::None), static_cast<int>(restarted.tick(201000, Turn + 201)));

    restarted.apply({Action::Manual, 2}, 210000, Turn + 210);
    restarted.apply({Action::Pause}, 220000, Turn + 220);
    TEST_ASSERT_EQUAL(static_cast<int>(Cycle::None), static_cast<int>(restarted.tick(280000, Turn + 280)));
}

void defaultsPausedAndManualAllowed() {
    Schedule program;
    program.zone2 = 1;
    Controller irrigation(program, save, outputs);
    irrigation.tick(0, Turn - 1);
    irrigation.tick(1000, Turn);
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_EQUAL(InvalidTime, irrigation.nextTurn());
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Ok),
                      static_cast<int>(irrigation.apply({Action::Manual, 2}, 1100, InvalidTime)));
    TEST_ASSERT_EQUAL(2, zone);
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Busy),
                      static_cast<int>(irrigation.apply({Action::Manual, 1}, 1200, Turn)));
    irrigation.tick(61100, InvalidTime);
    TEST_ASSERT_EQUAL(0, zone);
}

void stopRetainsModePausePersists() {
    Controller irrigation(enabled(), save, outputs);
    startAutomatic(irrigation);
    irrigation.apply({Action::Stop}, 1200, Turn);
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_EQUAL(1, recorded.enabled);
    irrigation.apply({Action::Manual, 2}, 1300, Turn);
    irrigation.apply({Action::Pause}, 1400, Turn);
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_EQUAL(0, recorded.enabled);
    Controller reboot(recorded, save, outputs);
    reboot.tick(1, Turn + DaySeconds - 1);
    reboot.tick(2, Turn + DaySeconds);
    TEST_ASSERT_EQUAL(0, zone);
}

void manualOverlapSkipsAutomatic() {
    Controller irrigation(enabled(), save, outputs);
    irrigation.tick(0, Turn - 60);
    irrigation.apply({Action::Manual, 2}, 1, Turn - 60);
    irrigation.tick(60001, Turn);
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_EQUAL(0, saves);
    TEST_ASSERT_EQUAL(Turn + DaySeconds, irrigation.nextTurn());
}

void invalidRtcBlocksAndRecoverySkipsMinute() {
    Controller irrigation(enabled(), save, outputs);
    irrigation.tick(0, InvalidTime);
    TEST_ASSERT_EQUAL(InvalidTime, irrigation.nextTurn());
    irrigation.tick(1000, Turn + 1, true);
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_EQUAL(Turn + DaySeconds, irrigation.nextTurn());
}

void rebootInScheduledMinute() {
    for (int seconds : {0, 1, 59}) {
        Controller irrigation(enabled(), save, outputs);
        irrigation.tick(0, Turn + seconds);
        irrigation.tick(1000, Turn + seconds + 1);
        TEST_ASSERT_EQUAL(0, zone);
        TEST_ASSERT_EQUAL(Turn + DaySeconds, irrigation.nextTurn());
    }
}

void resetDuringCycle() {
    Controller irrigation(enabled(), save, outputs);
    startAutomatic(irrigation);
    outputs(0); // El setup apaga los GPIO antes de cargar la configuración guardada.
    Controller reboot(recorded, save, outputs);
    reboot.tick(0, Turn + 10);
    reboot.tick(100, Turn - 1, true);
    reboot.tick(1100, Turn);
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_EQUAL(Turn + DaySeconds, reboot.nextTurn());
    reboot.tick(2000, Turn + DaySeconds - 1, true);
    reboot.tick(3000, Turn + DaySeconds);
    TEST_ASSERT_EQUAL(1, zone);
    TEST_ASSERT_EQUAL(Day + 1, recorded.lastDay);
}

void shortCutResumesZone1AndKeepsTheOriginalZone2Duration() {
    Controller irrigation(enabled(), save, outputs);
    startAutomatic(irrigation);
    tick(11000, Turn + 10);
    irrigation.apply({Action::Program, 420, 5, 6, 0x7f}, 11200, Turn + 10);
    TEST_ASSERT_EQUAL(39000, recordedResume.remainingMs);
    TEST_ASSERT_EQUAL(1, recordedResume.zone2Minutes);

    outputs(0);
    Controller reboot(recorded, save, outputs, recordedResume);
    TEST_ASSERT_TRUE(reboot.restore(0, Turn + 40, true));
    TEST_ASSERT_EQUAL(1, zone);
    TEST_ASSERT_EQUAL(39000, reboot.remaining(0));
    TEST_ASSERT_EQUAL(Day, recorded.lastDay);
    TEST_ASSERT_EQUAL(420, recorded.minute);
    TEST_ASSERT_EQUAL(6, recorded.zone2);
    reboot.tick(39000, Turn + 79);
    TEST_ASSERT_EQUAL(0, zone);
    reboot.tick(39999, Turn + 79);
    TEST_ASSERT_EQUAL(0, zone);
    reboot.tick(40000, Turn + 80);
    TEST_ASSERT_EQUAL(2, zone);
    TEST_ASSERT_EQUAL(60000, reboot.remaining(40000));
    TEST_ASSERT_EQUAL(static_cast<int>(Cycle::Automatic), static_cast<int>(reboot.tick(100000, Turn + 140)));
    TEST_ASSERT_EQUAL(static_cast<int>(Phase::Idle), static_cast<int>(recordedResume.phase));
}

void shortCutInTheGapWaitsBeforeStartingZone2() {
    Controller irrigation(enabled(), save, outputs);
    startAutomatic(irrigation);
    tick(61000, Turn + 60);
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_EQUAL(static_cast<int>(Phase::Gap), static_cast<int>(recordedResume.phase));

    Controller reboot(recorded, save, outputs, recordedResume);
    TEST_ASSERT_TRUE(reboot.restore(0, Turn + 90, true));
    reboot.tick(999, Turn + 90);
    TEST_ASSERT_EQUAL(0, zone);
    reboot.tick(1000, Turn + 91);
    TEST_ASSERT_EQUAL(2, zone);
    TEST_ASSERT_EQUAL(60000, reboot.remaining(1000));
}

void shortCutResumesZone2WithoutRepeatingZone1() {
    Controller irrigation(enabled(), save, outputs);
    startAutomatic(irrigation);
    tick(61000, Turn + 60);
    tick(62000, Turn + 61);
    tick(82000, Turn + 81);

    outputs(0);
    Controller reboot(recorded, save, outputs, recordedResume);
    TEST_ASSERT_TRUE(reboot.restore(0, Turn + 111, true));
    TEST_ASSERT_EQUAL(2, zone);
    TEST_ASSERT_EQUAL(29000, reboot.remaining(0));
    TEST_ASSERT_EQUAL(static_cast<int>(Cycle::Automatic), static_cast<int>(reboot.tick(29000, Turn + 140)));
    TEST_ASSERT_EQUAL(0, zone);
}

void longCutInvalidRtcAndSoftwareResetDoNotResume() {
    Controller irrigation(enabled(), save, outputs);
    startAutomatic(irrigation);
    const Schedule saved = recorded;
    const ResumePoint progress = recordedResume;
    outputs(0);

    for (const auto now : {InvalidTime, Turn - 1, Turn + 60, Turn + 1000}) {
        Controller reboot(saved, save, outputs, progress);
        TEST_ASSERT_FALSE(reboot.restore(0, now, true));
        TEST_ASSERT_EQUAL(0, zone);
        TEST_ASSERT_EQUAL(static_cast<int>(Phase::Idle), static_cast<int>(recordedResume.phase));
    }
    Controller softwareReset(saved, save, outputs, progress);
    TEST_ASSERT_FALSE(softwareReset.restore(0, Turn + 12, false));
    TEST_ASSERT_EQUAL(0, zone);
    Controller nearLimit(saved, save, outputs, progress);
    TEST_ASSERT_TRUE(nearLimit.restore(0, Turn + 59, true));
    TEST_ASSERT_EQUAL(1, zone);
}

void stoppingAnAutomaticCycleAndCuttingAManualCycleDoNotResume() {
    Controller irrigation(enabled(), save, outputs);
    startAutomatic(irrigation);
    irrigation.apply({Action::Stop}, 10000, Turn + 9);
    TEST_ASSERT_EQUAL(static_cast<int>(Phase::Idle), static_cast<int>(recordedResume.phase));

    irrigation.apply({Action::Manual, 1}, 11000, Turn + 10);
    outputs(0);
    Controller reboot(recorded, save, outputs, recordedResume);
    TEST_ASSERT_FALSE(reboot.restore(0, Turn + 40, true));
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_EQUAL(Turn + DaySeconds, reboot.nextTurn());
}

void failedCheckpointStopsTheValveAndFailedRestoreLeavesItOff() {
    Controller irrigation(enabled(), save, outputs);
    startAutomatic(irrigation);
    allowSave = false;
    tick(11000, Turn + 10);
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_TRUE(irrigation.storageError());

    Controller reboot(recorded, save, outputs, recordedResume);
    TEST_ASSERT_FALSE(reboot.restore(0, Turn + 30, true));
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_TRUE(reboot.storageError());
}

void failsClosedIfStartCannotBeSaved() {
    Controller irrigation(enabled(), save, outputs);
    allowSave = false;
    irrigation.tick(0, Turn - 1);
    irrigation.tick(1000, Turn);
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_TRUE(irrigation.storageError());
    TEST_ASSERT_EQUAL(Turn + DaySeconds, irrigation.nextTurn());
    allowSave = true;
    irrigation.tick(1200, Turn);
    TEST_ASSERT_EQUAL(0, zone);
}

void correctionAndMissedTurns() {
    Controller irrigation(enabled(), save, outputs);
    irrigation.tick(0, Turn - 10);
    irrigation.tick(1000, Turn + 1, true);
    TEST_ASSERT_EQUAL(0, zone);
    irrigation.tick(3000, Turn + DaySeconds + 10);
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_EQUAL(Turn + DaySeconds * 2, irrigation.nextTurn());
}

void enableAndProgramUseNextFutureTurn() {
    Controller irrigation({}, save, outputs);
    irrigation.apply({Action::Enable}, 0, Turn);
    TEST_ASSERT_EQUAL(Turn + DaySeconds, irrigation.nextTurn());
    irrigation.apply({Action::Program, 391, 10, 15, 0x7f}, 1000, Turn + 59);
    TEST_ASSERT_EQUAL(Turn + 60, irrigation.nextTurn());
    irrigation.apply({Action::Program, 392, 3, 4, 0x7f}, 2000, Turn + 120);
    TEST_ASSERT_EQUAL(Turn + 120 + DaySeconds, irrigation.nextTurn());
    TEST_ASSERT_EQUAL(1, recorded.enabled);
    TEST_ASSERT_EQUAL(3, recorded.zone1);
    TEST_ASSERT_EQUAL(4, recorded.zone2);
}

void runKeepsOriginalDurationsAcrossMillisWrap() {
    const uint32_t start = UINT32_MAX - 500;
    Controller irrigation(enabled(), save, outputs);
    startAutomatic(irrigation, start);
    irrigation.apply({Action::Program, 390, 10, 12, 0x7f}, start + 100, Turn);
    tick(start + 60000, Turn + 60);
    TEST_ASSERT_EQUAL(0, zone);
    tick(start + 61000, Turn + 61);
    TEST_ASSERT_EQUAL(2, zone);
    tick(start + 121000, Turn + 121);
    TEST_ASSERT_EQUAL(0, zone);
}

void weeklyCalendarCrossesSundayAndMidnight() {
    constexpr int64_t Sunday = 20793; // 2026-12-06, hora local.
    const int64_t midnight = Sunday * DaySeconds - BuenosAiresOffset;
    Schedule schedule = enabled();
    schedule.minute = 0;
    schedule.days = (1 << 6) | 1;
    Controller irrigation(schedule, save, outputs);
    irrigation.tick(0, midnight - 1);
    TEST_ASSERT_EQUAL(midnight, irrigation.nextTurn());
    irrigation.tick(1000, midnight);
    TEST_ASSERT_EQUAL(1, zone);
    TEST_ASSERT_EQUAL(Sunday, recorded.lastDay);
    TEST_ASSERT_EQUAL(midnight + DaySeconds, irrigation.nextTurn());
    irrigation.apply({Action::Stop}, 2000, midnight);
    irrigation.tick(3000, midnight + DaySeconds);
    TEST_ASSERT_EQUAL(1, zone);
    TEST_ASSERT_EQUAL(Sunday + 1, recorded.lastDay);
    TEST_ASSERT_EQUAL(midnight + 7 * DaySeconds, irrigation.nextTurn());
}

void scheduleWithNoDaysAndEnableNeverStartsRetroactively() {
    Schedule schedule = enabled();
    schedule.days = 0;
    Controller irrigation(schedule, save, outputs);
    irrigation.tick(0, Turn - 1);
    TEST_ASSERT_EQUAL(InvalidTime, irrigation.nextTurn());
    irrigation.tick(1000, Turn);
    TEST_ASSERT_EQUAL(0, zone);
    irrigation.apply({Action::Program, 390, 1, 1, 0x7f}, 1100, Turn);
    TEST_ASSERT_EQUAL(Turn + DaySeconds, irrigation.nextTurn());
    irrigation.apply({Action::Pause}, 1200, Turn);
    irrigation.apply({Action::Enable}, 1300, Turn + 1);
    TEST_ASSERT_EQUAL(Turn + DaySeconds, irrigation.nextTurn());
}

void offsetChangesLocalDayAndIsPersisted() {
    Schedule schedule = enabled();
    schedule.minute = 0;
    schedule.days = 1; // Lunes.
    Controller irrigation(schedule, save, outputs);
    constexpr int64_t Monday = 20794 * DaySeconds;
    irrigation.tick(0, Monday - 14 * 3600 - 1);
    TEST_ASSERT_EQUAL(Monday - BuenosAiresOffset, irrigation.nextTurn());
    irrigation.apply({Action::Offset, 840}, 50, Monday - 14 * 3600 - 1);
    TEST_ASSERT_EQUAL(840, recorded.offset);
    TEST_ASSERT_EQUAL(Monday - 14 * 3600, irrigation.nextTurn());
    irrigation.tick(1000, Monday - 14 * 3600);
    TEST_ASSERT_EQUAL(1, zone);
    irrigation.apply({Action::Stop}, 2000, Monday - 14 * 3600);
    irrigation.apply({Action::Offset, -720}, 3000, Monday - 14 * 3600);
    TEST_ASSERT_EQUAL(Monday + 7 * DaySeconds + 12 * 3600, irrigation.nextTurn());
}

void aLateTurnUsesTheScheduledDay() {
    Schedule schedule = enabled();
    schedule.minute = 1439;
    const int64_t target = Turn - 390 * 60 + 1439 * 60;
    Controller irrigation(schedule, save, outputs);
    irrigation.tick(0, target - 1);
    irrigation.tick(1000, target + 2);
    TEST_ASSERT_EQUAL(Day, recorded.lastDay);
}

void manualUsesSavedDurationAndRejectsInvalidParameters() {
    Controller irrigation({}, save, outputs);
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Invalid),
                      static_cast<int>(irrigation.apply({Action::Manual, 3}, 0, InvalidTime)));
    for (const Command invalid : {Command{Action::Program, 1440, 1, 1, 0},
                                  Command{Action::Program, 0, 0, 1, 1},
                                  Command{Action::Program, 0, 1, 61, 1},
                                  Command{Action::Program, 0, 1, 1, 128},
                                  Command{Action::Offset, 841}}) {
        TEST_ASSERT_EQUAL(static_cast<int>(Result::Invalid),
                          static_cast<int>(irrigation.apply(invalid, 0, InvalidTime)));
    }
    TEST_ASSERT_EQUAL(0, saves);
    irrigation.apply({Action::Manual, 2}, 10, InvalidTime);
    TEST_ASSERT_EQUAL(2, zone);
    TEST_ASSERT_EQUAL(8 * 60000, irrigation.remaining(10));
    irrigation.apply({Action::Program, 390, 5, 1, 0x7f}, 20, InvalidTime);
    TEST_ASSERT_EQUAL(8 * 60000 - 10, irrigation.remaining(20));
    irrigation.apply({Action::Stop}, 30, InvalidTime);
    TEST_ASSERT_EQUAL(0, zone);
    irrigation.apply({Action::Manual, 2}, 40, InvalidTime);
    TEST_ASSERT_EQUAL(60000, irrigation.remaining(40));
}

void programMigrationDoesNotResumeOldFirmware() {
    struct OldSchedule {
        uint32_t day = Day;
        uint16_t minute = 541;
        uint8_t zone1 = 28;
        uint8_t zone2 = 49;
        uint8_t enabled = 1;
        uint8_t reserved[3]{};
    };
    struct OldProgram {
        ResumePoint resume = {Turn, 1000, Phase::Zone1, 2, {}};
        OldSchedule program;
        uint32_t build = 13;
    };
    OldProgram old;
    Schedule schedule;
    ResumePoint resume;
    TEST_ASSERT_TRUE(decodeProgram(&old.program, sizeof(old.program), true, 13, schedule, resume));
    TEST_ASSERT_TRUE(decodeProgram(&old, sizeof(old), true, 13, schedule, resume));
    TEST_ASSERT_EQUAL(Day, schedule.lastDay);
    TEST_ASSERT_EQUAL(541, schedule.minute);
    TEST_ASSERT_EQUAL(28, schedule.zone1);
    TEST_ASSERT_EQUAL(49, schedule.zone2);
    TEST_ASSERT_EQUAL(1, schedule.enabled);
    TEST_ASSERT_EQUAL(0x7f, schedule.days);
    TEST_ASSERT_EQUAL(BuenosAiresMinutes, schedule.offset);
    TEST_ASSERT_EQUAL(static_cast<int>(Phase::Idle), static_cast<int>(resume.phase));
    old.program.zone2 = 0;
    TEST_ASSERT_FALSE(decodeProgram(&old, sizeof(old), true, 13, schedule, resume));
}

void persistedProgramUsesSchemaAndFirmwareIdentity() {
    StoredProgram saved{2, 44, {Turn, 1000, Phase::Zone1, 2, {}}, enabled()};
    Schedule schedule;
    ResumePoint resume;
    saved.schedule.days = 0x21;
    saved.schedule.offset = 330;
    TEST_ASSERT_TRUE(decodeProgram(&saved, sizeof(saved), false, 44, schedule, resume));
    TEST_ASSERT_EQUAL(0x21, schedule.days);
    TEST_ASSERT_EQUAL(330, schedule.offset);
    TEST_ASSERT_EQUAL(static_cast<int>(Phase::Zone1), static_cast<int>(resume.phase));
    TEST_ASSERT_TRUE(decodeProgram(&saved, sizeof(saved), false, 43, schedule, resume));
    TEST_ASSERT_EQUAL(static_cast<int>(Phase::Idle), static_cast<int>(resume.phase));
    saved.schema = 1;
    TEST_ASSERT_FALSE(decodeProgram(&saved, sizeof(saved), false, 44, schedule, resume));
}

void apPeerAndControllerShareTheSameSubnet() {
    // IPAddress de ESP32 guarda el primer octeto en el byte menos significativo.
    constexpr uint32_t ap = 0x0104A8C0; // 192.168.4.1
    constexpr uint32_t mask = 0x00FFFFFF;
    TEST_ASSERT_TRUE(sameSubnet(0x0204A8C0, ap, mask)); // 192.168.4.2
    TEST_ASSERT_TRUE(sameSubnet(0xE604A8C0, ap, mask)); // 192.168.4.230
    TEST_ASSERT_FALSE(sameSubnet(0x0205A8C0, ap, mask)); // 192.168.5.2
    TEST_ASSERT_FALSE(sameSubnet(0x8244A8C0, ap, mask)); // 192.168.68.130
}

void factoryAccessBlocksOperationsAndHomeNeedsCookie() {
    const auto check = [](Access expected, bool direct, bool personal, bool session, bool pending) {
        TEST_ASSERT_EQUAL(static_cast<int>(expected), static_cast<int>(accessLevel(direct, personal, session, pending)));
    };
    check(Access::Setup, true, false, false, false);
    check(Access::Setup, true, false, true, false);
    check(Access::Blocked, false, false, true, false);
    check(Access::Authorized, true, true, false, false);
    check(Access::Login, false, true, false, false);
    check(Access::Authorized, false, true, true, false);
    check(Access::Pending, true, true, true, true);
    check(Access::Pending, true, false, false, true);
    check(Access::Blocked, false, false, false, false);
    TEST_ASSERT_FALSE(hasSession("riego_session=old", "rotated"));
    TEST_ASSERT_FALSE(hasSession("not_riego_session=rotated", "rotated"));
    TEST_ASSERT_FALSE(hasSession("riego_session=", ""));
    TEST_ASSERT_TRUE(hasSession("theme=dark; riego_session=rotated; example=1", "rotated"));
    TEST_ASSERT_FALSE(validPersonalPassword(FactoryPassword));
    TEST_ASSERT_FALSE(validPersonalPassword("corta"));
    TEST_ASSERT_FALSE(validPersonalPassword("claveCon\nSalto"));
    TEST_ASSERT_TRUE(validPersonalPassword("mi clave 123"));
}

void externalMutationsAndMalformedNumbersAreRejected() {
    constexpr char Form[] = "application/x-www-form-urlencoded";
    TEST_ASSERT_TRUE(localMutation("riego.local", "http://riego.local", "1", Form));
    TEST_ASSERT_TRUE(localMutation("192.168.4.1:80", "http://192.168.4.1", "1", Form));
    TEST_ASSERT_FALSE(localMutation("riego.local", "https://other.example", "1", Form));
    TEST_ASSERT_FALSE(localMutation("riego.local", "null", "1", Form));
    TEST_ASSERT_FALSE(localMutation("riego.local", "", "", Form));
    TEST_ASSERT_FALSE(localMutation("riego.local", "", "1", "text/plain"));
    int64_t result;
    TEST_ASSERT_TRUE(parseInteger("-180", -720, 840, result));
    TEST_ASSERT_EQUAL(-180, result);
    TEST_ASSERT_FALSE(parseInteger("60.0", 1, 60, result));
    TEST_ASSERT_FALSE(parseInteger("1 min", 1, 60, result));
    TEST_ASSERT_FALSE(parseInteger("1 ", 1, 60, result));
    TEST_ASSERT_FALSE(parseInteger("9999999999999999999999", 1, 60, result));
    TEST_ASSERT_FALSE(parseInteger("61", 1, 60, result));
}

void recoveryButtonOnlyTriggersOncePerLongPress() {
    RecoveryButton button;
    TEST_ASSERT_FALSE(button.update(true, 100));
    TEST_ASSERT_FALSE(button.update(false, 120));
    TEST_ASSERT_FALSE(button.update(true, 200));
    TEST_ASSERT_FALSE(button.update(true, 5199));
    TEST_ASSERT_TRUE(button.update(true, 5200));
    TEST_ASSERT_FALSE(button.update(true, 12000));
    TEST_ASSERT_FALSE(button.update(false, 12100));
    TEST_ASSERT_FALSE(button.update(true, 12110));
    TEST_ASSERT_FALSE(button.update(true, 18000));
    TEST_ASSERT_FALSE(button.update(false, 18100));
    TEST_ASSERT_FALSE(button.update(false, 18135));
    TEST_ASSERT_FALSE(button.update(true, 19000));
    TEST_ASSERT_TRUE(button.update(true, 24000));
}

void recoveryButtonHoldSurvivesMillisWrap() {
    RecoveryButton button;
    constexpr uint32_t start = UINT32_MAX - 1000;
    TEST_ASSERT_FALSE(button.update(true, start));
    TEST_ASSERT_FALSE(button.update(true, start + 4999));
    TEST_ASSERT_TRUE(button.update(true, start + 5000));
}

void portalDnsReturnsLocalIpv4() {
    constexpr uint8_t address[] = {192, 168, 4, 1};
    uint8_t query[64] = {0x12, 0x34, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0,
                         4, 't', 'e', 's', 't', 0, 0, 1, 0, 1};
    const size_t length = portalDnsReply(query, 22, sizeof(query), address);
    TEST_ASSERT_EQUAL_UINT(38, length);
    TEST_ASSERT_EQUAL_HEX8(0x81, query[2]);
    TEST_ASSERT_EQUAL_HEX8(1, query[7]);
    TEST_ASSERT_EQUAL_HEX8(0xc0, query[22]);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(address, query + length - 4, 4);
}

void portalDnsIgnoresTruncatedPacketsAndAnswersIpv6WithoutAnAddress() {
    constexpr uint8_t address[] = {192, 168, 4, 1};
    uint8_t query[] = {0x12, 0x34, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0,
                       4, 't', 'e', 's', 't', 0, 0, 28, 0, 1};
    for (size_t i = 0; i < sizeof(query); ++i) {
        TEST_ASSERT_EQUAL_UINT(0, portalDnsReply(query, i, sizeof(query), address));
    }
    TEST_ASSERT_EQUAL_UINT(sizeof(query), portalDnsReply(query, sizeof(query), sizeof(query), address));
    TEST_ASSERT_EQUAL_HEX8(0, query[7]);
}
}

void setUp() {
    recorded = {};
    recordedResume = {};
    allowSave = true;
    saves = 0;
    zone = 0;
    dayAtFirstValve = 0;
}

void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(offlineSequenceAndGap);
    RUN_TEST(naturalAutomaticCompletionHappensOnceAfterBothZones);
    RUN_TEST(stoppedAndRebootedCyclesDoNotReportCompletion);
    RUN_TEST(defaultsPausedAndManualAllowed);
    RUN_TEST(stopRetainsModePausePersists);
    RUN_TEST(manualOverlapSkipsAutomatic);
    RUN_TEST(invalidRtcBlocksAndRecoverySkipsMinute);
    RUN_TEST(rebootInScheduledMinute);
    RUN_TEST(resetDuringCycle);
    RUN_TEST(shortCutResumesZone1AndKeepsTheOriginalZone2Duration);
    RUN_TEST(shortCutInTheGapWaitsBeforeStartingZone2);
    RUN_TEST(shortCutResumesZone2WithoutRepeatingZone1);
    RUN_TEST(longCutInvalidRtcAndSoftwareResetDoNotResume);
    RUN_TEST(stoppingAnAutomaticCycleAndCuttingAManualCycleDoNotResume);
    RUN_TEST(failedCheckpointStopsTheValveAndFailedRestoreLeavesItOff);
    RUN_TEST(failsClosedIfStartCannotBeSaved);
    RUN_TEST(correctionAndMissedTurns);
    RUN_TEST(enableAndProgramUseNextFutureTurn);
    RUN_TEST(runKeepsOriginalDurationsAcrossMillisWrap);
    RUN_TEST(weeklyCalendarCrossesSundayAndMidnight);
    RUN_TEST(scheduleWithNoDaysAndEnableNeverStartsRetroactively);
    RUN_TEST(offsetChangesLocalDayAndIsPersisted);
    RUN_TEST(aLateTurnUsesTheScheduledDay);
    RUN_TEST(manualUsesSavedDurationAndRejectsInvalidParameters);
    RUN_TEST(programMigrationDoesNotResumeOldFirmware);
    RUN_TEST(persistedProgramUsesSchemaAndFirmwareIdentity);
    RUN_TEST(apPeerAndControllerShareTheSameSubnet);
    RUN_TEST(factoryAccessBlocksOperationsAndHomeNeedsCookie);
    RUN_TEST(externalMutationsAndMalformedNumbersAreRejected);
    RUN_TEST(recoveryButtonOnlyTriggersOncePerLongPress);
    RUN_TEST(recoveryButtonHoldSurvivesMillisWrap);
    RUN_TEST(portalDnsReturnsLocalIpv4);
    RUN_TEST(portalDnsIgnoresTruncatedPacketsAndAnswersIpv6WithoutAnAddress);
    return UNITY_END();
}
