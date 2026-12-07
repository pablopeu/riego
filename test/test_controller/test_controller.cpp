#include <unity.h>
#include <initializer_list>
#include "controller.h"
#include "network_config.h"
#include "portal_dns.h"
#include "recovery_button.h"
#include "telegram_menu.h"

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
    irrigation.apply(parseCommand("/detener"), 2000, Turn + 1);
    TEST_ASSERT_EQUAL(static_cast<int>(Cycle::None), static_cast<int>(irrigation.tick(130000, Turn + 129)));

    Controller restarted(recorded, save, outputs);
    TEST_ASSERT_EQUAL(static_cast<int>(Cycle::None), static_cast<int>(restarted.tick(0, Turn + 2)));
    TEST_ASSERT_EQUAL(static_cast<int>(Cycle::None), static_cast<int>(restarted.tick(130000, Turn + 132)));

    restarted.apply(parseCommand("/manual 1 1"), 140000, Turn + 140);
    TEST_ASSERT_EQUAL(static_cast<int>(Cycle::Manual), static_cast<int>(restarted.tick(200000, Turn + 200)));
    TEST_ASSERT_EQUAL(static_cast<int>(Cycle::None), static_cast<int>(restarted.tick(201000, Turn + 201)));

    restarted.apply(parseCommand("/manual 2 1"), 210000, Turn + 210);
    restarted.apply(parseCommand("/apagar"), 220000, Turn + 220);
    TEST_ASSERT_EQUAL(static_cast<int>(Cycle::None), static_cast<int>(restarted.tick(280000, Turn + 280)));
}

void defaultsPausedAndManualAllowed() {
    Controller irrigation({}, save, outputs);
    irrigation.tick(0, Turn - 1);
    irrigation.tick(1000, Turn);
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_EQUAL(InvalidTime, irrigation.nextTurn());
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Ok),
                      static_cast<int>(irrigation.apply(parseCommand("/manual 2 1"), 1100, InvalidTime)));
    TEST_ASSERT_EQUAL(2, zone);
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Busy),
                      static_cast<int>(irrigation.apply(parseCommand("/manual 1 1"), 1200, Turn)));
    irrigation.tick(61100, InvalidTime);
    TEST_ASSERT_EQUAL(0, zone);
}

void stopRetainsModePausePersists() {
    Controller irrigation(enabled(), save, outputs);
    startAutomatic(irrigation);
    irrigation.apply(parseCommand("/detener"), 1200, Turn);
    TEST_ASSERT_EQUAL(0, zone);
    TEST_ASSERT_EQUAL(1, recorded.enabled);
    irrigation.apply(parseCommand("/manual 2 1"), 1300, Turn);
    irrigation.apply(parseCommand("/apagar"), 1400, Turn);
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
    irrigation.apply(parseCommand("/manual 2 1"), 1, Turn - 60);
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
    irrigation.apply(parseCommand("/programar 07:00 5 6"), 11200, Turn + 10);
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
    irrigation.apply(parseCommand("/detener"), 10000, Turn + 9);
    TEST_ASSERT_EQUAL(static_cast<int>(Phase::Idle), static_cast<int>(recordedResume.phase));

    irrigation.apply(parseCommand("/manual 1 5"), 11000, Turn + 10);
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
    irrigation.apply(parseCommand("/activar"), 0, Turn);
    TEST_ASSERT_EQUAL(Turn + DaySeconds, irrigation.nextTurn());
    irrigation.apply(parseCommand("/programar 06:31 10 15"), 1000, Turn + 59);
    TEST_ASSERT_EQUAL(Turn + 60, irrigation.nextTurn());
    irrigation.apply(parseCommand("/programar 06:32 3 4"), 2000, Turn + 120);
    TEST_ASSERT_EQUAL(Turn + 120 + DaySeconds, irrigation.nextTurn());
    TEST_ASSERT_EQUAL(1, recorded.enabled);
    TEST_ASSERT_EQUAL(3, recorded.zone1);
    TEST_ASSERT_EQUAL(4, recorded.zone2);
}

void runKeepsOriginalDurationsAcrossMillisWrap() {
    const uint32_t start = UINT32_MAX - 500;
    Controller irrigation(enabled(), save, outputs);
    startAutomatic(irrigation, start);
    irrigation.apply(parseCommand("/programar 06:30 10 12"), start + 100, Turn);
    tick(start + 60000, Turn + 60);
    TEST_ASSERT_EQUAL(0, zone);
    tick(start + 61000, Turn + 61);
    TEST_ASSERT_EQUAL(2, zone);
    tick(start + 121000, Turn + 121);
    TEST_ASSERT_EQUAL(0, zone);
}

