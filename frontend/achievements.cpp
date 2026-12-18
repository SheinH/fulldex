// RetroAchievements: see achievements.h.
#include "achievements.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <ctime>
#include <deque>
#include <map>
#include <mutex>
#include <thread>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

#include "NDS.h"
#include "thirdparty/rcheevos/include/rc_client.h"
#include "thirdparty/rcheevos/include/rc_consoles.h"
#include "thirdparty/rcheevos/include/rc_hash.h"
#include "thirdparty/rcheevos/include/rc_api_user.h"
// (The badges' PNGs: stb_image's own copy here, its functions this file's alone (static), PNG only.)
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#include "thirdparty/stb_image.h"
#ifdef __ANDROID__
#include <jni.h>
#include <SDL.h>
#endif
#undef STB_IMAGE_IMPLEMENTATION

namespace Achievements
{
// The internet request, made by each platform its own way (achievements_http.cpp): a POST when
// `post` is not empty, otherwise a GET. False when it could not be made at all (no connection).
bool HttpPost(const std::string& url, const std::string& post, const std::string& contentType,
              const std::string& userAgent, int& status, std::string& body, std::string& error);
// The system's name for the user agent ("Windows", "Linux", ...).
const char* SystemName();

namespace
{
rc_client_t* g_client = nullptr;
Account* g_account = nullptr;
std::function<void()> g_save;
std::string g_userAgent;
std::atomic<melonDS::NDS*> g_nds{nullptr};
std::atomic<MemoryRead> g_read{nullptr}; // a GBA game's memory, in place of g_nds
std::atomic<void*> g_readUd{nullptr};
bool g_closeOnEnd = false;       // this client was started for a GBA game (EndSession closes it)
std::string g_hash;              // the game's fingerprint (empty: none, or not a game RetroAchievements knows)
std::atomic<bool> g_loaded{false};  // the game's set is loaded (and followed when not paused)
std::atomic<bool> g_cheats{false};
std::atomic<bool> g_loggingIn{false}, g_loading{false};
// (#272: a login or a game's list that failed on the connection, often a network not up yet as the
// game starts, is tried again a few times on its own, 15 s, 30 s, 60 s... apart, instead of leaving
// achievements off for the whole session.)
bool g_retryLogin = false, g_retryLoad = false;
int g_loginTries = 0, g_loadTries = 0;
std::chrono::steady_clock::time_point g_retryAt{};
std::atomic<int> g_testFail{-1}; // (tests: SSR_TEST_RA_FAIL=n fails the first n requests, retries 1 s apart)
bool ScheduleRetry(bool& flag, int& tries, const char* what)
{
    if (tries >= 5) return false;
    const int base = g_testFail.load() >= 0 ? 1 : 15;
    const int wait = base << tries;
    tries++;
    flag = true;
    g_retryAt = std::chrono::steady_clock::now() + std::chrono::seconds(wait);
    fprintf(stderr, "[achievements] %s failed: trying again in %d s (%d of 5)\n", what, wait, tries);
    return true;
}
std::string g_gameLine;          // what GameLine says (main thread)
std::string g_loginError;
bool g_loginClock = false; // (the login failed on the server's certificate or the clock: see LoggedIn)

std::mutex g_msgMutex;
std::deque<std::string> g_messages;
std::mutex g_unlockMutex;
std::deque<Unlock> g_unlocks; // (the celebration banners, one at a time)

// In the menus' font: capitals, digits and : - + . / < > ! ( ), others as spaces.
std::string Shown(const char* s, size_t max = 60)
{
    std::string o;
    bool space = false;
    for (const char* p = s ? s : ""; *p; p++)
    {
        unsigned char c = (unsigned char)*p;
        if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 32);
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr(":-+./<>!()", c);
        if (!ok || c == ' ')
        {
            if (!o.empty() && !space) o += ' ';
            space = true;
            continue;
        }
        o += (char)c;
        space = false;
    }
    while (!o.empty() && o.back() == ' ') o.pop_back();
    if (o.size() > max) o = o.substr(0, max - 3) + "...";
    return o;
}

void Say(const std::string& m)
{
    fprintf(stderr, "[achievements] %s\n", m.c_str());
    std::lock_guard<std::mutex> lock(g_msgMutex);
    g_messages.push_back(m);
}

// ---------------------------------------------------------------- the badges (main thread)
std::string g_badgeDir;
struct BadgePixels
{
    int state = 0; // 0 not asked for, 1 on its way, 2 here, 3 could not be had
    int w = 0, h = 0;
    std::vector<uint32_t> px, grey;
};
std::map<std::string, BadgePixels> g_badges;
std::atomic<unsigned> g_badgeVersion{0};

bool DecodeBadge(const std::string& bytes, BadgePixels& b)
{
    int w = 0, h = 0, n = 0;
    unsigned char* p = stbi_load_from_memory((const unsigned char*)bytes.data(), (int)bytes.size(), &w, &h, &n, 4);
    if (!p) return false;
    if (w <= 0 || h <= 0 || w > 512 || h > 512) { stbi_image_free(p); return false; }
    b.w = w; b.h = h;
    b.px.resize((size_t)w * h);
    b.grey.resize((size_t)w * h);
    for (size_t i = 0; i < b.px.size(); i++)
    {
        const uint32_t r = p[i * 4], g = p[i * 4 + 1], bl = p[i * 4 + 2], a = p[i * 4 + 3];
        b.px[i] = a << 24 | r << 16 | g << 8 | bl;
        const uint32_t y = 24 + ((r * 77 + g * 150 + bl * 29) >> 8) * 5 / 10; // (dimmed grey: not yet earned)
        b.grey[i] = a << 24 | y << 16 | y << 8 | y;
    }
    stbi_image_free(p);
    b.state = 2;
    return true;
}

// (Only a plain name, as the server's are: digits, letters, _ and -.)
bool BadgeNameOk(const std::string& name)
{
    if (name.empty() || name.size() > 32) return false;
    for (char c : name)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-')) return false;
    return true;
}

bool ReadBadgeFile(const std::string& path, std::string& out)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[8192];
    size_t n;
    out.clear();
    while ((n = fread(buf, 1, sizeof buf, f)) > 0 && out.size() < (1u << 20)) out.append(buf, n);
    fclose(f);
    return !out.empty();
}

