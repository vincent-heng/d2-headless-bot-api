// Harness of the scenario bots (examples/scenarios/*.cpp). Each scenario is a list of tasks run in order once the
// character is in the game; the harness hosts the in-process server, joins with bot_game_logon and bot_enter_game,
// leaves with bot_leave_game, and reports what was sent and checked:
//   [check] <name>: ok | FAILED | no effect (soft)
//   [scenario] sent: 01 03 ...          client packets sent, by opcode (tests/scenarios.sh compares them with the API)
//   [scenario] received: 26 x3, ...     server packets received, by opcode
// Exit code: 0 when every task ran and every hard check passed, 1 otherwise, 2 on a configuration error.
// Environment: D2_MPQ_DIR, BOT_D2S, BOT_SEED (default 12345), BOT_PORT (default 4123), BOT_FPS and BOT_PUMP_MS as in
// simple_bot.cpp, SCENARIO_SENT_LOG (file to append the sent opcodes to, one hex opcode per line).
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "bot_api.h"

enum { TASK_RUN = 0, TASK_NEXT = 1, TASK_FAIL = -1 };
const int kTicksPerSecond = 25;  // bot steps per second of game time (about two per engine frame), as simple_bot

struct Ctx {
    const char* game = "";
    const char* name = "";
    BotSelf me = {};                       // refreshed before each task step
    int t = 0;                             // steps since the current task started
    std::map<std::string, uint32_t> v;     // values the tasks of a scenario pass on to each other
    int received[256] = {};                // server packets received, by opcode
    std::vector<uint8_t> last[256];        // the last server packet of each opcode
    int hardFailures = 0, softMisses = 0;
};

struct Task {
    std::string name;
    std::function<int(Ctx&)> fn;  // TASK_RUN (call again next step), TASK_NEXT or TASK_FAIL
};
using Scenario = std::vector<Task>;

// Runs a scenario: the program's main calls this with the scenario's tasks.
int scenario_main(const char* title, const Scenario& tasks);

// ---- Task builders -----------------------------------------------------------------------------------------------
// Runs f once, then waits `wait` steps (the server needs a few frames to apply a packet).
Task act(const std::string& name, std::function<void(Ctx&)> f, int wait = 12);
// Waits until pred holds; after `timeout` steps it reports the check as failed (hard) or as "no effect" (soft) and
// goes on.
Task until(const std::string& name, std::function<bool(Ctx&)> pred, int timeout, bool hard = true);
// Waits n steps.
Task wait(int n);
// Teleports next to a unit or a point the finder returns: bot_teleport to the nearest free cell at least `minRadius`
// and at most `radius` cells from it.
Task teleportNear(const std::string& name, std::function<bool(Ctx&, int*, int*)> where, int radius = 3, int minRadius = 1);

// ---- Checks and reads ---------------------------------------------------------------------------------------------
void check(Ctx& c, const std::string& name, bool ok, bool hard = true);
bool findMonster(Ctx& c, int classId, BotMonster* out, int maxDist = 400);
bool findObject(Ctx& c, int classId, BotObject* out, int maxDist = 400);
bool findGround(Ctx& c, uint32_t guid, BotGroundItem* out);
bool findItem(Ctx& c, uint32_t guid, BotItem* out);
bool findItemCode(Ctx& c, const char* code, int loc, BotItem* out);  // loc -1: anywhere
bool cursorItem(Ctx& c, BotItem* out);
BotStats stats(Ctx& c);
// A free floor cell minRadius to radius cells from (x, y), nearest first, not the player's own cell.
bool freeCellNear(Ctx& c, int x, int y, int radius, int* fx, int* fy, int minRadius = 1);