void authorizationAndFreshness() {
    constexpr int64_t empty[MaxUsers]{};
    constexpr int64_t users[MaxUsers]{123456789012LL, 987654321123LL};
    TEST_ASSERT_TRUE(authorized(true, users[0], users));
    TEST_ASSERT_TRUE(authorized(true, users[1], users));
    TEST_ASSERT_FALSE(authorized(true, 5, users));
    TEST_ASSERT_FALSE(authorized(false, users[0], users));
    TEST_ASSERT_FALSE(authorized(true, 0, users));
    TEST_ASSERT_FALSE(authorized(true, users[0], empty));
    TEST_ASSERT_TRUE(fresh(Turn - 30, Turn));
    TEST_ASSERT_FALSE(fresh(Turn - 31, Turn));
    TEST_ASSERT_FALSE(fresh(Turn + 1, Turn));
    TEST_ASSERT_FALSE(fresh(Turn, InvalidTime));
    TEST_ASSERT_FALSE(fresh(0, Turn));
}

void parseStrictInput() {
    TEST_ASSERT_EQUAL(static_cast<int>(Action::Invalid), static_cast<int>(parseCommand("/programar 7:00 1 2").action));
    TEST_ASSERT_EQUAL(static_cast<int>(Action::Invalid), static_cast<int>(parseCommand("/programar 24:00 1 2").action));
    TEST_ASSERT_EQUAL(static_cast<int>(Action::Invalid), static_cast<int>(parseCommand("/manual 1 61").action));
    TEST_ASSERT_EQUAL(static_cast<int>(Action::Invalid), static_cast<int>(parseCommand("/manual 1 0").action));
    TEST_ASSERT_EQUAL(static_cast<int>(Action::Invalid), static_cast<int>(parseCommand("/apagar extra").action));
    TEST_ASSERT_EQUAL(static_cast<int>(Action::Manual), static_cast<int>(parseCommand("/manual 1 60").action));
    int64_t id;
    TEST_ASSERT_TRUE(parseUserId("9223372036854775807", id));
    TEST_ASSERT_EQUAL(INT64_MAX, id);
    TEST_ASSERT_FALSE(parseUserId("9223372036854775808", id));
    TEST_ASSERT_FALSE(parseUserId("0", id));
    TEST_ASSERT_TRUE(parseUserId("", id));
    TEST_ASSERT_EQUAL(0, id);
}

