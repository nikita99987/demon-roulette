#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/string.hpp>
#include <Geode/utils/general.hpp>
#include <cmath>
#include <map>
#include <random>

using namespace geode::prelude;

static constexpr char const* NAMES[5] = {"Easy", "Medium", "Hard", "Insane", "Extreme"};

static int saved(char const* key, int def = 0) {
    return Mod::get()->getSavedValue<int>(key, def);
}
static void save(char const* key, int value) {
    Mod::get()->setSavedValue<int>(key, value);
}
static int randomInt(int min, int max) {
    static std::mt19937 rng(std::random_device{}());
    return std::uniform_int_distribution<int>(min, max)(rng);
}
static int toInt(std::string const& s) {
    return utils::numFromString<int>(s).unwrapOr(0);
}

struct Demon {
    int id;
    std::string name;
};

class RoulettePopup : public geode::Popup {
    async::TaskHolder<web::WebResponse> m_request;
    std::vector<Demon> m_demons;
    CCNode* m_wheel = nullptr;
    CCLabelBMFont* m_info = nullptr;
    CCMenuItemSpriteExtra* m_diffButtons[5] = {};
    std::map<int, int> m_totals;
    int m_winner = 0;
    int m_retries = 0;
    bool m_busy = false;

    bool init() {
        if (!Popup::init(430.f, 290.f)) return false;
        this->setTitle("Demon Roulette");

        m_wheel = CCNode::create();
        m_wheel->setPosition({145.f, 135.f});
        m_mainLayer->addChild(m_wheel);

        auto pointer = CCLabelBMFont::create("V", "goldFont.fnt");
        pointer->setPosition({145.f, 244.f});
        m_mainLayer->addChild(pointer, 5);

        for (int i = 0; i < 5; i++) {
            auto btn = this->button(NAMES[i], {352.f, 245.f - i * 27.f}, menu_selector(RoulettePopup::onDifficulty));
            btn->setTag(i + 1);
            m_diffButtons[i] = btn;
        }
        this->button("SPIN", {310.f, 105.f}, menu_selector(RoulettePopup::onSpin));
        this->button("PLAY", {385.f, 105.f}, menu_selector(RoulettePopup::onPlay));
        this->button("NEXT", {310.f, 25.f}, menu_selector(RoulettePopup::onNext));
        this->button("RESET", {385.f, 25.f}, menu_selector(RoulettePopup::onReset));

        m_info = CCLabelBMFont::create("", "bigFont.fnt");
        m_info->setPosition({350.f, 66.f});
        m_mainLayer->addChild(m_info);

        this->drawWheel();
        this->refresh();
        return true;
    }

    CCMenuItemSpriteExtra* button(char const* text, CCPoint pos, SEL_MenuHandler handler) {
        auto sprite = ButtonSprite::create(text, "bigFont.fnt", "GJ_button_01.png", .8f);
        sprite->setScale(.65f);
        auto item = CCMenuItemSpriteExtra::create(sprite, this, handler);
        item->setPosition(pos);
        m_buttonMenu->addChild(item);
        return item;
    }

    void drawWheel() {
        m_wheel->stopAllActions();
        m_wheel->removeAllChildren();
        m_wheel->setRotation(0.f);

        int count = m_demons.empty() ? 10 : static_cast<int>(m_demons.size());
        float step = 360.f / count;
        float radius = 105.f;
        float const rad = 3.14159265f / 180.f;

        auto draw = CCDrawNode::create();
        m_wheel->addChild(draw);

        for (int i = 0; i < count; i++) {
            std::vector<CCPoint> points = {{0.f, 0.f}};
            for (int j = 0; j <= 8; j++) {
                float a = (i + j / 8.f) * step * rad;
                points.push_back({std::sin(a) * radius, std::cos(a) * radius});
            }
            ccColor4F color = i % 2 ? ccColor4F{.55f, .08f, .1f, 1.f} : ccColor4F{.2f, .05f, .25f, 1.f};
            if (count % 2 && i == count - 1) color = {.1f, .2f, .45f, 1.f};
            draw->drawPolygon(points.data(), points.size(), color, .7f, {1.f, 1.f, 1.f, 1.f});

            float mid = (i + .5f) * step;
            std::string text = m_demons.empty() ? "?" : m_demons[i].name;
            auto label = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
            label->limitLabelWidth(70.f, .35f, .1f);
            label->setPosition({std::sin(mid * rad) * 62.f, std::cos(mid * rad) * 62.f});
            label->setRotation(mid - 90.f);
            m_wheel->addChild(label);
        }
    }

    void refresh() {
        int diff = saved("diff", 1);
        for (int i = 0; i < 5; i++) {
            m_diffButtons[i]->setOpacity(i + 1 == diff ? 255 : 90);
        }
        int target = saved("target", 1);
        auto name = Mod::get()->getSavedValue<std::string>("level-name", "");
        std::string text = target > 100 ? std::string("YOU WIN!") : fmt::format(
            "Goal: {}%  Best: {}%\n{}", target, saved("best"), name.empty() ? "Press SPIN" : name
        );
        this->status(text);
    }

    void status(std::string const& text) {
        m_info->setString(text.c_str());
        m_info->limitLabelWidth(145.f, .4f, .1f);
    }

    void onDifficulty(CCObject* sender) {
        if (m_busy) return;
        if (saved("target", 1) > 1 || saved("level-id")) {
            return this->alert("Press RESET to change difficulty.");
        }
        save("diff", sender->getTag());
        m_demons.clear();
        this->drawWheel();
        this->refresh();
    }

    void alert(char const* text) {
        FLAlertLayer::create("Demon Roulette", text, "OK")->show();
    }

