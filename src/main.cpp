#include <Geode/Geode.hpp>
#include <Geode/modify/GJGarageLayer.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/NineSlice.hpp>
#include <matjson/std.hpp>

using namespace geode::prelude;

// One saved loadout: a name plus every icon/colour choice
struct IconSet {
    std::string name;
    std::vector<int> v;
};

// Tells Geode how to write an IconSet to the save file and read it back
template <>
struct matjson::Serialize<IconSet> {
    static geode::Result<IconSet> fromJson(matjson::Value const& json) {
        GEODE_UNWRAP_INTO(std::string name, json["name"].asString());
        GEODE_UNWRAP_INTO(auto values, json["values"].as<std::vector<int>>());
        return geode::Ok(IconSet { name, values });
    }
    static matjson::Value toJson(IconSet const& set) {
        return matjson::makeObject({ { "name", set.name }, { "values", set.v } });
    }
};

static std::vector<IconSet> loadSets() {
    return Mod::get()->getSavedValue<std::vector<IconSet>>("sets");
}

static void storeSets(std::vector<IconSet> const& sets) {
    Mod::get()->setSavedValue("sets", sets);
}

// Read what is equipped right now. The order here must match applyValues.
static std::vector<int> captureValues() {
    auto gm = GameManager::get();
    return {
        gm->getPlayerFrame(), gm->getPlayerShip(), gm->getPlayerBall(),
        gm->getPlayerBird(), gm->getPlayerDart(), gm->getPlayerRobot(),
        gm->getPlayerSpider(), gm->getPlayerSwing(), gm->getPlayerJetpack(),
        gm->getPlayerStreak(), gm->getPlayerShipFire(), gm->getPlayerDeathEffect(),
        gm->getPlayerColor(), gm->getPlayerColor2(), gm->getPlayerGlowColor(),
        gm->getPlayerGlow() ? 1 : 0
    };
}

static void applyValues(std::vector<int> const& v) {
    auto gm = GameManager::get();
    gm->setPlayerFrame(v[0]);
    gm->setPlayerShip(v[1]);
    gm->setPlayerBall(v[2]);
    gm->setPlayerBird(v[3]);
    gm->setPlayerDart(v[4]);
    gm->setPlayerRobot(v[5]);
    gm->setPlayerSpider(v[6]);
    gm->setPlayerSwing(v[7]);
    gm->setPlayerJetpack(v[8]);
    gm->setPlayerStreak(v[9]);
    gm->setPlayerShipStreak(v[10]); // this is the ship fire
    gm->setPlayerDeathEffect(v[11]);
    gm->setPlayerColor(v[12]);
    gm->setPlayerColor2(v[13]);
    gm->setPlayerColor3(v[14]);     // this is the glow colour
    gm->setPlayerGlow(v[15] != 0);
}

// Redraw the garage so it shows the new icons
static void refreshGarage(GJGarageLayer* garage) {
    auto gm = GameManager::get();
    auto type = gm->m_playerIconType;
    int frame = gm->getPlayerFrame();

    switch (type) {
        case IconType::Ship: frame = gm->getPlayerShip(); break;
        case IconType::Ball: frame = gm->getPlayerBall(); break;
        case IconType::Ufo: frame = gm->getPlayerBird(); break;
        case IconType::Wave: frame = gm->getPlayerDart(); break;
        case IconType::Robot: frame = gm->getPlayerRobot(); break;
        case IconType::Spider: frame = gm->getPlayerSpider(); break;
        case IconType::Swing: frame = gm->getPlayerSwing(); break;
        case IconType::Jetpack: frame = gm->getPlayerJetpack(); break;
        default: break;
    }

    garage->m_playerObject->updatePlayerFrame(frame, type);
    garage->updatePlayerColors();
    garage->selectTab(garage->m_iconType);
}

// ---------- Preview settings ----------

struct Gamemode {
    char const* name;
    IconType type;
    int slot;    // where this icon sits in IconSet::v
    float scale; // preview size, since some icons are bigger than others
    char const* key; // setting name in mod.json
};

