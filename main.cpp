#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <cmath>
#include <vector>
#include <algorithm>
#include <random>
using namespace geode::prelude;

struct Tier {
    char const* name; char const* icon;
    int speed, spikes; float minGap, open; int beats;
};
static const Tier TIERS[10] = {
    {"Easy", "difficulty_01_btn_001.png", 1,1,.9f,2.8f,16},
    {"Normal", "difficulty_02_btn_001.png", 1,2,.8f,2.6f,16},
    {"Hard", "difficulty_03_btn_001.png", 2,2,.65f,2.4f,12},
    {"Harder", "difficulty_04_btn_001.png", 2,2,.55f,2.2f,12},
    {"Insane", "difficulty_05_btn_001.png", 2,3,.5f,2.0f,12},
    {"Easy Demon", "difficulty_07_btn2_001.png", 2,3,.4f,1.8f,10},
    {"Medium Demon", "difficulty_08_btn2_001.png", 3,3,.36f,1.7f,10},
    {"Hard Demon", "difficulty_06_btn2_001.png", 3,3,.32f,1.6f,8},
    {"Insane Demon", "difficulty_09_btn2_001.png", 3,3,.28f,1.5f,8},
    {"Extreme Demon", "difficulty_10_btn2_001.png", 3,3,.25f,1.4f,8},
};

struct Song { float beat = 0, first = 0, length = 0, hop = 0; std::vector<float> env; };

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
    while (env.size() * hopT < 150.f) {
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
    // perhalus BPM supaya tidak bergeser di akhir lagu
    float coarse = 60.f / song.beat;
    for (float bpm = coarse - .1f; bpm <= coarse + .1f; bpm += .01f) {
        float beat = 60.f / bpm, sum = 0; int n = 0;
        for (float t = song.first; static_cast<size_t>(t / hopT) < env.size(); t += beat) {
            sum += env[static_cast<size_t>(t / hopT)]; n++;
        }
        if (sum / n >= best) { best = sum / n; song.beat = beat; }
    }
    song.length = env.size() * hopT;
    song.hop = hopT;
    song.env = std::move(env);
    return song;
}

// Waktu pukulan nada asli di lagu, dicari di sekitar grid setengah ketukan
static std::vector<float> findHits(Song const& song, float from, float to, float gap) {
    auto const& e = song.env;
    float mean = 0; int count = 0;
    for (size_t i = from / song.hop; i < to / song.hop && i < e.size(); i++) { mean += e[i]; count++; }
    mean /= std::max(count, 1);
    std::vector<float> hits;
    float half = song.beat / 2, last = from - gap;
    int k = std::ceil((from - song.first) / half);
    for (; song.first + k * half < to; k++) {
        float g = song.first + k * half;
        int lo = std::max(0, int((g - .06f) / song.hop));
        int hi = std::min<int>(e.size() - 1, (g + .06f) / song.hop);
        if (lo > hi) continue;
        int p = std::max_element(e.begin() + lo, e.begin() + hi + 1) - e.begin();
        bool onBeat = k % 2 == 0, strong = e[p] > mean * 1.5f;
        float t = strong ? p * song.hop : g;
        if ((onBeat || strong) && t - last >= gap) { hits.push_back(t); last = t; }
    }
    return hits;
}

static float energy(Song const& song, float from, float to) {
    float sum = 0; int n = 0;
    for (size_t i = from / song.hop; i < to / song.hop && i < song.env.size(); i++) { sum += song.env[i]; n++; }
    return sum / std::max(n, 1);
}