// ---------------------------------------------------------------- the server's requests
// rc_client asks for them from any thread (the emulation's, during a frame, for an unlock); one
// thread of their own makes them, and their answers go back to rc_client from the main thread
// (Pump), so a slow connection never holds the game up.
struct Request
{
    std::string url, post, contentType;
    rc_client_server_callback_t callback;
    void* data;
};
struct Response
{
    int status;
    std::string body;
    rc_client_server_callback_t callback;
    void* data;
};
std::mutex g_queueMutex;
std::condition_variable g_queueWake;
std::deque<Request> g_requests;
std::deque<Response> g_responses;
std::thread g_worker;
std::atomic<bool> g_busy{false}; // the worker is in a request (the queue is empty meanwhile)
bool g_quit = false;

void Worker()
{
    for (;;)
    {
        Request r;
        {
            std::unique_lock<std::mutex> lock(g_queueMutex);
            g_queueWake.wait(lock, [] { return g_quit || !g_requests.empty(); });
            if (g_quit || g_requests.empty()) return; // (quit, or nothing left to send)
            r = std::move(g_requests.front());
            g_requests.pop_front();
            g_busy = true;
        }
        Response a{0, {}, r.callback, r.data};
        std::string error;
        bool sent = false;
        // (Whatever goes wrong in a request stays in it: the thread carries on with the next one.)
        try
        {
            int fail = g_testFail.load();
            if (fail > 0) { g_testFail.store(fail - 1); error = "test: no connection"; }
            else sent = HttpPost(r.url, r.post, r.contentType, g_userAgent, a.status, a.body, error);
        }
        catch (const std::exception& ex) { error = ex.what(); }
        catch (...) { error = "unexpected error"; }
        if (!sent)
        {
            // (A connection that failed: rc_client tries an unlock again later.)
            a.status = RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
            a.body = error;
            fprintf(stderr, "[achievements] request failed: %s\n", error.c_str());
        }
        {
            std::lock_guard<std::mutex> lock(g_queueMutex);
            g_responses.push_back(std::move(a));
            g_busy = false;
        }
        g_queueWake.notify_one();
    }
}

void RC_CCONV ServerCall(const rc_api_request_t* request, rc_client_server_callback_t callback, void* data, rc_client_t*)
{
    Request r{request->url ? request->url : "", request->post_data ? request->post_data : "",
              request->content_type ? request->content_type : "application/x-www-form-urlencoded", callback, data};
    std::lock_guard<std::mutex> lock(g_queueMutex);
    g_requests.push_back(std::move(r));
    g_queueWake.notify_one();
}