static Gamemode const GAMEMODES[] = {
    { "Cube",    IconType::Cube,    0, .65f, "show-cube" },
    { "Ship",    IconType::Ship,    1, .55f, "show-ship" },
    { "Ball",    IconType::Ball,    2, .65f, "show-ball" },
    { "UFO",     IconType::Ufo,     3, .55f, "show-ufo" },
    { "Wave",    IconType::Wave,    4, .65f, "show-wave" },
    { "Robot",   IconType::Robot,   5, .6f, "show-robot" },
    { "Spider",  IconType::Spider,  6, .6f, "show-spider" },
    { "Swing",   IconType::Swing,   7, .55f, "show-swing" },
    { "Jetpack", IconType::Jetpack, 8, .55f, "show-jetpack" },
};

// These read the same settings that Geode shows on the mod's page
static bool showPreview() {
    return Mod::get()->getSettingValue<bool>("show-preview");
}
static bool compactPreview() {
    return Mod::get()->getSettingValue<bool>("compact-preview");
}
// One bit per gamemode, in the same order as GAMEMODES
static int previewModes() {
    int modes = 0;
    int bit = 1;
    for (auto const& mode : GAMEMODES) {
        if (Mod::get()->getSettingValue<bool>(mode.key)) modes |= bit;
        bit <<= 1;
    }
    return modes;
}

// Draw one icon of a set, in that set's colours
static SimplePlayer* makeIcon(std::vector<int> const& v, Gamemode const& mode) {
    auto gm = GameManager::get();
    auto icon = SimplePlayer::create(1);
    icon->updatePlayerFrame(v[mode.slot], mode.type);
    icon->setColor(gm->colorForIdx(v[12]));
    icon->setSecondColor(gm->colorForIdx(v[13]));
    if (v[15]) icon->setGlowOutline(gm->colorForIdx(v[14]));
    icon->setScale(mode.scale);
    return icon;
}

static CCLabelBMFont* makeText(char const* text, float scale, CCPoint pos, char const* font = "bigFont.fnt") {
    auto label = CCLabelBMFont::create(text, font);
    label->setScale(scale);
    label->setPosition(pos);
    return label;
}

class PreviewSettingsPopup : public geode::Popup {
protected:
    CCNode* m_modes = nullptr;
    CCLabelBMFont* m_hint = nullptr;

    bool init() {
        if (!Popup::init(320.f, 270.f)) return false;
        this->setTitle("Settings");

        m_mainLayer->addChild(makeText("Preview", .55f, { 160.f, 227.f }, "goldFont.fnt"));

        this->addOption("Show preview", "show-preview", showPreview(), 200.f);
        this->addOption("Compact preview", "compact-preview", compactPreview(), 172.f);

        m_hint = makeText("Turn off Compact preview\nto pick gamemodes", .75f, { 160.f, 85.f }, "chatFont.fnt");
        m_hint->setAlignment(kCCTextAlignmentCenter);
        m_hint->setOpacity(160);
        m_mainLayer->addChild(m_hint);

        this->addModeGrid();
        this->updateVisibility();
        return true;
    }

    // A checkbox with a label next to it
    void addOption(char const* text, char const* key, bool value, float y) {
        auto toggle = CCMenuItemExt::createTogglerWithStandardSprites(.65f, [this, key](auto toggler) {
            // isToggled() still holds the old state while this runs
            Mod::get()->setSettingValue<bool>(key, !toggler->isToggled());
            this->updateVisibility();
        });
        toggle->toggle(value);
        toggle->setPosition({ 70.f, y });
        m_buttonMenu->addChild(toggle);

        auto label = makeText(text, .45f, { 90.f, y });
        label->setAnchorPoint({ 0.f, .5f });
        m_mainLayer->addChild(label);
    }

    // Green when the gamemode is shown, grey when it is hidden
    CCNode* makeModeSprite(Gamemode const& mode, bool on) {
        auto bg = NineSlice::create(on ? "GJ_button_01.png" : "GJ_button_04.png");
        bg->setContentSize({ 34.f, 34.f });

        auto values = captureValues(); // preview with what is equipped now
        auto icon = makeIcon(values, mode);
        icon->setPosition({ 17.f, 17.f });
        bg->addChild(icon);
        return bg;
    }