static std::string generate(Tier const& t, Song const& song, float offset) {
    std::mt19937 rng(std::random_device{}());
    auto rnd = [&](int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); };
    std::string out;
    auto put = [&](int id, float x, float y, bool flip = false) {
        out += fmt::format("1,{},2,{:.1f},3,{:.1f}{};", id, x, y * 30 + 15, flip ? ",5,1" : "");
    };
    float const speeds[] = {311.58f, 387.42f, 468.f, 576.f};
    int const speedId[] = {201, 202, 203, 1334};
    float const average = energy(song, offset, song.length);

    float time = song.first;
    while (time < offset + 1.f) time += song.beat;
    float x = speeds[t.speed - 1] * (time - offset);
    put(speedId[t.speed - 1], 15, 1);

    std::vector<int> modes = {13, 47, 111, 660, 1331, 1933};
    std::shuffle(modes.begin(), modes.end(), rng);
    modes.insert(modes.begin(), 12);

    for (int sec = 0; time + song.beat * (t.beats + 2) < song.length; sec++) {
        if (sec > 0 && sec % 7 == 0) std::shuffle(modes.begin(), modes.end(), rng);
        int mode = modes[sec % 7];
        float t1 = time + song.beat * (t.beats + 2);
        bool drop = energy(song, time, t1) > average * 1.1f;
        int sp = std::min(4, t.speed + (drop ? 1 : 0));
        float v = speeds[sp - 1];
        bool mini = mode == 660 && drop && t.open < 2.f;
        for (int y = 1; y <= 7; y += 3) {
            put(mode, x, y);
            put(10, x + 30, y);
            put(mini ? 101 : 99, x + 60, y);
            put(speedId[sp - 1], x + 15, y);
        }
        float gap = mode == 12 ? std::max(t.minGap, .46f)
                  : (mode == 47 || mode == 1331) ? std::max(t.minGap, .34f) : t.minGap;
        auto hits = findHits(song, time + std::max(song.beat * 1.5f, .6f), t1 - .2f, gap);
        auto X = [&](float s) { return x + v * (s - time); };
        float const stop = X(t1);

        if (!hits.empty() && mode == 12) {
            for (float h : hits) {
                float mid = X(h) + v * .21f;
                int n = rnd(std::max(1, t.spikes - 1), t.spikes);
                for (int s = 0; s < n; s++) put(8, mid + (s - (n - 1) / 2.f) * 30, 0);
            }
        } else if (!hits.empty() && (mode == 47 || mode == 1331)) {
            for (float cx = x + 90; cx < stop; cx += 30) put(1, cx, 7);
            bool top = false;
            float late = 30 + t.open * 25;
            for (size_t i = 0; i < hits.size(); i++) {
                float from = X(hits[i]) + late;
                float to = i + 1 < hits.size() ? X(hits[i + 1]) - 30 : stop - 60;
                for (float s = from; s <= std::max(from, to); s += 30) {
                    put(8, s, top ? 6 : 0, top);
                    if (t.open > 2.3f) break; // level mudah: satu spike saja
                }
                top = !top;
            }
        } else if (!hits.empty() && mode == 660) { // wave: belok tepat di nada
            float open = std::max(.9f, t.open * .65f), slope = mini ? 2.f : 1.f;
            float h = .5f, dir = 1;
            size_t next = 0;
            for (float cx = X(hits[0]); cx < stop; cx += 30) {
                float lo = h, hi = h;
                for (int q = 0; q < 6; q++) {
                    float px = cx - 15 + q * 5;
                    if (next < hits.size() && px >= X(hits[next])) { dir = next % 2 ? -1 : 1; next++; }
                    h += dir * slope * 5 / 30.f;
                    if (h > 7.5f) dir = -1;
                    if (h < .5f) dir = 1;
                    lo = std::min(lo, h); hi = std::max(hi, h);
                }
                int floorY = std::floor(lo - open) - 1;
                if (floorY >= 0) put(1, cx, floorY);
                put(1, cx, std::ceil(hi + open));
            }
        } else if (!hits.empty()) { // ship / ufo / swing
            float open = t.open + (mode == 13 ? 0.f : .5f);
            int c = 3;
            float prev = time;
            auto gate = [&](float gx, int center) {
                for (int y = 0; y < 10; y++)
                    if (std::abs(y - center) >= open) put(1, gx, y);
            };
            for (float h : hits) {
                int reach = std::clamp(int((h - prev) * 5), 1, 2);
                int old = c;
                c = std::clamp(c + (rnd(0, 1) ? reach : -reach), 2, 6);
                if (t.open < 2.f && h - prev > .4f) { // demon: rintangan tambahan di tengah
                    float mx = (X(prev) + X(h)) / 2;
                    int m = (old + c) / 2;
                    put(1, mx, m + 3);
                    if (m >= 3) put(1, mx, m - 3);
                }
                gate(X(h), c);
                prev = h;
            }
        }
        x = stop;
        time = t1;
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
