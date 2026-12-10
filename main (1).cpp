#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <cmath>
#include <vector>
#include <algorithm>
#include <random>
using namespace geode::prelude;

struct Tier {
    char const* name; char const* icon;
    int speed, spikes; float minGap, open;
};
static const Tier TIERS[10] = {
    {"Easy", "difficulty_01_btn_001.png", 1, 1, .9f, 2.8f},
    {"Normal", "difficulty_02_btn_001.png", 1, 2, .8f, 2.6f},
    {"Hard", "difficulty_03_btn_001.png", 1, 2, .7f, 2.4f},
    {"Harder", "difficulty_04_btn_001.png", 2, 2, .65f, 2.3f},
    {"Insane", "difficulty_05_btn_001.png", 2, 2, .6f, 2.2f},
    {"Easy Demon", "difficulty_07_btn2_001.png", 2, 3, .55f, 2.0f},
    {"Medium Demon", "difficulty_08_btn2_001.png", 2, 3, .5f, 1.9f},
    {"Hard Demon", "difficulty_06_btn2_001.png", 3, 3, .45f, 1.8f},
    {"Insane Demon", "difficulty_09_btn2_001.png", 3, 3, .42f, 1.7f},
    {"Extreme Demon", "difficulty_10_btn2_001.png", 3, 3, .4f, 1.6f},
};

struct Song { float beat = 0, first = 0, length = 0; };

// Baca audio lalu cari BPM dan posisi ketukan
static Song analyze(std::string path) {
    Song song;
    if (path.rfind("assets/", 0) == 0) path = "file:///android_asset/" + path.substr(7);
    auto sys = FMODAudioEngine::sharedEngine()->m_system;
    FMOD::Sound* snd = nullptr;
    if (sys->createSound(path.c_str(), FMOD_OPENONLY | FMOD_ACCURATETIME, nullptr, &snd) != FMOD_OK) return song;
    FMOD_SOUND_FORMAT fmt; int ch = 0, bits = 0; float freq = 0;
    snd->getFormat(nullptr, &fmt, &ch, &bits);
    snd->getDefaults(&freq, nullptr);
    bool isFloat = fmt == FMOD_SOUND_FORMAT_PCMFLOAT;
    if (ch < 1 || freq <= 0 || (!isFloat && fmt != FMOD_SOUND_FORMAT_PCM16)) { snd->release(); return song; }
    int const hop = 1024;
    float hopT = hop / freq, prev = 0;
    std::vector<char> buf(hop * ch * (bits / 8));
    std::vector<float> env;
    while (env.size() * hopT < 100.f) {
        unsigned int got = 0;
        snd->readData(buf.data(), buf.size(), &got);
        if (got < buf.size()) break;
        float e = 0;
        for (int i = 0; i < hop * ch; i++) {
            float v = isFloat ? reinterpret_cast<float*>(buf.data())[i]
                              : reinterpret_cast<int16_t*>(buf.data())[i] / 32768.f;
            e += v * v;
        }
        e = std::log1p(e);
        env.push_back(std::max(0.f, e - prev));
        prev = e;
    }
    snd->release();
    if (env.size() < 300) return song;
    float best = -1;
    for (float bpm = 90; bpm <= 180; bpm += .1f) {
        float beat = 60.f / bpm;
        for (float ph = 0; ph < beat; ph += hopT) {
            float sum = 0; int n = 0;
            for (float t = ph; ; t += beat) {
                size_t i = static_cast<size_t>(t / hopT);
                if (i >= env.size()) break;
                sum += env[i]; n++;
            }
            if (sum / n > best) { best = sum / n; song.beat = beat; song.first = ph; }
        }
    }
    song.length = env.size() * hopT;
    return song;
}