void portalRequiresBothSettingsMissing() {
    NetworkConfig config;
    TEST_ASSERT_TRUE(config.needsSetup());
    config.ssid[0] = 'R';
    TEST_ASSERT_FALSE(config.needsSetup());
    config.token[0] = '1';
    TEST_ASSERT_FALSE(config.needsSetup());
    config.ssid[0] = '\0';
    TEST_ASSERT_FALSE(config.needsSetup());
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

void onlyFirstAuthorizedUserCanAddUsers() {
    NetworkConfig config;
    const auto add = [&](int64_t sender, int64_t target) {
        return static_cast<int>(config.addUser(sender, target));
    };
    TEST_ASSERT_EQUAL(static_cast<int>(AddUserResult::NotAdmin), add(14, 15));
    config.users[1] = 14;
    config.users[3] = 15;
    TEST_ASSERT_TRUE(config.isAdmin(14));
    TEST_ASSERT_FALSE(config.isAdmin(15));
    TEST_ASSERT_EQUAL(static_cast<int>(AddUserResult::NotAdmin), add(15, 16));
    TEST_ASSERT_EQUAL(static_cast<int>(AddUserResult::InvalidId), add(14, -1));
    TEST_ASSERT_EQUAL(static_cast<int>(AddUserResult::AlreadyAuthorized), add(14, 15));
    TEST_ASSERT_EQUAL(static_cast<int>(AddUserResult::Added), add(14, 16));
    TEST_ASSERT_TRUE(config.isAdmin(14));
    TEST_ASSERT_FALSE(config.isAdmin(16));
    TEST_ASSERT_EQUAL(14, config.users[0]);
    TEST_ASSERT_EQUAL(15, config.users[1]);
    TEST_ASSERT_EQUAL(16, config.users[2]);
    TEST_ASSERT_TRUE(authorized(true, 16, config.users));
    TEST_ASSERT_EQUAL(static_cast<int>(AddUserResult::Added), add(14, 17));
    TEST_ASSERT_EQUAL(static_cast<int>(AddUserResult::Added), add(14, 18));
    TEST_ASSERT_EQUAL(static_cast<int>(AddUserResult::Full), add(14, 19));
    TEST_ASSERT_FALSE(authorized(true, 19, config.users));
}

void addUserCommandAcceptsOnlyOnePositiveId() {
    const auto command = parseCommand("/agregar_usuario 9223372036854775807 ");
    TEST_ASSERT_EQUAL(static_cast<int>(Action::AddUser), static_cast<int>(command.action));
    TEST_ASSERT_TRUE(command.userId == INT64_MAX);
    for (const char *input : {"/agregar_usuario", "/agregar_usuario 0", "/agregar_usuario -2",
                              "/agregar_usuario 1 2", "/agregar_usuario 9223372036854775808"}) {
        TEST_ASSERT_EQUAL(static_cast<int>(Action::Invalid), static_cast<int>(parseCommand(input).action));
    }
}

void telegramButtonsReuseExistingCommands() {
    const auto action = [](const char *text) {
        return static_cast<int>(TelegramMenu::command(text).action);
    };
    TEST_ASSERT_EQUAL(action("/estado"), action(TelegramMenu::Status));
    TEST_ASSERT_EQUAL(action("/activar"), action(TelegramMenu::Enable));
    TEST_ASSERT_EQUAL(action("/apagar"), action(TelegramMenu::Disable));
    TEST_ASSERT_EQUAL(action("/detener"), action(TelegramMenu::Stop));
    TEST_ASSERT_EQUAL(action("/ayuda"), action(TelegramMenu::Help));
    TEST_ASSERT_EQUAL(action("/ayuda"), action("/menu"));
    TEST_ASSERT_EQUAL(static_cast<int>(Action::Invalid), action(TelegramMenu::Manual));
    TEST_ASSERT_EQUAL(static_cast<int>(Action::Invalid), action(TelegramMenu::Program));
    TEST_ASSERT_EQUAL(static_cast<int>(Action::Invalid), action(TelegramMenu::AddUser));
    TEST_ASSERT_EQUAL(static_cast<int>(Action::Invalid), action("1 5"));
}

void telegramEntryAcceptsPlainTextForThePendingAction() {
    constexpr uint32_t started = UINT32_MAX - 10;
    TelegramMenu::Entry manualEntry{1, TelegramMenu::Input::Manual, started};
    const auto manual = manualEntry.command("1 5", started + 180000);
    TEST_ASSERT_EQUAL(static_cast<int>(Action::Manual), static_cast<int>(manual.action));
    TEST_ASSERT_EQUAL(1, manual.first);
    TEST_ASSERT_EQUAL(5, manual.second);

    TelegramMenu::Entry programEntry{2, TelegramMenu::Input::Program, started};
    const auto program = programEntry.command("06:30 12 8", started);
    TEST_ASSERT_EQUAL(static_cast<int>(Action::Program), static_cast<int>(program.action));
    TEST_ASSERT_EQUAL(390, program.minute);
    TEST_ASSERT_EQUAL(12, program.first);
    TEST_ASSERT_EQUAL(8, program.second);

    const auto invalid = static_cast<int>(Action::Invalid);
    TEST_ASSERT_EQUAL(invalid, static_cast<int>(manualEntry.command("1 5", started + 180001).action));
    TEST_ASSERT_EQUAL(invalid, static_cast<int>(programEntry.command("1 5", started).action));
    TEST_ASSERT_EQUAL(invalid, static_cast<int>(manualEntry.command("2 61", started).action));
    TEST_ASSERT_EQUAL(invalid, static_cast<int>(manualEntry.command("06:30 12 8", started).action));
    programEntry.input = TelegramMenu::Input::None;
    TEST_ASSERT_EQUAL(invalid, static_cast<int>(programEntry.command("06:30 12 8", started).action));
}

void telegramToggleLabelsFollowTheController() {
    using namespace TelegramMenu;
    TEST_ASSERT_EQUAL_STRING(Enable, autoLabel(0));
    TEST_ASSERT_EQUAL_STRING(Manual, manualLabel(0));
    TEST_ASSERT_EQUAL_STRING(Disable, autoLabel(AutoEnabled));
    TEST_ASSERT_EQUAL_STRING(Manual, manualLabel(AutoEnabled));
    TEST_ASSERT_EQUAL_STRING(Enable, autoLabel(Watering));
    TEST_ASSERT_EQUAL_STRING(Stop, manualLabel(Watering));
    TEST_ASSERT_EQUAL_STRING(Disable, autoLabel(AutoEnabled | Watering));
    TEST_ASSERT_EQUAL_STRING(Stop, manualLabel(AutoEnabled | Watering));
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
    RUN_TEST(authorizationAndFreshness);
    RUN_TEST(parseStrictInput);
    RUN_TEST(portalRequiresBothSettingsMissing);
    RUN_TEST(recoveryButtonOnlyTriggersOncePerLongPress);
    RUN_TEST(recoveryButtonHoldSurvivesMillisWrap);
    RUN_TEST(onlyFirstAuthorizedUserCanAddUsers);
    RUN_TEST(addUserCommandAcceptsOnlyOnePositiveId);
    RUN_TEST(telegramButtonsReuseExistingCommands);
    RUN_TEST(telegramEntryAcceptsPlainTextForThePendingAction);
    RUN_TEST(telegramToggleLabelsFollowTheController);
    RUN_TEST(portalDnsReturnsLocalIpv4);
    RUN_TEST(portalDnsIgnoresTruncatedPacketsAndAnswersIpv6WithoutAnAddress);
    return UNITY_END();
}