    void addModeGrid() {
        m_modes = CCNode::create();
        m_mainLayer->addChild(m_modes);

        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });
        m_modes->addChild(menu);

        m_modes->addChild(makeText("Gamemodes shown", .4f, { 160.f, 145.f }));

        int i = 0;
        for (auto const& mode : GAMEMODES) {
            // Five on the top row, four centred underneath
            float x = i < 5 ? 160.f + (i - 2) * 55.f : 160.f + (i - 6.5f) * 55.f;
            float y = i < 5 ? 113.f : 55.f;

            auto toggle = CCMenuItemExt::createToggler(
                this->makeModeSprite(mode, true),
                this->makeModeSprite(mode, false),
                [key = mode.key](auto toggler) {
                    Mod::get()->setSettingValue<bool>(key, !toggler->isToggled());
                }
            );
            toggle->toggle(Mod::get()->getSettingValue<bool>(mode.key));
            toggle->setPosition({ x, y });
            menu->addChild(toggle);

            m_modes->addChild(makeText(mode.name, .3f, { x, y - 25.f }));
            i++;
        }
    }

    void updateVisibility() {
        bool canPick = showPreview() && !compactPreview();
        m_modes->setVisible(canPick);
        m_hint->setVisible(!canPick);
        m_hint->setString(showPreview()
            ? "Turn off Compact preview\nto pick gamemodes"
            : "Previews are hidden");
    }

public:
    static PreviewSettingsPopup* create() {
        auto popup = new PreviewSettingsPopup();
        if (popup->init()) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }
};

// ---------- Main window ----------

class IconSetsPopup : public geode::Popup {
protected:
    GJGarageLayer* m_garage = nullptr;
    TextInput* m_input = nullptr;
    ScrollLayer* m_list = nullptr;

    bool init(GJGarageLayer* garage) {
        if (!Popup::init(360.f, 260.f)) return false;
        m_garage = garage;
        this->setTitle("Icon Sets");

        m_input = TextInput::create(220.f, "Set name");
        m_input->setMaxCharCount(20);
        m_input->setPosition({ 140.f, 205.f });
        m_mainLayer->addChild(m_input);

        auto saveSpr = ButtonSprite::create("Save");
        saveSpr->setScale(.7f);
        auto saveBtn = CCMenuItemExt::createSpriteExtra(saveSpr, [this](auto) {
            this->saveCurrent();
        });
        saveBtn->setPosition({ 305.f, 205.f });
        m_buttonMenu->addChild(saveBtn);

        m_list = ScrollLayer::create(CCSize { 320.f, 160.f });
        // Place the list by its centre, otherwise it ends up shifted down and left
        m_list->ignoreAnchorPointForPosition(false);
        m_list->setAnchorPoint({ .5f, .5f });
        m_list->setPosition({ 180.f, 100.f });
        m_list->m_contentLayer->setLayout(ScrollLayer::createDefaultListLayout());
        m_mainLayer->addChild(m_list);

        this->rebuildList();
        return true;
    }

    void saveCurrent() {
        std::string name = m_input->getString();
        if (name.empty()) {
            FLAlertLayer::create("Icon Sets", "Type a name first.", "OK")->show();
            return;
        }

        for (auto const& set : loadSets()) {
            if (set.name != name) continue;

            createQuickPopup(
                "Overwrite set",
                fmt::format("\"{}\" already exists. Do you want to overwrite it?", name),
                "No", "Yes", // first is the left button, second is the right
                [self = Ref(this), name](auto, bool yes) {
                    if (yes) self->writeSet(name);
                }
            );
            return;
        }

        this->writeSet(name);
    }

    // Save the equipped icons under this name, replacing any set that has it
    void writeSet(std::string const& name) {
        auto sets = loadSets();
        bool replaced = false;
        for (auto& set : sets) {
            if (set.name == name) {
                set.v = captureValues();
                replaced = true;
            }
        }
        if (!replaced) sets.push_back({ name, captureValues() });

        storeSets(sets);
        this->rebuildList();
    }