// ---------------------------------------------------------------- the DS's memory
// RetroAchievements' map of a DS: its 4 MB of main RAM from 0, and the ARM9's data TCM (where the
// games keep their stack and some of their state) at 0x1000000.
uint32_t RC_CCONV ReadMemory(uint32_t address, uint8_t* buffer, uint32_t bytes, rc_client_t*)
{
    if (MemoryRead read = g_read.load()) return read(g_readUd.load(), address, buffer, bytes);
    melonDS::NDS* nds = g_nds.load();
    if (!nds) return 0;
    uint32_t done = 0;
    for (; done < bytes; done++)
    {
        const uint32_t a = address + done;
        if (a < 0x400000) buffer[done] = nds->MainRAM[a & nds->MainRAMMask];
        else if (a >= 0x1000000 && a < 0x1004000) buffer[done] = nds->ARM9.DTCM[a - 0x1000000];
        else break;
    }
    return done;
}

// ---------------------------------------------------------------- what happens
void RC_CCONV Event(const rc_client_event_t* e, rc_client_t*)
{
    switch (e->type)
    {
    case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED:
        if (e->achievement)
        {
            // (The in-game banner, not a text toast: the badge, title, points and rarity.)
            Unlock u;
            u.title = Shown(e->achievement->title, 60);
            u.name = e->achievement->title ? e->achievement->title : "";
            u.badge = e->achievement->badge_name;
            u.points = e->achievement->points;
            u.rarity = e->achievement->rarity;
            fprintf(stderr, "[achievements] unlocked: %s (%u)\n", u.title.c_str(), u.points);
            std::lock_guard<std::mutex> lock(g_unlockMutex);
            g_unlocks.push_back(std::move(u));
        }
        break;
    case RC_CLIENT_EVENT_GAME_COMPLETED:
    {
        // (Every achievement earned: the mastery banner with the game and its points.)
        Unlock u;
        u.mastery = true;
        // (The banner's header says GAME MASTERED; its title is the game's own name.)
        if (const rc_client_game_t* g = rc_client_get_game_info(g_client)) { u.game = Shown(g->title, 40); u.name = g->title ? g->title : ""; }
        u.title = u.game.empty() ? "THIS GAME" : u.game;
        rc_client_user_game_summary_t s;
        rc_client_get_user_game_summary(g_client, &s);
        u.gamePoints = s.points_unlocked;
        u.gamePointsTotal = s.points_core;
        fprintf(stderr, "[achievements] game completed: %s\n", u.game.c_str());
        std::lock_guard<std::mutex> lock(g_unlockMutex);
        g_unlocks.push_back(std::move(u));
        break;
    }
    case RC_CLIENT_EVENT_SERVER_ERROR:
        if (e->server_error) Say("RETROACHIEVEMENTS: " + Shown(e->server_error->error_message, 50));
        break;
    case RC_CLIENT_EVENT_DISCONNECTED:
        Say("RETROACHIEVEMENTS: OFFLINE. UNLOCKS ARE SENT WHEN BACK ONLINE");
        break;
    case RC_CLIENT_EVENT_RECONNECTED:
        Say("RETROACHIEVEMENTS: BACK ONLINE");
        break;
    default:
        break;
    }
}

void RC_CCONV Log(const char* message, const rc_client_t*)
{
    fprintf(stderr, "[rcheevos] %s\n", message);
}

// (Short: beside THIS GAME in the pause menu's box. What went wrong, if anything, is g_detail.)
std::string g_detail;
void UpdateGameLine()
{
    if (!g_account || !g_account->on) { g_gameLine = "-"; return; }
    if (g_loading) { g_gameLine = "LOADING..."; return; }
    if (!g_loaded)
    {
        if (g_gameLine.empty()) g_gameLine = "-";
        return;
    }
    if (g_cheats) { g_gameLine = "PAUSED (CHEATS ON)"; return; }
    rc_client_user_game_summary_t s;
    rc_client_get_user_game_summary(g_client, &s);
    g_gameLine = s.num_core_achievements == 0 ? "NONE YET"
               : std::to_string(s.num_unlocked_achievements) + " OF " + std::to_string(s.num_core_achievements) + " UNLOCKED";
}

