// The server side of the campaign bot: hosts the in-process Redivivus server, joins and leaves games with the character, and
// runs the bot on its own stack so that its code can simply wait.
//
// The join, the stream and the faster-than-real-time loop are those of examples/simple_bot.cpp (explained there and in
// docs/SPEED.md). New here is the second stack: on_tick switches to the bot, the bot runs until it calls hostTick(), which
// switches back. Both sides run on the server thread, one at a time, so the bot may call every read of bot_api.h.
// One rule follows: never call hostTick() (or anything that waits) inside a catch block. The C++ runtime keeps one stack of
// caught exceptions per thread, and the two sides must not mix them.
#include <redivivus/server.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>

#include "bot.h"

// Packet size table of the engine's client-side stream parser (D2Net), used to split the server's stream.
namespace D2Net::Game::Server {
size_t GetIncomingPacketSizeFromTableAndVariableSize(char* pBytes, size_t nSize, int* pExpected);
}

namespace {
const uint32_t kJoinHash = 0x5eed1234u;  // any value: validateJoin only compares it with itself
const size_t kStackSize = 16u << 20;     // the map reads run engine code on this stack

struct Host {
    HostConfig cfg;
    rd_server* server = nullptr;
    rd_game_id game = 0;
    int sock = -1, games = 0;
    std::vector<uint8_t> in, save;
    bool greeted = false, loadPending = false, entered = false, left = false, saved = false;
    bool playing = false;  // in a game: the server may run faster than real time
    rd_request_id loadRequest = 0;
    char charName[17] = {}, gameName[16] = {};
    uint8_t charClass = 0;

    std::function<int()> bot;
    ucontext_t serverSide, botSide;
    std::vector<char> stack;
    bool finished = false;
    int result = 1;
} H;

void sendBytes(const uint8_t* p, size_t n) {
    if (H.sock >= 0 && send(H.sock, p, n, MSG_NOSIGNAL) != (ssize_t)n) perror("[host] send");
}

// The server's stream is only drained: the bot reads its state in-process, not from packets.
void drain() {
    if (H.sock < 0) return;
    uint8_t buf[4096];
    for (ssize_t n; (n = recv(H.sock, buf, sizeof buf, 0)) > 0;) H.in.insert(H.in.end(), buf, buf + n);
    size_t off = 0;
    if (!H.greeted) {  // the server opens the stream with a 2-byte greeting
        if (H.in.size() < 2) return;
        H.greeted = true;
        off = 2;
    }
    while (off < H.in.size()) {
        int size = 0;
        if (!D2Net::Game::Server::GetIncomingPacketSizeFromTableAndVariableSize((char*)H.in.data() + off, H.in.size() - off, &size) ||
            size <= 0)
            break;
        if ((size_t)size > H.in.size() - off) break;
        off += (size_t)size;
    }
    H.in.erase(H.in.begin(), H.in.begin() + off);
}

int32_t RD_CALL validateJoin(void*, const rd_join_request* req, rd_join_grant* grant) {
    if (req->game_id != H.game || req->game_hash != kJoinHash || strcmp(req->char_name, H.charName) != 0) return 0;
    snprintf(grant->account_name, sizeof grant->account_name, "campaignbot");
    return 1;
}
void RD_CALL loadCharacter(void*, const rd_character_request* req) {
    H.loadRequest = req->request_id;
    H.loadPending = true;
}
void RD_CALL saveCharacter(void*, const rd_character_save* s) {
    if (!s->data || s->size <= 0x30 || strcmp(s->char_name, H.charName) != 0) return;
    H.save.assign(s->data, s->data + s->size);
    H.saved = true;
}
void RD_CALL onEnter(void*, const rd_player_info*) { H.entered = true; }
void RD_CALL onLeave(void*, const rd_player_info*) { H.left = true; }

void botMain() {
    H.result = H.bot();
    H.finished = true;
    swapcontext(&H.botSide, &H.serverSide);
}

int32_t resumeBot() {
    if (H.loadPending) {
        H.loadPending = false;
        if (rd_character_deliver(H.server, H.loadRequest, H.save.data(), (uint32_t)H.save.size()) != RD_OK)
            printf("[host] the server refused the character\n");
    }
    drain();
    if (!H.finished) swapcontext(&H.serverSide, &H.botSide);
    return H.finished;
}

long wallMs() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

int32_t RD_CALL onTick(void*) {
    if (resumeBot()) return 1;
    const long t0 = wallMs();
    int last = H.playing ? bot_game_frame(H.gameName) : -1;
    while (H.playing && wallMs() - t0 < H.cfg.pumpMs) {
        bot_pump_pass();
        drain();
        const int now = bot_game_frame(H.gameName);
        if (now == last) {
            usleep(200);
            continue;
        }
        last = now;
        if (resumeBot()) return 1;
    }
    return 0;
}

bool loadSave(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    std::vector<uint8_t> b(65536);
    b.resize(fread(b.data(), 1, b.size(), f));
    fclose(f);
    const uint32_t magic = 0xaa55aa55u;
    if (b.size() < 0x30 || memcmp(b.data(), &magic, 4) != 0) return false;
    memcpy(H.charName, b.data() + 0x14, 16);
    H.charClass = b[0x28];
    H.save = b;
    return true;
}

// Written beside the old file, then renamed over it: a crash never leaves half a save.
bool storeSave() {
    if (H.cfg.progressPath.empty()) return true;
    const std::string tmp = H.cfg.progressPath + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    const bool written = fwrite(H.save.data(), 1, H.save.size(), f) == H.save.size();
    return (fclose(f) == 0) && written && rename(tmp.c_str(), H.cfg.progressPath.c_str()) == 0;
}

bool waitFor(const bool& flag, int ticks) {
    for (int i = 0; i < ticks && !flag; i++) hostTick();
    return flag;
}

void closeGame() {
    H.playing = false;
    if (H.sock >= 0) close(H.sock);
    H.sock = -1;
    rd_game_close(H.server, H.game);
}
}  // namespace