    void rebuildList() {
        auto content = m_list->m_contentLayer;
        content->removeAllChildren();

        bool preview = showPreview();
        bool compact = compactPreview();
        int modes = previewModes();
        bool full = preview && !compact && modes != 0;

        for (auto const& set : loadSets()) {
            if (set.v.size() != 16) continue; // skip damaged entries

            float height = full ? 56.f : 36.f;
            float middle = height / 2.f;

            auto row = CCNode::create();
            row->setContentSize({ 320.f, height });

            // Soft dark card behind each set (drawn double size, then halved)
            auto card = NineSlice::create("square02b_001.png");
            card->setContentSize({ 636.f, height * 2.f });
            card->setScale(.5f);
            card->setColor({ 0, 0, 0 });
            card->setOpacity(50);
            card->setPosition({ 160.f, middle });
            row->addChild(card);

            float nameX = 12.f;
            if (preview && compact) {
                auto icon = makeIcon(set.v, GAMEMODES[0]);
                icon->setScale(.8f);
                icon->setPosition({ 22.f, middle });
                row->addChild(icon);
                nameX = 44.f;
            }

            if (full) {
                float x = 18.f;
                int bit = 1;
                for (auto const& mode : GAMEMODES) {
                    if (modes & bit) {
                        auto icon = makeIcon(set.v, mode);
                        icon->setPosition({ x, 18.f });
                        row->addChild(icon);
                        x += 25.f;
                    }
                    bit <<= 1;
                }
            }

            auto label = CCLabelBMFont::create(set.name.c_str(), "bigFont.fnt");
            label->setAnchorPoint({ 0.f, .5f });
            label->limitLabelWidth(180.f, .5f, .1f);
            label->setPosition({ nameX, full ? 43.f : middle });
            row->addChild(label);

            auto menu = CCMenu::create();
            menu->setPosition({ 0.f, 0.f });
            row->addChild(menu);

            auto useSpr = ButtonSprite::create("Use");
            useSpr->setScale(.6f);
            auto useBtn = CCMenuItemExt::createSpriteExtra(useSpr, [this, v = set.v](auto) {
                applyValues(v);
                refreshGarage(m_garage);
                this->onClose(nullptr);
            });
            useBtn->setPosition({ 261.f, middle });
            menu->addChild(useBtn);

            auto delSpr = CCSprite::createWithSpriteFrameName("GJ_trashBtn_001.png");
            delSpr->setScale(.6f);
            auto delBtn = CCMenuItemExt::createSpriteExtra(delSpr, [this, name = set.name](auto) {
                createQuickPopup("Delete set", "Delete this icon set?", "Cancel", "Delete",
                    [self = Ref(this), name](auto, bool yes) {
                        if (!yes) return;
                        auto sets = loadSets();
                        std::erase_if(sets, [&](IconSet const& s) { return s.name == name; });
                        storeSets(sets);
                        self->rebuildList();
                    }
                );
            });
            delBtn->setPosition({ 299.f, middle });
            menu->addChild(delBtn);

            content->addChild(row);
        }

        content->updateLayout();
        m_list->scrollToTop();
    }

public:
    static IconSetsPopup* create(GJGarageLayer* garage) {
        auto popup = new IconSetsPopup();
        if (popup->init(garage)) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }
};

// Add a "Sets" button to the icon kit screen
class $modify(IconSetsGarage, GJGarageLayer) {
    bool init() {
        if (!GJGarageLayer::init()) return false;

        auto menu = this->getChildByID("shards-menu");
        if (!menu) return true;

        auto spr = ButtonSprite::create("Sets");
        spr->setScale(.6f);
        auto button = CCMenuItemExt::createSpriteExtra(spr, [this](auto) {
            IconSetsPopup::create(this)->show();
        });
        button->setID("icon-sets-button"_spr);
        menu->addChild(button);

        auto gearSpr = CCSprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
        gearSpr->setScale(.45f);
        auto gearBtn = CCMenuItemExt::createSpriteExtra(gearSpr, [](auto) {
            PreviewSettingsPopup::create()->show();
        });
        gearBtn->setID("settings-button"_spr);
        menu->addChild(gearBtn);

        menu->updateLayout();

        return true;
    }
};