static std::string generate(Tier const& t, Song const& song, float offset) {
    std::mt19937 rng(std::random_device{}());
    auto rnd = [&](int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); };
    std::string out;
    auto put = [&](int id, float x, float y, bool flip = false) {
        out += fmt::format("1,{},2,{:.1f},3,{:.1f}{};", id, x, y * 30 + 15, flip ? ",5,1" : "");
    };
    float step = song.beat;
    while (step < t.minGap) step += song.beat;

    float const speeds[] = {311.58f, 387.42f, 468.f};
    int const speedId[] = {201, 202, 203};
    float v = speeds[t.speed - 1];
    put(speedId[t.speed - 1], 15, 1);

    // ketukan pertama setelah posisi awal, mengikuti offset lagu
    float time = song.first - offset;
    while (time < 1.f) time += step;
    float x = v * time;
    float const end = song.length - offset;

    // cube, ship, ball, ufo, wave, spider, swing
    std::vector<int> modes = {13, 47, 111, 660, 1331, 1933};
    std::shuffle(modes.begin(), modes.end(), rng);
    modes.insert(modes.begin(), 12);
    int const beats = 12;

    for (int sec = 0; time + step * (beats + 3) < end; sec++) {
        if (sec > 0 && sec % 7 == 0) std::shuffle(modes.begin(), modes.end(), rng);
        int mode = modes[sec % 7];
        // portal ditumpuk supaya pasti kena
        for (int y = 1; y <= 7; y += 3) { put(mode, x, y); put(10, x + 30, y); }
        float d = v * step;      // jarak antar ketukan
        float start = x + d * 2; // 2 ketukan untuk bersiap
        float stop = start + d * beats;

        if (mode == 12) { // cube: lompat tepat di ketukan
            for (int b = 0; b < beats; b++) {
                float bx = start + d * b, mid = bx + v * .21f;
                int kind = rnd(0, 3);
                if (kind == 0 && b % 4 != 0) continue; // jeda ritme
                if (kind == 1) { put(35, bx, -.37f); put(8, bx + 75, 0); put(8, bx + 105, 0); b++; continue; }
                int n = rnd(1, t.spikes);
                for (int s = 0; s < n; s++) put(8, mid + (s - (n - 1) / 2.f) * 30, 0);
            }
        } else if (mode == 47 || mode == 1331) { // ball / spider: ganti sisi di ketukan
            for (float cx = x + 60; cx < stop; cx += 30) put(1, cx, 7);
            bool top = false;
            for (int b = 0; b < beats; b++) {
                float bx = start + d * b;
                int n = rnd(1, t.spikes);
                for (int s = 0; s < n; s++) put(8, bx + 75 + s * 30, top ? 6 : 0, top);
                top = !top;
            }
        } else if (mode == 660) { // wave: belok tiap ketukan, sudut 45 derajat
            float half = d / 30.f;
            while (half > 5.f) half /= 2;
            float seg = half * 30;
            for (float cx = start; cx < stop; cx += 30) {
                float p = std::fmod(cx - start, seg * 2);
                float c = (p < seg ? p : seg * 2 - p) / 30.f;
                if (c >= t.open) put(1, cx, std::floor(c - t.open));
                put(1, cx, std::ceil(c + t.open));
            }
        } else { // ship / ufo / swing: celah berada di tiap ketukan
            int c = 3;
            float open = t.open + (mode == 13 ? 0.f : .6f);
            for (int b = 0; b < beats; b++) {
                float bx = start + d * b;
                c = std::clamp(c + rnd(-2, 2), 2, 6);
                for (int y = 0; y < 10; y++)
                    if (std::abs(y - c) >= open) put(1, bx, y);
            }
        }
        x = stop + d;
        time += step * (beats + 3);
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
        auto hint = CCLabelBMFont::create("Pilih lagu dulu, level harus kosong", "goldFont.fnt");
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
        auto level = m_editor->m_level;
        std::string path = level->m_songID > 0
            ? std::string(MusicDownloadManager::sharedState()->pathForSong(level->m_songID))
            : std::string(CCFileUtils::sharedFileUtils()->fullPathForFilename(
                  LevelTools::getAudioFileName(level->m_audioTrack).c_str(), false));
        auto song = analyze(path);
        if (song.beat <= 0) {
            FLAlertLayer::create("Auto Layout", "Lagu gagal dibaca. <cy>Download</c> dulu lagu Newgrounds-nya.", "OK")->show();
            return;
        }
        auto data = generate(TIERS[sender->getTag()], song, m_editor->m_levelSettings->m_songOffset);
        m_editor->createObjectsFromString(data, false, false);
        this->onClose(nullptr);
        Notification::create(fmt::format("Layout jadi! BPM terdeteksi: {:.0f}", 60.f / song.beat), NotificationIcon::Success)->show();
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
