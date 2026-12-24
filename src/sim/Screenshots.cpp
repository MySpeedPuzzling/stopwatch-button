#include "Screenshots.h"

#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>

#include "SimTransports.h"
#include "TerminalRenderer.h"
#include "msp/App.h"

namespace {

struct ManualClock : msp::IClock {
    uint64_t now = 1000;
    uint64_t monotonicMs() const override { return now; }
    std::optional<int64_t> wallClockMs() const override { return 1798135200000 + static_cast<int64_t>(now); }
};

struct CountingRandom : msp::IRandom {
    uint32_t value = 0;
    uint32_t next() override { return ++value * 2654435761u; }
};

struct RamStorage : msp::IStorage {
    std::map<std::string, std::string> files;
    bool append(const char* name, std::string_view bytes) override {
        files[name] += std::string(bytes);
        return true;
    }
    bool readLines(const char* name, const LineVisitor& visit) override {
        const std::string content = files[name];
        for (size_t start = 0, end; (end = content.find('\n', start)) != std::string::npos; start = end + 1) {
            visit(std::string_view(content).substr(start, end - start), true);
        }
        return true;
    }
    bool replace(const char* name, const std::function<bool(const LineSink&)>& produce) override {
        std::string content;
        const bool ok = produce([&](std::string_view line) {
            content += std::string(line) + "\n";
            return true;
        });
        files[name] = content;
        return ok;
    }
    size_t size(const char* name) override { return files[name].size(); }
};

struct InstantTransport : msp::ISyncTransport {
    bool online = true;
    msp::SyncOutcome outcome;
    bool configured() const override { return true; }
    bool begin(const std::vector<msp::Result>& batch) override {
        outcome = msp::SyncOutcome{};
        outcome.status = online ? msp::SyncStatus::Ok : msp::SyncStatus::NoNetwork;
        for (const msp::Result& r : batch) {
            outcome.acknowledged.push_back(r.id);
        }
        return true;
    }
    std::optional<msp::SyncOutcome> poll() override { return outcome; }
};

class Player {
public:
    explicit Player(std::string directory) : directory_(std::move(directory)) { boot(); }

    void boot() {
        app_ = std::make_unique<msp::App>(clock_, random_, storage_, transport_,
                                          msp::AppInfo{"0.1.0", "abc1234", "msp-a1b2c3d4e5f6", "Home"});
        app_->begin();
        wait(0);
    }
    void wait(uint64_t ms) {
        for (const uint64_t end = clock_.now + ms; clock_.now < end;) {
            clock_.now += std::min<uint64_t>(1000, end - clock_.now);
            app_->onBatterySample(batteryMv);
            app_->tick();
        }
        app_->tick();
    }
    void click(msp::ButtonId id) {
        using msp::ButtonEventType;
        for (const auto type :
             {ButtonEventType::Press, ButtonEventType::Release, ButtonEventType::ShortClick}) {
            app_->onButton({id, type, clock_.now, clock_.now});
        }
        app_->tick();
    }
    void hold() {
        app_->onButton({msp::ButtonId::Big, msp::ButtonEventType::Press, clock_.now, clock_.now});
        app_->onButton({msp::ButtonId::Big, msp::ButtonEventType::LongPress, clock_.now, clock_.now});
        app_->tick();
    }
    void openMenuItem(int index) {
        for (int i = 0; i <= index; ++i) {
            click(msp::ButtonId::Down);
        }
        click(msp::ButtonId::Big);
    }
    void closeMenu() {
        hold();
        hold();
    }
    void save(const char* name) {
        const std::string path = directory_ + "/" + name + ".pbm";
        FILE* file = fopen(path.c_str(), "w");
        if (file == nullptr) {
            ok = false;
            return;
        }
        const std::string image = renderPbm(app_->screen());
        ok = fwrite(image.data(), 1, image.size(), file) == image.size() && ok;
        fclose(file);
    }

    void goOffline() { transport_.online = false; }

    bool ok = true;
    uint32_t batteryMv = 3930;

private:
    std::string directory_;
    ManualClock clock_;
    CountingRandom random_;
    RamStorage storage_;
    InstantTransport transport_;
    std::unique_ptr<msp::App> app_;
};

}  // namespace

bool saveScreenshots(const std::string& directory) {
    mkdir(directory.c_str(), 0755);
    constexpr auto kBig = msp::ButtonId::Big;
    constexpr uint64_t kMinute = 60000;
    Player p(directory);
    p.wait(2000);
    for (const uint64_t seconds : {3723, 2718, 5025, 1984, 4410, 2551}) {
        if (seconds == 2551) {
            p.goOffline();
        }
        p.click(kBig);
        p.wait(seconds * 1000);
        p.hold();
        p.save("finished");
        p.wait(2000);
        p.click(kBig);
    }
    p.save("ready");
    p.click(msp::ButtonId::Down);
    p.save("menu");
    p.hold();
    const char* pages[] = {"history", "battery", "sync", "settings", "hardware-test", "about"};
    for (int i = 0; i < 6; ++i) {
        p.openMenuItem(i + 1);
        p.save(pages[i]);
        p.closeMenu();
    }
    p.click(kBig);
    p.wait(83 * kMinute + 45000);
    p.save("running");
    p.click(kBig);
    p.save("paused");
    p.click(kBig);
    p.wait(1000);
    p.boot();
    p.wait(1000);
    p.save("recovered");
    p.click(kBig);
    p.wait(100 * 60 * kMinute);
    p.save("marathon");
    p.batteryMv = 3200;
    p.wait(2 * kMinute);
    p.save("battery-empty");
    return p.ok;
}