void RC_CCONV GameLoaded(int result, const char* error, rc_client_t*, void*)
{
    g_loading = false;
    if (result == RC_OK)
    {
        g_loaded = true;
        g_loadTries = 0;
        const rc_client_game_t* game = rc_client_get_game_info(g_client);
        rc_client_user_game_summary_t s;
        rc_client_get_user_game_summary(g_client, &s);
        if (s.num_core_achievements == 0)
        {
            g_gameLine = "NONE YET";
            Say("RETROACHIEVEMENTS: " + Shown(game ? game->title : "", 30) + ": NO ACHIEVEMENTS YET");
        }
        else
        {
            UpdateGameLine();
            Say("RETROACHIEVEMENTS: " + std::to_string(s.num_unlocked_achievements) + " OF " +
                std::to_string(s.num_core_achievements) + " UNLOCKED");
        }
        return;
    }
    if (result == RC_NO_GAME_LOADED || result == RC_NOT_FOUND)
    {
        // (A ROM RetroAchievements does not know: another version, a hack without a set, or one changed.)
        g_gameLine = "NONE FOR THIS ROM";
        g_detail = "NOT A ROM IT KNOWS";
        Say("RETROACHIEVEMENTS: NO ACHIEVEMENTS FOR THIS ROM");
        return;
    }
    g_gameLine = "COULD NOT LOAD";
    g_detail = Shown(error, 30);
    if (g_loadTries == 0) Say("RETROACHIEVEMENTS: COULD NOT LOAD: " + g_detail); // (once, not on every retry)
    ScheduleRetry(g_retryLoad, g_loadTries, "loading the game's achievements");
}

// The server the requests go to: RAOfflineProxy while it runs (earned offline, sent when online
// again: raofflineproxy.com), the player's ra_host, or retroachievements.org.
#ifdef __ANDROID__
std::string AndroidProxyHost()
{
    // GameActivity.raProxyHost: the proxy's "host:port" while it runs, "" otherwise
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv();
    jobject activity = env ? (jobject)SDL_AndroidGetActivity() : nullptr;
    if (!activity) return std::string();
    std::string out;
    jclass c = env->GetObjectClass(activity);
    env->DeleteLocalRef(activity);
    if (jmethodID m = c ? env->GetStaticMethodID(c, "raProxyHost", "()Ljava/lang/String;") : nullptr)
        if (jstring str = (jstring)env->CallStaticObjectMethod(c, m))
        {
            if (const char* utf = env->GetStringUTFChars(str, nullptr)) { out = utf; env->ReleaseStringUTFChars(str, utf); }
            env->DeleteLocalRef(str);
        }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (c) env->DeleteLocalRef(c);
    return out;
}
#endif
std::string g_hostNow = "-";
void UseHost()
{
    if (!g_client) return;
    std::string host = g_account ? g_account->host : std::string();
#ifdef __ANDROID__
    if (const std::string proxy = AndroidProxyHost(); !proxy.empty()) host = proxy;
#endif
    if (!host.empty() && host.find("://") == std::string::npos) host = "http://" + host;
    if (host == g_hostNow) return;
    g_hostNow = host;
    rc_client_set_host(g_client, host.c_str()); // ("" : retroachievements.org)
    fprintf(stderr, "[achievements] server %s\n", host.empty() ? "retroachievements.org" : host.c_str());
}

void LoadGame()
{
    UseHost();
    if (!g_client || !g_account || !g_account->on || g_loaded || g_loading || g_hash.empty()) return;
    if (!rc_client_get_user_info(g_client)) return; // (after the login)
    g_loading = true;
    g_gameLine.clear();
    rc_client_begin_load_game(g_client, g_hash.c_str(), GameLoaded, nullptr);
}

// The device's clock is plainly wrong (a year before this program or far after it).
static bool ClockLooksWrong()
{
    const time_t now = time(nullptr);
    const struct tm* t = gmtime(&now);
    const int year = t ? t->tm_year + 1900 : 0;
    return year < 2026 || year > 2040;
}

