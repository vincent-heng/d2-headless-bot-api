// The example bot as a function, so that other programs (the replay recorder) can run it and observe
// it without touching its internals.
#pragma once

// Passed to the observer once per new engine frame, on the server thread (bot_api reads are allowed).
struct SimpleBotFrame {
    const char* game;      // game name
    const char* charName;  // character name
    int frame;             // engine frame counter of the game (bot_game_frame)
    int phase;             // internal step of the bot, changes when the bot moves to its next task
    bool leaving;          // the bot reached its goal and is leaving the game
    int run;               // stage R: number of this game, from 1 (always 1 in the other stages)
    int runs;              // stage R: games in all; the bot is done when it leaves game number runs
};

struct SimpleBotObserver {
    void (*on_frame)(void* user, const SimpleBotFrame* frame);
    void* user;
};

// Runs the example bot until it leaves the game or times out. Configuration comes from the
// environment (see the top of simple_bot.cpp). Returns the process exit code: 0 when the goal was
// reached, 1 when it failed, 2 on a configuration error. observer may be nullptr.
int simple_bot_run(const SimpleBotObserver* observer);