    void onSpin(CCObject*) {
        if (m_busy) return;
        if (saved("target", 1) > 100) return this->alert("You won! Press RESET.");
        if (saved("level-id")) return this->alert("Beat the goal on this demon, then press NEXT.");
        m_busy = true;
        m_retries = 0;
        this->status("Loading...");
        int diff = saved("diff", 1);
        if (m_totals.contains(diff)) this->fetchRandomPage();
        else this->fetch(0);
    }

    void fetchRandomPage() {
        int pages = std::max(1, (m_totals[saved("diff", 1)] + 9) / 10);
        this->fetch(randomInt(0, pages - 1));
    }

    void fetch(int page) {
        // diff=-2: demons, demonFilter 1..5: easy..extreme, type=2: all by likes
        auto body = fmt::format(
            "gameVersion=22&binaryVersion=45&type=2&str=&diff=-2&demonFilter={}&len=-&star=1&page={}&secret=Wmfd2893gb7",
            saved("diff", 1), page
        );
        auto req = web::WebRequest();
        req.userAgent("");
        req.header("Content-Type", "application/x-www-form-urlencoded");
        req.timeout(asp::Duration::fromSecs(15));
        req.bodyString(body);
        m_request.spawn(
            req.post("https://www.boomlings.com/database/getGJLevels21.php"),
            [this](web::WebResponse res) { this->onResponse(std::move(res)); }
        );
    }

    void fail() {
        m_busy = false;
        this->refresh();
        this->alert("Could not load demons. Try again in a minute.");
    }

    void onResponse(web::WebResponse res) {
        if (!res.ok()) return this->fail();
        auto data = res.string().unwrapOr("");
        auto parts = utils::string::split(data, "#");
        int diff = saved("diff", 1);

        // empty page (too deep): shrink the range and try again
        if (parts.size() < 4 || parts[0].empty()) {
            if (!m_totals.contains(diff) || ++m_retries > 6) return this->fail();
            m_totals[diff] /= 2;
            return this->fetchRandomPage();
        }
        if (!m_totals.contains(diff)) {
            m_totals[diff] = toInt(utils::string::split(parts[3], ":")[0]);
            return this->fetchRandomPage();
        }

        m_demons.clear();
        for (auto const& entry : utils::string::split(parts[0], "|")) {
            auto kv = utils::string::split(entry, ":");
            Demon demon{0, ""};
            for (size_t i = 0; i + 1 < kv.size(); i += 2) {
                if (kv[i] == "1") demon.id = toInt(kv[i + 1]);
                if (kv[i] == "2") demon.name = kv[i + 1];
            }
            if (demon.id) m_demons.push_back(demon);
        }
        if (m_demons.empty()) return this->fail();
        this->spin();
    }

    void spin() {
        this->drawWheel();
        this->status("Spinning...");
        int count = static_cast<int>(m_demons.size());
        m_winner = randomInt(0, count - 1);
        float angle = 360.f * 6 - (m_winner + .5f) * 360.f / count;
        m_wheel->runAction(CCSequence::create(
            CCEaseExponentialOut::create(CCRotateBy::create(5.f, angle)),
            CCCallFunc::create(this, callfunc_selector(RoulettePopup::onSpinDone)),
            nullptr
        ));
    }

    void onSpinDone() {
        auto const& demon = m_demons[m_winner];
        save("level-id", demon.id);
        save("best", 0);
        Mod::get()->setSavedValue<std::string>("level-name", demon.name);
        m_busy = false;
        this->refresh();
    }

    void onPlay(CCObject*) {
        int id = saved("level-id");
        if (m_busy || !id) return;
        auto search = GJSearchObject::create(SearchType::Search, std::to_string(id));
        auto scene = LevelBrowserLayer::scene(search);
        this->onClose(nullptr);
        CCDirector::get()->replaceScene(CCTransitionFade::create(.5f, scene));
    }

    void onNext(CCObject*) {
        if (m_busy || !saved("level-id")) return;
        int best = saved("best");
        if (best < saved("target", 1)) return this->alert("You have not reached the goal yet.");
        save("target", best + 1);
        this->clearLevel();
    }

    void clearLevel() {
        save("level-id", 0);
        save("best", 0);
        Mod::get()->setSavedValue<std::string>("level-name", "");
        m_demons.clear();
        this->drawWheel();
        this->refresh();
    }

    void onReset(CCObject*) {
        if (m_busy) return;
        // Ref keeps the popup alive while the question is open
        createQuickPopup("Reset", "Start the roulette again from <cy>1%</c>?", "No", "Yes",
            [self = Ref(this)](auto, bool yes) {
                if (!yes) return;
                save("target", 1);
                self->clearLevel();
            });
    }

public:
    static RoulettePopup* create() {
        auto popup = new RoulettePopup;
        if (popup->init()) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }
};

class $modify(RouletteMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        auto menu = this->getChildByID("bottom-menu");
        if (!menu) return true;

        auto sprite = CircleButtonSprite::createWithSpriteFrameName("diffIcon_06_btn_001.png");
        auto btn = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(RouletteMenuLayer::onRoulette));
        btn->setID("roulette-button"_spr);
        menu->addChild(btn);
        menu->updateLayout();
        return true;
    }

    void onRoulette(CCObject*) {
        RoulettePopup::create()->show();
    }
};

// saves the best percentage on the current roulette demon
static void record(PlayLayer* layer, int percent) {
    if (layer->m_isPracticeMode || layer->m_isTestMode) return;
    if (layer->m_level->m_levelID.value() != saved("level-id")) return;
    if (percent > saved("best")) save("best", percent);
}

class $modify(PlayLayer) {
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (object != m_anticheatSpike) record(this, this->getCurrentPercentInt());
        PlayLayer::destroyPlayer(player, object);
    }

    void levelComplete() {
        record(this, 100);
        PlayLayer::levelComplete();
    }
};