void RC_CCONV LoggedIn(int result, const char* error, rc_client_t*, void*)
{
    g_loggingIn = false;
    if (result == RC_OK)
    {
        const rc_client_user_t* u = rc_client_get_user_info(g_client);
        if (u && g_account)
        {
            g_account->user = u->username ? u->username : g_account->user;
            g_account->token = u->token ? u->token : "";
            g_loginError.clear();
            g_loginTries = 0;
            if (g_save) g_save();
            Say("RETROACHIEVEMENTS: LOGGED IN AS " + Shown(u->display_name ? u->display_name : u->username, 30));
        }
        LoadGame();
        return;
    }
    // The server's certificate not taken, or the secure connection refused: most often the
    // device's clock is wrong (a Switch set years ahead makes every certificate look out of
    // date). Also any failed connection while the clock is plainly wrong.
    const bool credentials = result == RC_INVALID_CREDENTIALS || result == RC_EXPIRED_TOKEN;
    g_loginClock = !credentials && ((error && (strstr(error, "certificate") || strstr(error, "SSL"))) || ClockLooksWrong());
    g_loginError = result == RC_INVALID_CREDENTIALS ? "WRONG USER NAME OR PASSWORD"
                 : result == RC_EXPIRED_TOKEN ? "LOGIN EXPIRED: LOG IN AGAIN"
                 : g_loginClock ? "COULD NOT CHECK THE SERVER: IS THIS DEVICE'S DATE AND TIME RIGHT?"
                 : Shown(error, 30);
    if (g_loginClock) fprintf(stderr, "[achievements] login failed, the clock may be wrong: %s\n", error ? error : "");
    if (g_loginError.empty()) g_loginError = "ERROR " + std::to_string(result);
    // (A token the server no longer takes: logged out, to log in again with the password.)
    if ((result == RC_INVALID_CREDENTIALS || result == RC_EXPIRED_TOKEN) && g_account)
    {
        g_account->token.clear();
        if (g_save) g_save();
    }
    if (credentials || g_loginTries == 0) Say("RETROACHIEVEMENTS: LOGIN FAILED: " + g_loginError); // (once, not on every retry)
    if (!credentials) ScheduleRetry(g_retryLogin, g_loginTries, "the login");
}

void LoginWithToken()
{
    if (!g_client || !g_account || !g_account->on || g_account->token.empty() || g_loggingIn) return;
    if (rc_client_get_user_info(g_client)) return;
    g_loggingIn = true;
    rc_client_begin_login_with_token(g_client, g_account->user.c_str(), g_account->token.c_str(), LoggedIn, nullptr);
}
}

// ---------------------------------------------------------------- the interface

void Start(Account* account, const std::string& product, std::function<void()> save)
{
    if (g_client) return;
    g_account = account;
    g_save = std::move(save);
    g_client = rc_client_create(ReadMemory, ServerCall);
    if (!g_client) return;
    // Casual only (achievements.h).
    rc_client_set_hardcore_enabled(g_client, 0);
    rc_client_set_allow_background_memory_reads(g_client, 0);
    rc_client_set_event_handler(g_client, Event);
    rc_client_enable_logging(g_client, RC_CLIENT_LOG_LEVEL_WARN, Log);
    // "PokemonDSWidescreen/0.4.2 (Windows) rcheevos/12.5.0": the program as RetroAchievements
    // asks for it (its own name and version, never another emulator's).
    char clause[64] = {};
    rc_client_get_user_agent_clause(g_client, clause, sizeof clause);
    g_userAgent = product + " (" + SystemName() + ") " + clause;
    g_quit = false;
    g_retryLogin = g_retryLoad = false;
    g_loginTries = g_loadTries = 0;
    if (const char* f = getenv("SSR_TEST_RA_FAIL")) g_testFail.store(atoi(f));
    g_worker = std::thread(Worker);
    UseHost();
    LoginWithToken();
}

std::string Fingerprint(const std::vector<uint8_t>& rom)
{
    char hash[33] = {};
    if (rom.empty() || !rc_hash_generate_from_buffer(hash, RC_CONSOLE_NINTENDO_DS, rom.data(), rom.size())) return std::string();
    return hash;
}

std::string FingerprintGba(const std::vector<uint8_t>& rom)
{
    char hash[33] = {};
    if (rom.empty() || !rc_hash_generate_from_buffer(hash, RC_CONSOLE_GAMEBOY_ADVANCE, rom.data(), rom.size())) return std::string();
    return hash;
}

// Drops the game that was being followed, so another (a GBA game after a DS one, or the reverse)
// can take its place. The reader stays as the caller left it.
void UnloadGame()
{
    if (g_client && (g_loaded || g_loading))
    {
        rc_client_unload_game(g_client);
        g_loaded = g_loading = false;
    }
    g_hash.clear();
    g_gameLine.clear();
    g_detail.clear();
}

void SetGame(melonDS::NDS* nds, const std::string& fingerprint)
{
    g_read.store(nullptr);
    g_readUd.store(nullptr);
    g_nds = nds;
    UnloadGame();
    g_hash = fingerprint;
    fprintf(stderr, "[achievements] ROM fingerprint %s\n", g_hash.empty() ? "(none)" : g_hash.c_str());
    LoadGame();
}

void SetGameMemory(MemoryRead read, void* userdata, const std::string& fingerprint)
{
    g_nds = nullptr;
    g_readUd.store(userdata);
    g_read.store(read);
    UnloadGame();
    g_hash = fingerprint;
    fprintf(stderr, "[achievements] ROM fingerprint %s\n", g_hash.empty() ? "(none)" : g_hash.c_str());
    LoadGame();
}

