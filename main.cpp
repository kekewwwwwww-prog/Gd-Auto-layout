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
    int const hop = 512;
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
    if (env.size() < 600) return song;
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
    std::vector<float> hits;
    int const n = e.size(), near = .4f / song.hop;
    float last = from - gap;
    for (int i = std::max(3, int(from / song.hop)); i < n - 3 && i * song.hop < to; i++) {
        float t = (i + .5f) * song.hop;
        if (t - last > std::max(gap, song.beat) * 1.6f) { // bagian sepi: ikut ketukan
            float g = song.first + std::ceil((last + gap - song.first) / song.beat) * song.beat;
            if (g <= t && g >= from) { hits.push_back(g); last = g; }
        }
        if (t - last < gap || e[i] < *std::max_element(e.begin() + i - 3, e.begin() + i + 4)) continue;
        float mean = 0; int c = 0;
        for (int k = std::max(0, i - near); k < std::min(n, i + near); k++, c++) mean += e[k];
        if (e[i] > mean / c * 2.f + .01f) { hits.push_back(t); last = t; }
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
    std::vector<std::pair<float, int>> cells;
    auto cell = [&](float cx, int row) { cells.push_back({cx, row}); };
    float const nudge = Mod::get()->getSettingValue<int64_t>("sync-ms") / 1000.f;
        int const slopeId = Mod::get()->getSettingValue<int64_t>("slope-id");
    float const average = energy(song, offset, song.length);

    float time = song.first;
    while (time < offset + 1.f) time += song.beat;
    float x = speeds[t.speed - 1] * (time - offset);
    put(speedId[t.speed - 1], 0, 1);

    std::vector<int> modes = {13, 47, 111, 660, 1331, 1933};
    std::shuffle(modes.begin(), modes.end(), rng);
    modes.insert(modes.begin(), 12);

    for (int sec = 0; time + song.beat * (t.beats + 2) < song.length; sec++) {
        if (sec > 0 && sec % 7 == 0) std::shuffle(modes.begin(), modes.end(), rng);
        int mode = modes[sec % 7];
        float t1 = time + song.beat * (t.beats + 2);
        bool drop = energy(song, time, t1) > average * 1.1f;
        int sp = t.speed;
        float v = speeds[sp - 1];
                for (int y = 1; y <= 7; y += 3) {
            put(mode, x, y);
            put(10, x + 30, y);
        }
        float gap = mode == 12 ? std::max(t.minGap, .18f)
                  : (mode == 47 || mode == 1331) ? std::max(t.minGap, .34f) : t.minGap;
        if (drop) gap *= mode == 12 ? 1.f : .8f;
        auto hits = findHits(song, time + std::max(song.beat * 1.5f, .6f), t1 - .2f, gap);
        auto X = [&](float s) { return x + v * (s - time + nudge); };
        float const stop = X(t1);

        if (!hits.empty() && mode == 12) { // lompat + rantai orb, tiap klik = satu nada
            float const g = 2770.f, v0 = 595.f;
            float freeAt = 0;
            for (size_t i = 0; i < hits.size(); i++) {
                float h = hits[i];
                if (h < freeAt) continue;
                float at = h, y = 0;
                size_t j = i + 1;
                for (; j < hits.size() && j - i <= size_t(t.spikes + 1); j++) {
                    float dt = hits[j] - at;
                    float ny = y + v0 * dt - g * dt * dt / 2;
                    if (dt > .38f || dt < .12f || ny < 20 || ny > 170) break;
                    int const orbs[] = {36, 141, 36, 1022};
                    put(j - i == 1 ? 36 : orbs[rnd(0, 2)], X(hits[j]), ny / 30);
                    y = ny; at = hits[j];
                }
                float land = at + (v0 + std::sqrt(v0 * v0 + 2 * g * y)) / g;
                if (j > i + 1) {
                    for (float s = X(h) + 55; s < X(land) - 45; s += 30) put(8, s, 0);
                } else {
                    int n = rnd(1, t.spikes);
                    for (int s = 0; s < n; s++) put(8, X(h) + v * .21f + (s - (n - 1) / 2.f) * 30, 0);
                }
                freeAt = land + .04f;
            }
        } else if (!hits.empty() && (mode == 47 || mode == 1331)) {
            for (float cx = x + 90; cx < stop; cx += 30) cell(cx, 7);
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
        } else if (!hits.empty() && mode == 660) { // wave slope: tiap belokan tepat di nada
            float gapV = std::max(.9f, t.open * .65f) * 30;
            std::vector<float> turns;
            for (size_t i = 0; i < hits.size(); i++) {
                float a = X(hits[i]);
                float b = i + 1 < hits.size() ? X(hits[i + 1]) : stop;
                int parts = std::max(1, int(std::ceil((b - a) / 105.f)));
                for (int p = 0; p < parts; p++) turns.push_back(a + (b - a) * p / parts);
            }
            turns.push_back(stop);
            auto slope = [&](float sx, float sy, float w, bool fx, bool fy) {
                if (sy + w / 2 < 0) return;
                out += fmt::format("1,{},2,{:.2f},3,{:.2f},32,{:.3f}{}{};", slopeId, sx, sy,
                    w / 30.f, fx ? ",4,1" : "", fy ? ",5,1" : "");
            };
            float h = 0, dir = 1;
            for (size_t i = 0; i + 1 < turns.size(); i++) {
                float len = turns[i + 1] - turns[i];
                if (h + dir * len > 240 || h + dir * len < 0) dir = -dir;
                for (float done = 0; done < len - 1; done += 30) {
                    float w = std::min(30.f, len - done);
                    float cx = turns[i] + done + w / 2, cy = h + dir * w / 2;
                    slope(cx, cy - gapV, w, dir < 0, false);
                    slope(cx, cy + gapV, w, dir > 0, true);
                    int under = std::floor((std::min(h, h + dir * w) - gapV) / 30);
                    for (int r = std::max(0, under - 3); r < under; r++) cell(cx, r);
                    h += dir * w;
                }
                dir = -dir;
            }
        } else if (!hits.empty()) { // ship / ufo / swing
            float open = t.open + (mode == 13 ? 0.f : .5f);
            int c = 3;
            float prev = time;
            auto gate = [&](float gx, int center) {
                for (int y = 0; y < 10; y++) {
                    float d = std::abs(y - center);
                    if (d < open) continue;
                    if (d - 1 < open) put(8, gx, y, y > center);
                    else cell(gx, y);
                }
            };
            for (float h : hits) {
                int reach = std::clamp(int((h - prev) * 5), 1, 2);
                int old = c;
                c = std::clamp(c + (rnd(0, 1) ? reach : -reach), 2, 6);
                if (t.open < 2.f && h - prev > .4f) { // demon: rintangan tambahan di tengah
                    float mx = (X(prev) + X(h)) / 2;
                    int m = (old + c) / 2;
                    cell(mx, m + 3);
                    if (m >= 3) cell(mx, m - 3);
                }
                gate(X(h), c);
                if (rnd(0, 2) == 0) put(1705, X(h) - 60, c > 4 ? 0 : 9);
                prev = h;
            }
        }
        x = stop;
        time = t1;
    }
    // pilih potongan grid block sesuai sisi yang terbuka
    for (auto const& [cx, row] : cells) {
        bool open[4] = {true, true, true, true}; // atas, kanan, bawah, kiri
        for (auto const& [ox, orow] : cells) {
            float dx = ox - cx;
            if (std::abs(dx) < 15 && orow == row + 1) open[0] = false;
            if (std::abs(dx) < 15 && orow == row - 1) open[2] = false;
            if (orow == row && dx > 15 && dx < 45) open[1] = false;
            if (orow == row && dx < -15 && dx > -45) open[3] = false;
        }
        int count = open[0] + open[1] + open[2] + open[3], id = 1, rot = 0;
        for (int d = 0; d < 4; d++) {
            if (count == 0) id = 5;
            else if (count == 1 && open[d]) { id = 2; rot = d * 90; }
            else if (count == 2 && open[d] && open[(d + 3) % 4]) { id = 3; rot = d * 90; }
            else if (count == 3 && !open[d]) { id = 6; rot = ((d + 2) % 4) * 90; }
        }
        if (count == 2 && open[0] && open[2]) { id = 7; rot = 0; }
        if (count == 2 && open[1] && open[3]) { id = 7; rot = 90; }
        out += fmt::format("1,{},2,{:.1f},3,{},6,{};", id, cx, row * 30 + 15, rot);
    }
    return out;
}

class LayoutPopup : public Popup {
protected:
    LevelEditorLayer* m_editor = nullptr;

    bool init(LevelEditorLayer* editor) {
        if (!Popup::init(420.f, 240.f, "GJ_square05.png")) return false;
        m_bgSprite->setZOrder(-3);
        auto grad = CCLayerGradient::create({45, 10, 90, 255}, {0, 130, 170, 255}, {1.f, -1.f});
        grad->setContentSize({408.f, 228.f});
        grad->setPosition({6.f, 6.f});
        m_mainLayer->addChild(grad, -2);
        for (float gy : {34.f, 204.f}) {
            auto line = CCLayerColor::create({0, 255, 255, 160}, 360.f, 1.5f);
            line->setPosition({30.f, gy});
            m_mainLayer->addChild(line, -1);
        }
        m_editor = editor;
        this->setTitle("Auto Layout");
        for (int i = 0; i < 10; i++) {
            auto tile = CCNode::create();
            tile->setContentSize({72.f, 76.f});
            auto bg = CCScale9Sprite::create("square02b_001.png");
            bg->setContentSize({72.f, 76.f});
            bg->setColor(i < 5 ? ccColor3B{10, 20, 50} : ccColor3B{60, 0, 25});
            bg->setOpacity(190);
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
