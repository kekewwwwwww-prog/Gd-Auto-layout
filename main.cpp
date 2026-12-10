#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <algorithm>
#include <random>
using namespace geode::prelude;

struct Tier {
    char const* name; char const* icon;
    int speed, rest, spikes, gap, parts;
};
static const Tier TIERS[10] = {
    {"Easy", "difficulty_01_btn_001.png", 201, 10, 1, 7, 12},
    {"Normal", "difficulty_02_btn_001.png", 201, 9, 2, 7, 14},
    {"Hard", "difficulty_03_btn_001.png", 201, 8, 2, 6, 16},
    {"Harder", "difficulty_04_btn_001.png", 202, 8, 2, 6, 18},
    {"Insane", "difficulty_05_btn_001.png", 202, 7, 3, 5, 20},
    {"Easy Demon", "difficulty_07_btn2_001.png", 202, 6, 3, 5, 22},
    {"Medium Demon", "difficulty_08_btn2_001.png", 202, 6, 3, 5, 26},
    {"Hard Demon", "difficulty_06_btn2_001.png", 203, 6, 3, 4, 28},
    {"Insane Demon", "difficulty_09_btn2_001.png", 203, 5, 3, 4, 32},
    {"Extreme Demon", "difficulty_10_btn2_001.png", 203, 4, 3, 4, 36},
};

// Satuan: kotak (1 kotak = 30 unit)
static std::string generate(Tier const& t) {
    std::mt19937 rng(std::random_device{}());
    auto rnd = [&](int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); };
    std::string out;
    auto put = [&](int id, int x, float y) {
        out += fmt::format("1,{},2,{},3,{};", id, x * 30 + 15, y * 30 + 15);
    };
    put(t.speed, 6, 1);
    int x = 14, last = -1;
    for (int i = 0; i < t.parts; i++) {
        if (i % 7 == 5) { // bagian ship
            put(13, x, 1);
            int f = 0, len = 36;
            for (int c = 4; c < len; c++) {
                if (c > 8 && c % 4 == 0) f = std::clamp(f + rnd(-1, 1), 0, 10 - t.gap - 1);
                for (int y = 0; y < f; y++) put(1, x + c, y);
                for (int y = f + t.gap; y < 10; y++) put(1, x + c, y);
            }
            for (int y = f + 1; y < f + t.gap; y += 2) put(12, x + len, y);
            x += len + 12;
            continue;
        }
        int kind = rnd(0, 2);
        if (kind == last) kind = (kind + 1) % 3;
        last = kind;
        if (kind == 0) { // spike
            int n = rnd(1, t.spikes);
            for (int s = 0; s < n; s++) put(8, x + s, 0);
            x += n;
        } else if (kind == 1) { // tangga
            int steps = rnd(2, 3);
            for (int s = 0; s < steps; s++) {
                for (int c = 0; c < 3; c++)
                    for (int y = 0; y <= s; y++) put(1, x + c, y);
                x += 3;
                if (s + 1 < steps) {
                    put(8, x, 0); put(8, x + 1, 0);
                    x += 2;
                }
            }
        } else { // jump pad
            put(35, x, -0.37f);
            for (int s = 2; s <= 4; s++) put(8, x + s, 0);
            x += 6;
        }
        x += t.rest;
    }
    return out;
}

class LayoutPopup : public Popup {
protected:
    LevelEditorLayer* m_editor = nullptr;

    bool init(LevelEditorLayer* editor) {
        if (!Popup::init(420.f, 240.f)) return false;
        m_editor = editor;
        this->setTitle("Auto Layout");
        for (int i = 0; i < 10; i++) {
            auto tile = CCNode::create();
            tile->setContentSize({72.f, 76.f});
            auto bg = CCScale9Sprite::create("square02b_001.png");
            bg->setContentSize({72.f, 76.f});
            bg->setColor({0, 0, 0});
            bg->setOpacity(90);
            bg->setPosition({36.f, 38.f});
            tile->addChild(bg);
            auto face = CCSprite::createWithSpriteFrameName(TIERS[i].icon);
            face->setPosition({36.f, 47.f});
            tile->addChild(face);
            auto label = CCLabelBMFont::create(TIERS[i].name, "bigFont.fnt");
            label->limitLabelWidth(66.f, 0.4f, 0.1f);
            label->setPosition({36.f, 12.f});
            tile->addChild(label);
            auto btn = CCMenuItemSpriteExtra::create(tile, this, menu_selector(LayoutPopup::onPick));
            btn->setTag(i);
            btn->setPosition({54.f + (i % 5) * 78.f, i < 5 ? 156.f : 72.f});
            m_buttonMenu->addChild(btn);
        }
        auto hint = CCLabelBMFont::create("Pilih difficulty (level harus kosong)", "goldFont.fnt");
        hint->setScale(0.45f);
        hint->setPosition({210.f, 18.f});
        m_mainLayer->addChild(hint);
        return true;
    }

    void onPick(CCObject* sender) {
        if (m_editor->m_objects->count() > 0) {
            FLAlertLayer::create("Auto Layout", "Pakai level <cy>kosong</c> dulu.", "OK")->show();
            return;
        }
        auto data = generate(TIERS[sender->getTag()]);
        m_editor->createObjectsFromString(data, false, false);
        this->onClose(nullptr);
        Notification::create("Layout jadi! Coba playtest.", NotificationIcon::Success)->show();
    }

public:
    static LayoutPopup* create(LevelEditorLayer* editor) {
        auto ret = new LayoutPopup();
        if (ret->init(editor)) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }
};

class $modify(AutoLayoutUI, EditorUI) {
    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;
        auto menu = CCMenu::create();
        auto btn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("AUTO"), this, menu_selector(AutoLayoutUI::onAuto));
        btn->setScale(0.6f);
        btn->m_baseScale = 0.6f;
        menu->addChild(btn);
        menu->setPosition({35.f, CCDirector::get()->getWinSize().height / 2 + 35.f});
        this->addChild(menu, 100);
        return true;
    }
    void onAuto(CCObject*) {
        LayoutPopup::create(m_editorLayer)->show();
    }
};