void ClearGame()
{
    UnloadGame();
    g_nds = nullptr;
    g_read.store(nullptr);
    g_readUd.store(nullptr);
}

void Pump(bool paused);

void BeginSession(Account* account, const std::string& product, std::function<void()> save)
{
    if (g_client) return;
    Start(account, std::move(product), std::move(save));
    g_closeOnEnd = g_client != nullptr;
}

void EndSession()
{
    if (!g_client)
    {
        g_read.store(nullptr);
        g_readUd.store(nullptr);
        return;
    }
    const bool close = g_closeOnEnd;
    ClearGame();
    if (!close) return;
    // Drop queued badge downloads immediately on exit; only pending rc_client requests (unlocks) need draining.
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        for (auto it = g_requests.begin(); it != g_requests.end(); )
        {
            if (!it->callback)
            {
                if (auto* name = static_cast<std::string*>(it->data))
                {
                    auto b = g_badges.find(*name);
                    if (b != g_badges.end() && b->second.state == 1) b->second.state = 0;
                    delete name;
                }
                it = g_requests.erase(it);
            }
            else ++it;
        }
    }
    // (An unlock that has not gone yet is sent before the client is closed, bounded so exit cannot stall for 40 s.)
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    for (;;)
    {
        Pump(true);
        std::unique_lock<std::mutex> lock(g_queueMutex);
        if (g_requests.empty() && !g_busy.load()) break;
        if (std::chrono::steady_clock::now() >= deadline) break;
        g_queueWake.wait_for(lock, std::chrono::milliseconds(50));
    }
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        g_quit = true;
        for (auto& r : g_requests)
            if (!r.callback && r.data) delete static_cast<std::string*>(r.data);
        g_requests.clear();
    }
    g_queueWake.notify_all();
    if (g_worker.joinable()) g_worker.join();
    Pump(true);
    {
        // (Anything still queued belongs to this client, which is about to go.)
        std::lock_guard<std::mutex> lock(g_queueMutex);
        for (auto& r : g_requests)
            if (!r.callback && r.data) delete static_cast<std::string*>(r.data);
        for (auto& r : g_responses)
            if (!r.callback && r.data) delete static_cast<std::string*>(r.data);
        g_requests.clear();
        g_responses.clear();
    }
    rc_client_destroy(g_client);
    g_client = nullptr;
    g_account = nullptr;
    g_save = nullptr;
    g_closeOnEnd = false;
    g_loaded = g_loading = false;
}

bool Active()
{
    return g_client && g_account && g_account->on && g_loaded && !g_cheats;
}

void DoFrame()
{
    if (Active()) rc_client_do_frame(g_client);
}

void Pump(bool paused)
{
    if (!g_client) return;
    for (;;)
    {
        Response r;
        {
            std::lock_guard<std::mutex> lock(g_queueMutex);
            if (g_responses.empty()) break;
            r = std::move(g_responses.front());
            g_responses.pop_front();
        }
        if (!r.callback)
        {
            // (A badge: kept in the folder and made ready, or noted as not to be had.)
            std::string* name = (std::string*)r.data;
            BadgePixels& b = g_badges[*name];
            if (r.status == 200 && DecodeBadge(r.body, b))
            {
                if (!g_badgeDir.empty())
                {
#ifdef _WIN32
                    _mkdir(g_badgeDir.c_str());
#else
                    mkdir(g_badgeDir.c_str(), 0777);
#endif
                    if (FILE* f = fopen((g_badgeDir + "/" + *name + ".png").c_str(), "wb"))
                    {
                        fwrite(r.body.data(), 1, r.body.size(), f);
                        fclose(f);
                    }
                }
            }
            else
            {
                b.state = 3;
                fprintf(stderr, "[achievements] badge %s: not had (%d)\n", name->c_str(), r.status);
            }
            delete name;
            g_badgeVersion++;
            continue;
        }
        rc_api_server_response_t a;
        memset(&a, 0, sizeof a);
        a.body = r.body.c_str();
        a.body_length = r.body.size();
        a.http_status_code = r.status;
        r.callback(&a, r.data);
    }
    if ((g_retryLogin || g_retryLoad) && std::chrono::steady_clock::now() >= g_retryAt)
    {
        if (g_retryLogin) { g_retryLogin = false; fprintf(stderr, "[achievements] trying the login again\n"); LoginWithToken(); }
        else { g_retryLoad = false; fprintf(stderr, "[achievements] loading the game's achievements again\n"); LoadGame(); }
    }
    // (Without frames, rc_client's timed work: pings for rich presence, unlocks sent again.)
    if ((paused || g_cheats) && g_account && g_account->on && rc_client_get_user_info(g_client)) rc_client_idle(g_client);
    UpdateGameLine();
}