const char* hostGameName() { return H.gameName; }
const char* hostCharName() { return H.charName; }
int hostCharClass() { return H.charClass; }
void hostTick() { swapcontext(&H.botSide, &H.serverSide); }

bool hostJoin(uint32_t seed) {
    H.in.clear();
    H.greeted = H.entered = H.left = H.saved = false;
    snprintf(H.gameName, sizeof H.gameName, "campaign%d", ++H.games);
    bot_set_seed(seed);
    rd_game_params p = {};
    p.name = H.gameName;
    p.expansion = 1;
    if (rd_game_create(H.server, &p, &H.game) != RD_OK) return false;
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)H.cfg.port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    H.sock = socket(AF_INET, SOCK_STREAM, 0);
    if (H.sock < 0 || connect(H.sock, (sockaddr*)&a, sizeof a) != 0) {
        perror("[host] connect");
        closeGame();
        return false;
    }
    int one = 1;
    setsockopt(H.sock, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    fcntl(H.sock, F_SETFL, fcntl(H.sock, F_GETFL) | O_NONBLOCK);
    for (int i = 0; i < 5; i++) hostTick();
    bot_game_logon(kJoinHash, (uint16_t)H.game, H.charClass, H.charName);
    for (int i = 0; i < 25; i++) hostTick();
    bot_enter_game();
    BotSelf me;
    for (int i = 0; i < 500; i++) {
        hostTick();
        if (i > 25 && H.entered && bot_self(H.gameName, H.charName, &me)) return H.playing = true;
    }
    closeGame();
    return false;
}

bool hostLeave() {
    H.playing = false;
    bot_leave_game();
    waitFor(H.left, 250);
    waitFor(H.saved, 25);
    const bool ok = H.saved;
    closeGame();
    if (!ok) return false;
    if (!storeSave()) perror("[host] cannot write the progress file");
    return true;
}

int runHost(const HostConfig& cfg, const std::function<int()>& bot) {
    H.cfg = cfg;
    H.bot = bot;
    if (loadSave(cfg.progressPath))
        printf("[host] resuming from %s\n", cfg.progressPath.c_str());
    else if (!loadSave(cfg.savePath)) {
        fprintf(stderr, "%s is not a readable .d2s save\n", cfg.savePath.c_str());
        return 2;
    }
    H.stack.resize(kStackSize);
    getcontext(&H.botSide);
    H.botSide.uc_stack.ss_sp = H.stack.data();
    H.botSide.uc_stack.ss_size = H.stack.size();
    H.botSide.uc_link = nullptr;
    makecontext(&H.botSide, botMain, 0);

    bot_set_sender(sendBytes);
    rd_server_config sc;
    rd_server_config_init(&sc);
    sc.data_dir = H.cfg.dataDir.c_str();
    sc.listen_port = (uint16_t)H.cfg.port;
    sc.connections_per_ip = -1;
    sc.raw_stream = 1;
    rd_realm_callbacks realm = {};
    realm.validate_join = validateJoin;
    realm.load_character = loadCharacter;
    realm.save_character = saveCharacter;
    realm.on_player_enter = onEnter;
    realm.on_player_leave = onLeave;
    realm.on_tick = onTick;
    if (rd_server_create(&sc, &realm, &H.server) != RD_OK) {
        fprintf(stderr, "rd_server_create failed (port %d in use, or no game files in D2_MPQ_DIR?)\n", H.cfg.port);
        return 2;
    }
    if (H.cfg.fps > 0) bot_set_frame_rate(H.cfg.fps);
    rd_server_run(H.server);
    rd_server_destroy(H.server);
    return H.result;
}
