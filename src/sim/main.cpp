// The stopwatch in a terminal: the real application core with a keyboard instead of buttons.
#include <poll.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <random>

#include "../common/BuildInfo.h"
#include "Screenshots.h"
#include "SimTransports.h"
#include "TerminalRenderer.h"
#include "msp/App.h"
#include "msp_posix/FileStorage.h"

namespace {

using msp::ButtonId;

class SystemClock : public msp::IClock {
public:
    uint64_t monotonicMs() const override {
        using namespace std::chrono;
        return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now() - start_).count());
    }
    std::optional<int64_t> wallClockMs() const override {
        using namespace std::chrono;
        return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
    }

private:
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
};

class SystemRandom : public msp::IRandom {
public:
    uint32_t next() override { return device_(); }

private:
    std::random_device device_;
};

// Puts the terminal into "one key at a time" mode and restores it at the end.
class RawTerminal {
public:
    RawTerminal() : active_(isatty(STDIN_FILENO) && isatty(STDOUT_FILENO)) {
        if (active_) {
            tcgetattr(STDIN_FILENO, &saved_);
            termios raw = saved_;
            raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
            tcsetattr(STDIN_FILENO, TCSANOW, &raw);
            printf("\x1b[2J\x1b[?25l");  // clear, hide the cursor
        }
    }
    ~RawTerminal() {
        if (active_) {
            tcsetattr(STDIN_FILENO, TCSANOW, &saved_);
            printf("\x1b[?25h\n");
        }
    }
    bool active() const { return active_; }

private:
    bool active_;
    termios saved_{};
};

// A terminal reports keys, not "down" and "up". So a key presses the virtual button for a fixed time.
class VirtualButton {
public:
    explicit VirtualButton(ButtonId id) : detector_(id, true) {}
    void press(uint64_t now, uint32_t ms) { releaseAt_ = now + ms; }
    bool busy(uint64_t now) const { return now < releaseAt_ + 60; }
    void update(uint64_t now, msp::App& app) {
        detector_.update(now >= releaseAt_, now, [&app](const msp::ButtonEvent& e) { app.onButton(e); });
    }

private:
    msp::ButtonDetector detector_;
    uint64_t releaseAt_ = 0;
};

struct Options {
    std::string data = "./sim-data";
    std::string url;
    std::string token = "dev-token";
    std::string screenshots;
};

constexpr const char* kUsage =
    "Usage: make sim ARGS=\"...\"\n"
    "  --data DIR          where to store results (default ./sim-data)\n"
    "  --sync-url URL      sync with a real server, e.g. http://localhost:8080/api/stopwatch/v1/results\n"
    "  --token TOKEN       API token (default dev-token)\n"
    "  --screenshots DIR   save pictures of all screens and exit\n";

bool parse(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; i += 2) {
        std::string* target = nullptr;
        if (strcmp(argv[i], "--data") == 0) {
            target = &o.data;
        } else if (strcmp(argv[i], "--sync-url") == 0) {
            target = &o.url;
        } else if (strcmp(argv[i], "--token") == 0) {
            target = &o.token;
        } else if (strcmp(argv[i], "--screenshots") == 0) {
            target = &o.screenshots;
        }
        if (target == nullptr || i + 1 >= argc) {
            return false;
        }
        *target = argv[i + 1];
    }
    return true;
}

// One key, or 0. Arrow keys arrive as three characters: ESC [ A.
int readKey(bool& inputOpen) {
    pollfd input{STDIN_FILENO, POLLIN, 0};
    char c = 0;
    if (!inputOpen || poll(&input, 1, 0) <= 0) {
        return 0;
    }
    if (read(STDIN_FILENO, &c, 1) != 1) {
        inputOpen = false;
        return 0;
    }
    if (c != '\x1b') {
        return c;
    }
    char rest[2] = {};
    if (poll(&input, 1, 5) > 0 && read(STDIN_FILENO, rest, 2) == 2 && rest[0] == '[') {
        return rest[1] == 'A' ? 'w' : rest[1] == 'B' ? 's' : 0;
    }
    return 0;
}

volatile std::sig_atomic_t interrupted = 0;

// Without a terminal (scripts), print one line per change instead of drawing.
void printPlain(const msp::ScreenModel& s) {
    printf("[%s] %s%s | %s | pending=%zu\n", s.status.label.c_str(), s.big.c_str(), s.title.c_str(),
           s.line1.c_str(), s.status.pending);
    fflush(stdout);
}

}  // namespace

int main(int argc, char** argv) {
    Options options;
    if (!parse(argc, argv, options)) {
        fputs(kUsage, stderr);
        return 2;
    }
    if (!options.screenshots.empty()) {
        return saveScreenshots(options.screenshots) ? 0 : 1;
    }
    mkdir(options.data.c_str(), 0755);

    SystemClock clock;
    SystemRandom random;
    msp::FileStorage storage(options.data);
    PretendTransport pretend;
    HttpTransport http(options.url, options.token, "msp-simulator", kFirmwareVersion);
    msp::ISyncTransport& transport = options.url.empty() ? static_cast<msp::ISyncTransport&>(pretend) : http;
    msp::App app(
        clock, random, storage, transport,
        {kFirmwareVersion, kGitHash, "msp-simulator", options.url.empty() ? "simulated" : "this computer"});
    app.begin();

    signal(SIGINT, [](int) { interrupted = 1; });
    RawTerminal terminal;
    VirtualButton big(ButtonId::Big), up(ButtonId::Up), down(ButtonId::Down);
    bool pixels = false;
    bool lowBattery = false;
    bool inputOpen = true;
    bool quit = false;
    uint64_t nextFrame = 0;
    uint64_t nextBattery = 0;
    msp::ScreenModel shown;

    while (!quit && !interrupted) {
        const uint64_t now = clock.monotonicMs();
        const bool ready = !big.busy(now) && !up.busy(now) && !down.busy(now);
        switch (ready ? readKey(inputOpen) : 0) {
            case ' ':
                big.press(now, 100);
                break;
            case 'h':
            case 'f':
                big.press(now, 1700);
                break;
            case 'w':
                up.press(now, 100);
                break;
            case 's':
                down.press(now, 100);
                break;
            case 'n':
                pretend.online = !pretend.online;
                break;
            case 'b':
                lowBattery = !lowBattery;
                break;
            case 'v':
                pixels = !pixels;
                printf("\x1b[2J");
                break;
            case 'q':
                quit = true;
                break;
            default:
                break;
        }
        big.update(now, app);
        up.update(now, app);
        down.update(now, app);
        if (now >= nextBattery) {
            nextBattery = now + 1000;
            app.onBatterySample(lowBattery ? 3200 : 3930);
        }
        app.tick();

        const msp::ScreenModel screen = app.screen();
        if (!terminal.active()) {
            if (screen != shown) {
                printPlain(screen);
                shown = screen;
            }
        } else if (now >= nextFrame) {
            nextFrame = now + 60;
            printf("\x1b[H%s\n  %s\n\n", (pixels ? renderPixels(screen) : renderAscii(screen)).c_str(),
                   renderRing(app.leds()).c_str());
            printf(
                "  space = big button    h = hold it (long press)    w/s or arrows = up/down\n"
                "  v = real pixels (wide terminal)   n = network: %-7s  b = battery: %-5s  q = quit\n"
                "  Data: %s\x1b[K\n",
                !options.url.empty() ? "real" : (pretend.online ? "online" : "OFFLINE"),
                lowBattery ? "EMPTY" : "ok", options.data.c_str());
            fflush(stdout);
        }
        usleep(5000);
    }
    return 0;
}