void Reset()
{
    if (g_client && g_loaded) rc_client_reset(g_client);
}

void SetCheats(bool anyOn)
{
    if (anyOn == g_cheats) return;
    g_cheats = anyOn;
    if (g_loaded && g_account && g_account->on)
    {
        Say(anyOn ? "ACHIEVEMENTS PAUSED WHILE CHEATS ARE ON" : "ACHIEVEMENTS ON AGAIN");
        // (What was in progress while cheats were on does not count.)
        if (!anyOn) rc_client_reset(g_client);
    }
}

void SetOn(bool on)
{
    if (!g_account) return;
    g_account->on = on;
    if (g_save) g_save();
    if (!g_client) return;
    if (on)
    {
        LoginWithToken();
        LoadGame();
    }
    else if (g_loaded || g_loading)
    {
        rc_client_unload_game(g_client);
        g_loaded = g_loading = false;
        g_gameLine.clear();
    }
}

void Login(const std::string& user, const std::string& password)
{
    if (!g_client || g_loggingIn || user.empty() || password.empty()) return;
    if (rc_client_get_user_info(g_client)) Logout();
    // (The user name is kept only once the login works: LoggedIn.)
    g_loggingIn = true;
    g_loginError.clear();
    g_detail.clear();
    rc_client_begin_login_with_password(g_client, user.c_str(), password.c_str(), LoggedIn, nullptr);
}

void Logout()
{
    if (!g_client) return;
    if (g_loaded || g_loading) rc_client_unload_game(g_client);
    g_loaded = g_loading = false;
    rc_client_logout(g_client);
    if (g_account)
    {
        g_account->token.clear();
        if (g_save) g_save();
    }
    g_gameLine.clear();
}

std::string AccountLine()
{
    if (!g_client) return "-";
    if (g_loggingIn) return "LOGGING IN...";
    if (const rc_client_user_t* u = rc_client_get_user_info(g_client))
        return Shown(u->display_name ? u->display_name : u->username, 18);
    if (!g_loginError.empty()) return g_loginClock ? "CHECK THE CLOCK" : "LOGIN FAILED";
    if (g_account && !g_account->token.empty()) return Shown(g_account->user.c_str(), 18);
    return "NOT LOGGED IN";
}

std::string Detail()
{
    if (!g_loginError.empty() && !(g_client && rc_client_get_user_info(g_client))) return g_loginError;
    return g_detail;
}

bool LoggedIn()
{
    return g_account && !g_account->token.empty();
}

std::string GameLine()
{
    return g_gameLine.empty() ? "-" : g_gameLine;
}

bool Busy()
{
    return g_loggingIn || g_loading;
}

bool PopMessage(std::string& message)
{
    std::lock_guard<std::mutex> lock(g_msgMutex);
    if (g_messages.empty()) return false;
    message = std::move(g_messages.front());
    g_messages.pop_front();
    return true;
}

bool PopUnlock(Unlock& unlock)
{
    std::lock_guard<std::mutex> lock(g_unlockMutex);
    if (g_unlocks.empty()) return false;
    unlock = std::move(g_unlocks.front());
    g_unlocks.pop_front();
    return true;
}

std::vector<Row> List()
{
    std::vector<Row> unlocked, locked;
    if (!g_client || !g_loaded) return unlocked;
    rc_client_achievement_list_t* list =
        rc_client_create_achievement_list(g_client, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
    if (!list) return unlocked;
    for (uint32_t b = 0; b < list->num_buckets; b++)
        for (uint32_t i = 0; i < list->buckets[b].num_achievements; i++)
        {
            const rc_client_achievement_t* a = list->buckets[b].achievements[i];
            if (!a) continue;
            Row r;
            r.title = a->title ? a->title : "";
            r.description = a->description ? a->description : "";
            r.progress = a->measured_progress;
            r.points = a->points;
            r.unlocked = a->unlocked != RC_CLIENT_ACHIEVEMENT_UNLOCKED_NONE;
            r.unlockTime = (int64_t)a->unlock_time;
            r.rarity = a->rarity;
            r.badge = a->badge_name;
            (r.unlocked ? unlocked : locked).push_back(std::move(r));
        }
    rc_client_destroy_achievement_list(list);
    unlocked.insert(unlocked.end(), locked.begin(), locked.end());
    return unlocked;
}

void SetBadgeFolder(const std::string& folder)
{
    g_badgeDir = folder;
}

unsigned BadgeVersion()
{
    return g_badgeVersion.load();
}

bool Badge(const std::string& name, bool locked, std::vector<uint32_t>& argb, int& w, int& h)
{
    if (!BadgeNameOk(name)) return false;
    BadgePixels& b = g_badges[name];
    if (b.state == 0)
    {
        // (First from the folder; else asked of the server, on the requests' thread.)
        std::string bytes;
        if (!g_badgeDir.empty() && ReadBadgeFile(g_badgeDir + "/" + name + ".png", bytes) && DecodeBadge(bytes, b)) {}
        else if (g_client)
        {
            b.state = 1;
            Request r{"https://media.retroachievements.org/Badge/" + name + ".png", "", "", nullptr, new std::string(name)};
            std::lock_guard<std::mutex> lock(g_queueMutex);
            g_requests.push_back(std::move(r));
            g_queueWake.notify_one();
        }
        else b.state = 3;
    }
    if (b.state != 2) return false;
    argb = locked ? b.grey : b.px;
    w = b.w;
    h = b.h;
    return true;
}

bool LoginForToken(const std::string& user, const std::string& password, const std::string& product,
                   std::string& outUser, std::string& outToken, std::string& error)
{
    if (user.empty() || password.empty())
    {
        error = "USER NAME AND PASSWORD NEEDED";
        return false;
    }
    rc_api_login_request_t params = {};
    params.username = user.c_str();
    params.password = password.c_str();
    rc_api_request_t request;
    if (rc_api_init_login_request(&request, &params) != RC_OK)
    {
        error = "COULD NOT MAKE THE REQUEST";
        return false;
    }
    int status = 0;
    std::string body;
    const bool sent = HttpPost(request.url, request.post_data ? request.post_data : "", request.content_type ? request.content_type : "",
                               product + " (" + SystemName() + ")", status, body, error);
    rc_api_destroy_request(&request);
    if (!sent)
    {
        if (error.empty()) error = "NO CONNECTION";
        return false;
    }
    rc_api_server_response_t answer = {};
    answer.body = body.c_str();
    answer.body_length = body.size();
    answer.http_status_code = status;
    rc_api_login_response_t response = {};
    const int rc = rc_api_process_login_server_response(&response, &answer);
    const bool ok = rc == RC_OK && response.response.succeeded && response.api_token && *response.api_token;
    if (ok)
    {
        outUser = response.username ? response.username : user;
        outToken = response.api_token;
    }
    else
        error = response.response.error_message && *response.response.error_message ? response.response.error_message
              : status ? "THE SERVER SAID NO (" + std::to_string(status) + ")" : "NO ANSWER";
    rc_api_destroy_login_response(&response);
    fprintf(stderr, "[achievements] login from the game list: %s\n", ok ? "done" : error.c_str());
    return ok;
}

void Stop()
{
    if (!g_client) return;
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        g_quit = true;
        g_queueWake.notify_all();
    }
    // (A request on its way is left to finish on its own: the program is ending.)
    fprintf(stderr, "[exit] achievements: letting the request thread go%s\n", g_busy.load() ? " (it is in a request)" : "");
    fflush(stderr);
#ifdef __SWITCH__
    // (On the Switch, letting it go (detach) never returned: the program stopped there for good
    // when it ended. The thread is kept instead, in an object never destroyed, so that nothing
    // waits for it: the program's end takes it down.)
    // (Idle, it ends by itself the moment it is told to quit: joined, so no thread of ours is
    // still running when the program hands back to the Homebrew Menu. In a request, given two
    // seconds, then kept as before.)
    if (g_worker.joinable())
    {
        for (int i = 0; i < 40 && g_busy.load(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
        if (!g_busy.load()) g_worker.join();
        else new std::thread(std::move(g_worker));
    }
#else
    if (g_worker.joinable()) g_worker.detach();
#endif
    fprintf(stderr, "[exit] achievements: the game's set%s\n", g_loaded ? " unloaded" : "");
    fflush(stderr);
    if (g_loaded) rc_client_unload_game(g_client);
    g_nds = nullptr;
    g_read.store(nullptr);
    g_readUd.store(nullptr);
    g_loaded = false;
    // (Not destroyed: the request thread may still hand it an answer. The program ends next.)
}

}
