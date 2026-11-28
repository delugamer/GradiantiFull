#include <Geode/Geode.hpp>
#include <Geode/modify/GJGarageLayer.hpp>
#include <Geode/modify/SimplePlayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/MoreOptionsLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ColorPickPopup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>
#include <string>

using namespace geode::prelude;

// ==========================================
// 0. IDIOMA GLOBAL (ES / EN) Y AJUSTES GENERALES
// ==========================================
static bool g_langES = true;
static float g_rfSpacing = 30.0f;
static int g_rfMaxCount = 60;
static bool g_rfSnapGrid = true;
static bool g_rfAutoCenter = true;

struct RandomFillEntry {
    int objectId = 1;
    float percent = 100.0f;
};

static std::vector<RandomFillEntry> g_rfEntries = {
    {1, 50.0f},
    {2, 50.0f}
};

static const char* tr(const char* es, const char* en) {
    return g_langES ? es : en;
}

// ==========================================
// 1. GRADIENTES DE ICONOS (ARTEMIS13 UTILS)
// ==========================================
struct ChannelGradient {
    bool enabled = false;
    ccColor3B startColor = {255, 0, 128};
    ccColor3B endColor = {0, 220, 255};
    float angle = 90.0f;
    float offset = 0.0f;
};

struct GradientConfig {
    ChannelGradient col1;
    ChannelGradient col2;
    ChannelGradient lines;
};

static GradientConfig g_config;

void saveAllSettings() {
    auto mod = Mod::get();
    mod->setSavedValue("lang_es", g_langES);
    mod->setSavedValue("rf_spacing", static_cast<double>(g_rfSpacing));
    mod->setSavedValue("rf_max_count", g_rfMaxCount);
    mod->setSavedValue("rf_snap_grid", g_rfSnapGrid);
    mod->setSavedValue("rf_auto_center", g_rfAutoCenter);

    auto saveChannel = [&](std::string const& prefix, ChannelGradient const& ch) {
        mod->setSavedValue(prefix + "_enabled", ch.enabled);
        mod->setSavedValue(prefix + "_start", ch.startColor);
        mod->setSavedValue(prefix + "_end", ch.endColor);
        mod->setSavedValue(prefix + "_angle", static_cast<double>(ch.angle));
        mod->setSavedValue(prefix + "_offset", static_cast<double>(ch.offset));
    };
    saveChannel("c1", g_config.col1);
    saveChannel("c2", g_config.col2);
    saveChannel("ln", g_config.lines);
}

void loadAllSettings() {
    auto mod = Mod::get();
    g_langES = mod->getSavedValue<bool>("lang_es", true);
    g_rfSpacing = static_cast<float>(mod->getSavedValue<double>("rf_spacing", 30.0));
    g_rfMaxCount = mod->getSavedValue<int>("rf_max_count", 60);
    g_rfSnapGrid = mod->getSavedValue<bool>("rf_snap_grid", true);
    g_rfAutoCenter = mod->getSavedValue<bool>("rf_auto_center", true);

    auto loadChannel = [&](std::string const& prefix, ChannelGradient& ch, ccColor3B defA, ccColor3B defB) {
        ch.enabled = mod->getSavedValue<bool>(prefix + "_enabled", false);
        ch.startColor = mod->getSavedValue<ccColor3B>(prefix + "_start", defA);
        ch.endColor = mod->getSavedValue<ccColor3B>(prefix + "_end", defB);
        ch.angle = static_cast<float>(mod->getSavedValue<double>(prefix + "_angle", 90.0));
        ch.offset = static_cast<float>(mod->getSavedValue<double>(prefix + "_offset", 0.0));
    };
    loadChannel("c1", g_config.col1, {255, 60, 120}, {255, 210, 0});
    loadChannel("c2", g_config.col2, {0, 230, 255}, {120, 40, 255});
    loadChannel("ln", g_config.lines, {255, 255, 255}, {0, 255, 180});
}

$on_mod(Loaded) {
    loadAllSettings();
}

static ccColor3B lerpColor3B(ccColor3B a, ccColor3B b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto r = static_cast<GLubyte>(a.r + (b.r - a.r) * t);
    auto g = static_cast<GLubyte>(a.g + (b.g - a.g) * t);
    auto bl = static_cast<GLubyte>(a.b + (b.b - a.b) * t);
    return {r, g, bl};
}

void applyGradientToSprite(CCSprite* sprite, ChannelGradient const& ch) {
    if (!sprite || !ch.enabled) return;
    float rad = ch.angle * 3.14159265f / 180.0f;
    float dirMix = (std::cos(rad) + std::sin(rad)) * 0.25f + 0.5f + ch.offset;
    sprite->setColor(lerpColor3B(ch.startColor, ch.endColor, dirMix));
}

void applyConfigToSimplePlayer(SimplePlayer* player, GradientConfig const& cfg) {
    if (!player) return;
    applyGradientToSprite(player->m_firstLayer, cfg.col1);
    applyGradientToSprite(player->m_secondLayer, cfg.col2);
    applyGradientToSprite(player->m_outlineSprite, cfg.lines);
    applyGradientToSprite(player->m_detailSprite, cfg.lines);
}

// ==========================================
// 2. POPUP DE GRADIENTES (GARAGE)
// ==========================================
class GradiantiFullPopup : public geode::Popup {
protected:
    int m_activeTab = 0;
    SimplePlayer* m_previewPlayer = nullptr;
    CCMenuItemToggler* m_enableToggle = nullptr;
    CCSprite* m_startColorSpr = nullptr;
    CCSprite* m_endColorSpr = nullptr;
    Slider* m_angleSlider = nullptr;
    Slider* m_offsetSlider = nullptr;
    CCLabelBMFont* m_angleLabel = nullptr;
    CCLabelBMFont* m_offsetLabel = nullptr;
    std::vector<CCMenuItemSpriteExtra*> m_tabButtons;

    ChannelGradient& currentChannel() {
        if (m_activeTab == 0) return g_config.col1;
        if (m_activeTab == 1) return g_config.col2;
        return g_config.lines;
    }

    void refreshUI() {
        auto& ch = currentChannel();
        if (m_enableToggle) m_enableToggle->toggle(ch.enabled);
        if (m_startColorSpr) m_startColorSpr->setColor(ch.startColor);
        if (m_endColorSpr) m_endColorSpr->setColor(ch.endColor);
        if (m_angleSlider) m_angleSlider->setValue(ch.angle / 360.0f);
        if (m_offsetSlider) m_offsetSlider->setValue(ch.offset + 0.5f);
        if (m_angleLabel) {
            m_angleLabel->setString(fmt::format("{}: {} deg", tr("Angulo", "Angle"), static_cast<int>(ch.angle)).c_str());
        }
        if (m_offsetLabel) {
            m_offsetLabel->setString(fmt::format("{}: {:.2f}", tr("Desplazamiento", "Offset"), ch.offset).c_str());
        }
        for (size_t i = 0; i < m_tabButtons.size(); ++i) {
            if (auto spr = typeinfo_cast<ButtonSprite*>(m_tabButtons[i]->getNormalImage())) {
                spr->updateBGImage(static_cast<int>(i) == m_activeTab ? "GJ_button_02.png" : "GJ_button_04.png");
            }
        }
        if (m_previewPlayer) {
            auto gm = GameManager::sharedState();
            m_previewPlayer->setColor(gm->colorForIdx(gm->getPlayerColor()));
            m_previewPlayer->setSecondColor(gm->colorForIdx(gm->getPlayerColor2()));
            applyConfigToSimplePlayer(m_previewPlayer, g_config);
        }
    }

    void onTab(CCObject* sender) {
        m_activeTab = sender->getTag();
        refreshUI();
    }

    void onToggleEnable(CCObject*) {
        currentChannel().enabled = !currentChannel().enabled;
        refreshUI();
    }

    void onPickStartColor(CCObject*) {
        auto popup = ColorPickPopup::create(currentChannel().startColor);
        popup->setCallback([this](ccColor4B const& color) {
            currentChannel().startColor = {color.r, color.g, color.b};
            refreshUI();
        });
        popup->show();
    }

    void onPickEndColor(CCObject*) {
        auto popup = ColorPickPopup::create(currentChannel().endColor);
        popup->setCallback([this](ccColor4B const& color) {
            currentChannel().endColor = {color.r, color.g, color.b};
            refreshUI();
        });
        popup->show();
    }

    void onSwapColors(CCObject*) {
        std::swap(currentChannel().startColor, currentChannel().endColor);
        refreshUI();
    }

    void onAngleChanged(CCObject*) {
        if (!m_angleSlider) return;
        currentChannel().angle = std::round(m_angleSlider->getValue() * 360.0f);
        refreshUI();
    }

    void onOffsetChanged(CCObject*) {
        if (!m_offsetSlider) return;
        currentChannel().offset = m_offsetSlider->getValue() - 0.5f;
        refreshUI();
    }

    void onSaveAndClose(CCObject* sender) {
        saveAllSettings();
        if (auto garage = CCScene::get()->getChildByType<GJGarageLayer>(0)) {
            garage->updatePlayerColors();
        }
        Notification::create(tr("Gradientes guardados!", "Gradients saved!"), NotificationIcon::Success)->show();
        this->onClose(sender);
    }

    bool init() override {
        if (!Popup::init(400.f, 275.f)) return false;
        this->setTitle(tr("Artemis13 utils - Gradientes", "Artemis13 utils - Gradients"));

        auto winSize = m_mainLayer->getContentSize();
        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        m_mainLayer->addChild(menu);

        const char* tabNames[3] = {
            tr("Color 1", "Color 1"),
            tr("Color 2", "Color 2"),
            tr("Lineas / Glow", "Lines / Glow")
        };
        for (int i = 0; i < 3; ++i) {
            auto spr = ButtonSprite::create(tabNames[i], 85, true, "goldFont.fnt", "GJ_button_04.png", 26.f, 0.6f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(GradiantiFullPopup::onTab));
            btn->setTag(i);
            btn->setPosition({winSize.width / 2.f + (i - 1) * 115.f, winSize.height - 52.f});
            menu->addChild(btn);
            m_tabButtons.push_back(btn);
        }

        auto previewBg = CCScale9Sprite::create("square02b_001.png");
        previewBg->setColor({0, 0, 0});
        previewBg->setOpacity(95);
        previewBg->setContentSize({105.f, 135.f});
        previewBg->setPosition({72.f, winSize.height / 2.f - 8.f});
        m_mainLayer->addChild(previewBg);

        auto gm = GameManager::sharedState();
        m_previewPlayer = SimplePlayer::create(gm->getPlayerFrame());
        m_previewPlayer->setPosition({72.f, winSize.height / 2.f + 5.f});
        m_previewPlayer->setScale(1.8f);
        m_previewPlayer->setGlowOutline(gm->colorForIdx(gm->getPlayerGlowColor()));
        m_mainLayer->addChild(m_previewPlayer);

        auto prevText = CCLabelBMFont::create(tr("Vista Previa", "Preview"), "bigFont.fnt");
        prevText->setScale(0.32f);
        prevText->setPosition({72.f, winSize.height / 2.f - 58.f});
        m_mainLayer->addChild(prevText);

        float rightX = 255.f;

        m_enableToggle = CCMenuItemToggler::createWithStandardSprites(
            this, menu_selector(GradiantiFullPopup::onToggleEnable), 0.75f
        );
        m_enableToggle->setPosition({160.f, winSize.height - 92.f});
        menu->addChild(m_enableToggle);

        auto enableLbl = CCLabelBMFont::create(tr("Activar Gradiente", "Enable Gradient"), "bigFont.fnt");
        enableLbl->setAnchorPoint({0.f, 0.5f});
        enableLbl->setScale(0.45f);
        enableLbl->setPosition({180.f, winSize.height - 92.f});
        m_mainLayer->addChild(enableLbl);

        m_startColorSpr = CCSprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
        m_startColorSpr->setScale(0.75f);
        auto startBtn = CCMenuItemSpriteExtra::create(m_startColorSpr, this, menu_selector(GradiantiFullPopup::onPickStartColor));
        startBtn->setPosition({175.f, winSize.height - 130.f});
        menu->addChild(startBtn);

        auto startLbl = CCLabelBMFont::create(tr("Inicio", "Start"), "goldFont.fnt");
        startLbl->setScale(0.45f);
        startLbl->setPosition({175.f, winSize.height - 152.f});
        m_mainLayer->addChild(startLbl);

        auto swapSpr = ButtonSprite::create("<->", 35, true, "bigFont.fnt", "GJ_button_05.png", 24.f, 0.5f);
        auto swapBtn = CCMenuItemSpriteExtra::create(swapSpr, this, menu_selector(GradiantiFullPopup::onSwapColors));
        swapBtn->setPosition({245.f, winSize.height - 130.f});
        menu->addChild(swapBtn);

        m_endColorSpr = CCSprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
        m_endColorSpr->setScale(0.75f);
        auto endBtn = CCMenuItemSpriteExtra::create(m_endColorSpr, this, menu_selector(GradiantiFullPopup::onPickEndColor));
        endBtn->setPosition({315.f, winSize.height - 130.f});
        menu->addChild(endBtn);

        auto endLbl = CCLabelBMFont::create(tr("Final", "End"), "goldFont.fnt");
        endLbl->setScale(0.45f);
        endLbl->setPosition({315.f, winSize.height - 152.f});
        m_mainLayer->addChild(endLbl);

        m_angleLabel = CCLabelBMFont::create("Angulo: 90 deg", "bigFont.fnt");
        m_angleLabel->setScale(0.38f);
        m_angleLabel->setPosition({rightX, winSize.height - 174.f});
        m_mainLayer->addChild(m_angleLabel);

        m_angleSlider = Slider::create(this, menu_selector(GradiantiFullPopup::onAngleChanged), 0.7f);
        m_angleSlider->setPosition({rightX, winSize.height - 190.f});
        m_mainLayer->addChild(m_angleSlider);

        m_offsetLabel = CCLabelBMFont::create("Desplazamiento: 0.00", "bigFont.fnt");
        m_offsetLabel->setScale(0.38f);
        m_offsetLabel->setPosition({rightX, winSize.height - 212.f});
        m_mainLayer->addChild(m_offsetLabel);

        m_offsetSlider = Slider::create(this, menu_selector(GradiantiFullPopup::onOffsetChanged), 0.7f);
        m_offsetSlider->setPosition({rightX, winSize.height - 228.f});
        m_mainLayer->addChild(m_offsetSlider);

        auto saveSpr = ButtonSprite::create(tr("Aplicar y Guardar", "Apply & Save"), 130, true, "goldFont.fnt", "GJ_button_01.png", 28.f, 0.65f);
        auto saveBtn = CCMenuItemSpriteExtra::create(saveSpr, this, menu_selector(GradiantiFullPopup::onSaveAndClose));
        saveBtn->setPosition({winSize.width / 2.f, 24.f});
        menu->addChild(saveBtn);

        refreshUI();
        return true;
    }

public:
    static GradiantiFullPopup* create() {
        auto ret = new GradiantiFullPopup();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

// ==========================================
// 3. AJUSTES GLOBALES Y DE RANDOMFILL (MOD + IDIOMA)
// ==========================================
class ArtemisSettingsPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_langLabel = nullptr;
    CCLabelBMFont* m_spacingLabel = nullptr;
    CCLabelBMFont* m_countLabel = nullptr;
    CCMenuItemToggler* m_gridToggle = nullptr;
    CCMenuItemToggler* m_centerToggle = nullptr;

    void refreshLabels() {
        if (m_langLabel) {
            m_langLabel->setString(fmt::format("{}: {}", tr("Idioma", "Language"), g_langES ? "Espanol" : "English").c_str());
        }
        if (m_spacingLabel) {
            m_spacingLabel->setString(fmt::format("{}: {:.0f}", tr("Separacion", "Spacing"), g_rfSpacing).c_str());
        }
        if (m_countLabel) {
            m_countLabel->setString(fmt::format("{}: {}", tr("Max Objetos", "Max Objects"), g_rfMaxCount).c_str());
        }
        if (m_gridToggle) m_gridToggle->toggle(g_rfSnapGrid);
        if (m_centerToggle) m_centerToggle->toggle(g_rfAutoCenter);
    }

    void onToggleLang(CCObject*) {
        g_langES = !g_langES;
        refreshLabels();
    }

    void onSpacingDown(CCObject*) {
        g_rfSpacing = std::max(10.0f, g_rfSpacing - 5.0f);
        refreshLabels();
    }

    void onSpacingUp(CCObject*) {
        g_rfSpacing = std::min(120.0f, g_rfSpacing + 5.0f);
        refreshLabels();
    }

    void onCountDown(CCObject*) {
        g_rfMaxCount = std::max(5, g_rfMaxCount - 10);
        refreshLabels();
    }

    void onCountUp(CCObject*) {
        g_rfMaxCount = std::min(500, g_rfMaxCount + 10);
        refreshLabels();
    }

    void onToggleGrid(CCObject*) {
        g_rfSnapGrid = !g_rfSnapGrid;
        refreshLabels();
    }

    void onToggleCenter(CCObject*) {
        g_rfAutoCenter = !g_rfAutoCenter;
        refreshLabels();
    }

    void onSave(CCObject* sender) {
        saveAllSettings();
        Notification::create(tr("Ajustes guardados!", "Settings saved!"), NotificationIcon::Success)->show();
        this->onClose(sender);
    }

    bool init() override {
        if (!Popup::init(380.f, 250.f)) return false;
        this->setTitle(tr("Ajustes - Artemis13 utils", "Settings - Artemis13 utils"));

        auto winSize = m_mainLayer->getContentSize();
        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        m_mainLayer->addChild(menu);

        // Idioma ES / EN
        m_langLabel = CCLabelBMFont::create("Idioma: Espanol", "goldFont.fnt");
        m_langLabel->setScale(0.45f);
        m_langLabel->setPosition({125.f, winSize.height - 62.f});
        m_mainLayer->addChild(m_langLabel);

        auto langSpr = ButtonSprite::create("ES / EN", 75, true, "bigFont.fnt", "GJ_button_04.png", 24.f, 0.55f);
        auto langBtn = CCMenuItemSpriteExtra::create(langSpr, this, menu_selector(ArtemisSettingsPopup::onToggleLang));
        langBtn->setPosition({295.f, winSize.height - 62.f});
        menu->addChild(langBtn);

        // Separacion RandomFill
        m_spacingLabel = CCLabelBMFont::create("Separacion: 30", "bigFont.fnt");
        m_spacingLabel->setScale(0.42f);
        m_spacingLabel->setPosition({130.f, winSize.height - 102.f});
        m_mainLayer->addChild(m_spacingLabel);

        auto spMinusSpr = ButtonSprite::create("-", 28, true, "bigFont.fnt", "GJ_button_05.png", 24.f, 0.5f);
        auto spMinus = CCMenuItemSpriteExtra::create(spMinusSpr, this, menu_selector(ArtemisSettingsPopup::onSpacingDown));
        spMinus->setPosition({260.f, winSize.height - 102.f});
        menu->addChild(spMinus);

        auto spPlusSpr = ButtonSprite::create("+", 28, true, "bigFont.fnt", "GJ_button_01.png", 24.f, 0.5f);
        auto spPlus = CCMenuItemSpriteExtra::create(spPlusSpr, this, menu_selector(ArtemisSettingsPopup::onSpacingUp));
        spPlus->setPosition({305.f, winSize.height - 102.f});
        menu->addChild(spPlus);

        // Max objetos RandomFill
        m_countLabel = CCLabelBMFont::create("Max Objetos: 60", "bigFont.fnt");
        m_countLabel->setScale(0.42f);
        m_countLabel->setPosition({130.f, winSize.height - 138.f});
        m_mainLayer->addChild(m_countLabel);

        auto ctMinusSpr = ButtonSprite::create("-", 28, true, "bigFont.fnt", "GJ_button_05.png", 24.f, 0.5f);
        auto ctMinus = CCMenuItemSpriteExtra::create(ctMinusSpr, this, menu_selector(ArtemisSettingsPopup::onCountDown));
        ctMinus->setPosition({260.f, winSize.height - 138.f});
        menu->addChild(ctMinus);

        auto ctPlusSpr = ButtonSprite::create("+", 28, true, "bigFont.fnt", "GJ_button_01.png", 24.f, 0.5f);
        auto ctPlus = CCMenuItemSpriteExtra::create(ctPlusSpr, this, menu_selector(ArtemisSettingsPopup::onCountUp));
        ctPlus->setPosition({305.f, winSize.height - 138.f});
        menu->addChild(ctPlus);

        // Snap a cuadrícula
        m_gridToggle = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(ArtemisSettingsPopup::onToggleGrid), 0.7f);
        m_gridToggle->setPosition({55.f, winSize.height - 174.f});
        menu->addChild(m_gridToggle);

        auto gridLbl = CCLabelBMFont::create(tr("Ajustar a cuadricula", "Snap to grid"), "bigFont.fnt");
        gridLbl->setAnchorPoint({0.f, 0.5f});
        gridLbl->setScale(0.38f);
        gridLbl->setPosition({75.f, winSize.height - 174.f});
        m_mainLayer->addChild(gridLbl);

        // Centrar area en camara
        m_centerToggle = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(ArtemisSettingsPopup::onToggleCenter), 0.7f);
        m_centerToggle->setPosition({215.f, winSize.height - 174.f});
        menu->addChild(m_centerToggle);

        auto centerLbl = CCLabelBMFont::create(tr("Centrar en camara", "Center on camera"), "bigFont.fnt");
        centerLbl->setAnchorPoint({0.f, 0.5f});
        centerLbl->setScale(0.38f);
        centerLbl->setPosition({235.f, winSize.height - 174.f});
        m_mainLayer->addChild(centerLbl);

        auto saveSpr = ButtonSprite::create(tr("Guardar", "Save"), 110, true, "goldFont.fnt", "GJ_button_01.png", 26.f, 0.6f);
        auto saveBtn = CCMenuItemSpriteExtra::create(saveSpr, this, menu_selector(ArtemisSettingsPopup::onSave));
        saveBtn->setPosition({winSize.width / 2.f, 28.f});
        menu->addChild(saveBtn);

        refreshLabels();
        return true;
    }

public:
    static ArtemisSettingsPopup* create() {
        auto ret = new ArtemisSettingsPopup();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

// ==========================================
// 4. RANDOMFILL EN EDITOR (ALT + M, PREVIEW, % Y ESPACIO)
// ==========================================
class RandomFillPopup : public geode::Popup {
protected:
    LevelEditorLayer* m_editorLayer = nullptr;
    size_t m_selectedIdx = 0;

    CCNode* m_previewContainer = nullptr;
    CCLabelBMFont* m_objLabel = nullptr;
    CCLabelBMFont* m_pctLabel = nullptr;
    CCLabelBMFont* m_areaLabel = nullptr;
    TextInput* m_idInput = nullptr;
    TextInput* m_widthInput = nullptr;
    TextInput* m_heightInput = nullptr;

    float m_areaWidth = 300.0f;
    float m_areaHeight = 150.0f;

    void rebuildPreview() {
        if (!m_previewContainer) return;
        m_previewContainer->removeAllChildren();

        if (g_rfEntries.empty()) {
            m_selectedIdx = 0;
            return;
        }
        if (m_selectedIdx >= g_rfEntries.size()) {
            m_selectedIdx = g_rfEntries.size() - 1;
        }

        auto& cur = g_rfEntries[m_selectedIdx];
        std::string frameName = fmt::format("{:02d}_001.png", cur.objectId);
        CCSprite* spr = CCSprite::createWithSpriteFrameName(frameName.c_str());
        if (!spr) {
            spr = CCSprite::createWithSpriteFrameName("block_01_001.png");
        }
        if (!spr) {
            spr = CCSprite::create();
        }
        spr->setScale(1.15f);
        m_previewContainer->addChild(spr);

        if (m_objLabel) {
            m_objLabel->setString(fmt::format(
                "{} #{}/{} (ID: {})",
                tr("Objeto", "Object"), m_selectedIdx + 1, g_rfEntries.size(), cur.objectId
            ).c_str());
        }
        if (m_pctLabel) {
            m_pctLabel->setString(fmt::format("{}: {:.0f}%", tr("Porcentaje", "Percent"), cur.percent).c_str());
        }
        if (m_areaLabel) {
            m_areaLabel->setString(fmt::format(
                "{}: {:.0f} x {:.0f}", tr("Espacio", "Space"), m_areaWidth, m_areaHeight
            ).c_str());
        }
    }

    void onPrevEntry(CCObject*) {
        if (g_rfEntries.empty()) return;
        m_selectedIdx = (m_selectedIdx == 0) ? g_rfEntries.size() - 1 : m_selectedIdx - 1;
        rebuildPreview();
    }

    void onNextEntry(CCObject*) {
        if (g_rfEntries.empty()) return;
        m_selectedIdx = (m_selectedIdx + 1) % g_rfEntries.size();
        rebuildPreview();
    }

    void onAddObject(CCObject*) {
        int newId = 1;
        if (m_idInput) {
            auto parsed = geode::utils::numFromString<int>(m_idInput->getString());
            if (parsed.isOk() && parsed.unwrap() > 0) {
                newId = parsed.unwrap();
            }
        }
        g_rfEntries.push_back({newId, 25.0f});
        m_selectedIdx = g_rfEntries.size() - 1;
        rebuildPreview();
    }

    void onRemoveObject(CCObject*) {
        if (g_rfEntries.size() <= 1) return;
        g_rfEntries.erase(g_rfEntries.begin() + m_selectedIdx);
        if (m_selectedIdx >= g_rfEntries.size()) m_selectedIdx = 0;
        rebuildPreview();
    }

    void onPctDown(CCObject*) {
        if (g_rfEntries.empty()) return;
        g_rfEntries[m_selectedIdx].percent = std::max(5.0f, g_rfEntries[m_selectedIdx].percent - 5.0f);
        rebuildPreview();
    }

    void onPctUp(CCObject*) {
        if (g_rfEntries.empty()) return;
        g_rfEntries[m_selectedIdx].percent = std::min(100.0f, g_rfEntries[m_selectedIdx].percent + 5.0f);
        rebuildPreview();
    }

    void onOpenSettings(CCObject*) {
        ArtemisSettingsPopup::create()->show();
    }

    void onApplyFill(CCObject* sender) {
        if (!m_editorLayer || g_rfEntries.empty()) return;

        if (m_widthInput) {
            auto w = geode::utils::numFromString<float>(m_widthInput->getString());
            if (w.isOk() && w.unwrap() >= 30.0f) m_areaWidth = w.unwrap();
        }
        if (m_heightInput) {
            auto h = geode::utils::numFromString<float>(m_heightInput->getString());
            if (h.isOk() && h.unwrap() >= 30.0f) m_areaHeight = h.unwrap();
        }

        // Normalizar pesos segun el % de cada objeto seleccionado
        float totalWeight = 0.0f;
        for (auto const& e : g_rfEntries) {
            totalWeight += std::max(0.0f, e.percent);
        }
        if (totalWeight <= 0.0f) totalWeight = static_cast<float>(g_rfEntries.size());

        CCPoint center = {0.f, 0.f};
        if (g_rfAutoCenter && m_editorLayer->m_objectLayer) {
            center = -m_editorLayer->m_objectLayer->getPosition();
        }

        float step = std::max(15.0f, g_rfSpacing);
        int placed = 0;
        int limit = std::max(1, g_rfMaxCount);

        for (float x = center.x - m_areaWidth * 0.5f; x <= center.x + m_areaWidth * 0.5f && placed < limit; x += step) {
            for (float y = center.y - m_areaHeight * 0.5f; y <= center.y + m_areaHeight * 0.5f && placed < limit; y += step) {
                float r = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX) * totalWeight;
                float acc = 0.0f;
                int chosenId = g_rfEntries.front().objectId;
                for (auto const& e : g_rfEntries) {
                    acc += std::max(0.0f, e.percent);
                    if (r <= acc) {
                        chosenId = e.objectId;
                        break;
                    }
                }

                float px = x;
                float py = y;
                if (g_rfSnapGrid) {
                    px = std::round(px / 30.0f) * 30.0f;
                    py = std::round(py / 30.0f) * 30.0f;
                }

                if (auto obj = m_editorLayer->createObject(chosenId, {px, py}, false)) {
                    obj->setPosition({px, py});
                    placed++;
                }
            }
        }

        Notification::create(
            fmt::format("{}: {}", tr("Objetos colocados", "Objects placed"), placed),
            NotificationIcon::Success
        )->show();
        this->onClose(sender);
    }

    bool init(LevelEditorLayer* editorLayer) override {
        m_editorLayer = editorLayer;
        if (!Popup::init(420.f, 290.f)) return false;
        this->setTitle("RandomFill - Artemis13 utils");

        auto winSize = m_mainLayer->getContentSize();
        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        m_mainLayer->addChild(menu);

        // Previsualizacion a la izquierda
        auto prevBg = CCScale9Sprite::create("square02b_001.png");
        prevBg->setColor({0, 0, 0});
        prevBg->setOpacity(95);
        prevBg->setContentSize({100.f, 100.f});
        prevBg->setPosition({75.f, winSize.height - 115.f});
        m_mainLayer->addChild(prevBg);

        m_previewContainer = CCNode::create();
        m_previewContainer->setPosition({75.f, winSize.height - 115.f});
        m_mainLayer->addChild(m_previewContainer);

        m_objLabel = CCLabelBMFont::create("Objeto #1/2 (ID: 1)", "goldFont.fnt");
        m_objLabel->setScale(0.38f);
        m_objLabel->setPosition({75.f, winSize.height - 178.f});
        m_mainLayer->addChild(m_objLabel);

        // Cambiar entre objetos seleccionados
        auto prevBtnSpr = ButtonSprite::create("<", 26, true, "bigFont.fnt", "GJ_button_04.png", 22.f, 0.5f);
        auto prevBtn = CCMenuItemSpriteExtra::create(prevBtnSpr, this, menu_selector(RandomFillPopup::onPrevEntry));
        prevBtn->setPosition({45.f, winSize.height - 205.f});
        menu->addChild(prevBtn);

        auto nextBtnSpr = ButtonSprite::create(">", 26, true, "bigFont.fnt", "GJ_button_04.png", 22.f, 0.5f);
        auto nextBtn = CCMenuItemSpriteExtra::create(nextBtnSpr, this, menu_selector(RandomFillPopup::onNextEntry));
        nextBtn->setPosition({105.f, winSize.height - 205.f});
        menu->addChild(nextBtn);

        // Input ID + Anadir / Quitar objeto
        m_idInput = TextInput::create(75.f, "ID");
        m_idInput->setPosition({205.f, winSize.height - 76.f});
        m_idInput->setString("1");
        m_mainLayer->addChild(m_idInput);

        auto addSpr = ButtonSprite::create(tr("+ Anadir", "+ Add"), 68, true, "bigFont.fnt", "GJ_button_01.png", 22.f, 0.5f);
        auto addBtn = CCMenuItemSpriteExtra::create(addSpr, this, menu_selector(RandomFillPopup::onAddObject));
        addBtn->setPosition({285.f, winSize.height - 76.f});
        menu->addChild(addBtn);

        auto delSpr = ButtonSprite::create("-", 28, true, "bigFont.fnt", "GJ_button_06.png", 22.f, 0.5f);
        auto delBtn = CCMenuItemSpriteExtra::create(delSpr, this, menu_selector(RandomFillPopup::onRemoveObject));
        delBtn->setPosition({340.f, winSize.height - 76.f});
        menu->addChild(delBtn);

        // Ajuste de porcentaje (%) del objeto actual
        m_pctLabel = CCLabelBMFont::create("Porcentaje: 50%", "bigFont.fnt");
        m_pctLabel->setScale(0.42f);
        m_pctLabel->setPosition({225.f, winSize.height - 116.f});
        m_mainLayer->addChild(m_pctLabel);

        auto pctMinusSpr = ButtonSprite::create("-5%", 36, true, "bigFont.fnt", "GJ_button_05.png", 22.f, 0.5f);
        auto pctMinus = CCMenuItemSpriteExtra::create(pctMinusSpr, this, menu_selector(RandomFillPopup::onPctDown));
        pctMinus->setPosition({320.f, winSize.height - 116.f});
        menu->addChild(pctMinus);

        auto pctPlusSpr = ButtonSprite::create("+5%", 36, true, "bigFont.fnt", "GJ_button_01.png", 22.f, 0.5f);
        auto pctPlus = CCMenuItemSpriteExtra::create(pctPlusSpr, this, menu_selector(RandomFillPopup::onPctUp));
        pctPlus->setPosition({365.f, winSize.height - 116.f});
        menu->addChild(pctPlus);

        // Espacio (Ancho x Alto) donde se colocaran los objetos
        m_areaLabel = CCLabelBMFont::create("Espacio: 300 x 150", "bigFont.fnt");
        m_areaLabel->setScale(0.4f);
        m_areaLabel->setPosition({260.f, winSize.height - 154.f});
        m_mainLayer->addChild(m_areaLabel);

        m_widthInput = TextInput::create(75.f, "W");
        m_widthInput->setPosition({210.f, winSize.height - 184.f});
        m_widthInput->setString("300");
        m_mainLayer->addChild(m_widthInput);

        m_heightInput = TextInput::create(75.f, "H");
        m_heightInput->setPosition({305.f, winSize.height - 184.f});
        m_heightInput->setString("150");
        m_mainLayer->addChild(m_heightInput);

        // Botones inferiores
        auto cfgSpr = ButtonSprite::create(tr("Ajustes", "Settings"), 85, true, "bigFont.fnt", "GJ_button_04.png", 26.f, 0.55f);
        auto cfgBtn = CCMenuItemSpriteExtra::create(cfgSpr, this, menu_selector(RandomFillPopup::onOpenSettings));
        cfgBtn->setPosition({winSize.width / 2.f - 75.f, 28.f});
        menu->addChild(cfgBtn);

        auto fillSpr = ButtonSprite::create(tr("Rellenar", "Fill Area"), 115, true, "goldFont.fnt", "GJ_button_01.png", 26.f, 0.6f);
        auto fillBtn = CCMenuItemSpriteExtra::create(fillSpr, this, menu_selector(RandomFillPopup::onApplyFill));
        fillBtn->setPosition({winSize.width / 2.f + 55.f, 28.f});
        menu->addChild(fillBtn);

        rebuildPreview();
        return true;
    }

public:
    static RandomFillPopup* create(LevelEditorLayer* editorLayer) {
        auto ret = new RandomFillPopup();
        if (ret && ret->init(editorLayer)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

// ==========================================
// 5. CHANGELOG, VERSION Y AYUDA (MENU PRINCIPAL)
// ==========================================
class InfoHubPopup : public geode::Popup {
protected:
    int m_mode = 0; // 0 = Changelog, 1 = Version, 2 = Ayuda
    CCLabelBMFont* m_bodyLabel = nullptr;
    std::vector<CCMenuItemSpriteExtra*> m_btns;

    void setMode(int m) {
        m_mode = m;
        for (size_t i = 0; i < m_btns.size(); ++i) {
            if (auto spr = typeinfo_cast<ButtonSprite*>(m_btns[i]->getNormalImage())) {
                spr->updateBGImage(static_cast<int>(i) == m_mode ? "GJ_button_02.png" : "GJ_button_04.png");
            }
        }
        if (!m_bodyLabel) return;

        if (m_mode == 0) {
            m_bodyLabel->setString(tr(
                "- Gradientes en Garage (Color 1, 2 y Lineas)\n- RandomFill en Editor (Alt + M) con % y espacio\n- Ajustes en Pausa/Editor y ES/EN\n- Menu de ChangeLog, Version y Ayuda",
                "- Gradients in Garage (Color 1, 2 & Lines)\n- RandomFill in Editor (Alt + M) with % & area\n- Settings in Pause/Editor & ES/EN toggle\n- ChangeLog, Version & Help menu"
            ));
        } else if (m_mode == 1) {
            m_bodyLabel->setString(tr(
                "Mod: Artemis13 utils (v1.0.0)\nAutor: Artemis13\nGD: 2.2091 | Geode SDK: v6.0.0",
                "Mod: Artemis13 utils (v1.0.0)\nDeveloper: Artemis13\nGD: 2.2091 | Geode SDK: v6.0.0"
            ));
        } else {
            m_bodyLabel->setString(tr(
                "- Garage: abre el editor de gradientes.\n- Editor: pulsa Alt + M para RandomFill.\n- Pausa/Editor: ajusta RandomFill e idioma.",
                "- Garage: open the gradient customizer.\n- Editor: press Alt + M for RandomFill.\n- Pause/Editor: configure RandomFill & language."
            ));
        }
    }

    void onSelectMode(CCObject* sender) {
        setMode(sender->getTag());
    }

    bool init() override {
        if (!Popup::init(390.f, 225.f)) return false;
        this->setTitle("Artemis13 utils");

        auto winSize = m_mainLayer->getContentSize();
        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        m_mainLayer->addChild(menu);

        const char* labels[3] = {
            tr("ChangeLog", "ChangeLog"),
            tr("Version", "Version"),
            tr("Ayuda", "Help")
        };

        for (int i = 0; i < 3; ++i) {
            auto spr = ButtonSprite::create(labels[i], 90, true, "goldFont.fnt", "GJ_button_04.png", 25.f, 0.58f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(InfoHubPopup::onSelectMode));
            btn->setTag(i);
            btn->setPosition({winSize.width / 2.f + (i - 1) * 115.f, winSize.height - 52.f});
            menu->addChild(btn);
            m_btns.push_back(btn);
        }

        auto box = CCScale9Sprite::create("square02b_001.png");
        box->setColor({0, 0, 0});
        box->setOpacity(95);
        box->setContentSize({345.f, 125.f});
        box->setPosition({winSize.width / 2.f, winSize.height / 2.f - 16.f});
        m_mainLayer->addChild(box);

        m_bodyLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_bodyLabel->setScale(0.36f);
        m_bodyLabel->setAlignment(kCCTextAlignmentCenter);
        m_bodyLabel->setPosition({winSize.width / 2.f, winSize.height / 2.f - 16.f});
        m_mainLayer->addChild(m_bodyLabel);

        setMode(0);
        return true;
    }

public:
    static InfoHubPopup* create() {
        auto ret = new InfoHubPopup();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

// ==========================================
// 6. HOOKS EN GARAGE, EDITOR, PAUSA Y MENU PRINCIPAL
// ==========================================
class $modify(GFGarageLayer, GJGarageLayer) {
    bool init() {
        if (!GJGarageLayer::init()) return false;

        auto btnSpr = CircleButtonSprite::createWithSpriteFrameName(
            "GJ_paintBtn_001.png", 1.0f, CircleBaseColor::Cyan, CircleBaseSize::Small
        );
        auto btn = CCMenuItemSpriteExtra::create(btnSpr, this, menu_selector(GFGarageLayer::onOpenGradiantiFull));
        btn->setID("artemis13-gradients-btn"_spr);

        if (auto shardsMenu = this->getChildByID("shards-menu")) {
            shardsMenu->addChild(btn);
            shardsMenu->updateLayout();
        } else {
            auto fallbackMenu = CCMenu::create();
            fallbackMenu->setPosition({35.f, 130.f});
            fallbackMenu->addChild(btn);
            this->addChild(fallbackMenu);
        }
        return true;
    }

    void onOpenGradiantiFull(CCObject*) {
        GradiantiFullPopup::create()->show();
    }
};

class $modify(GFSimplePlayer, SimplePlayer) {
    void updateColors() {
        SimplePlayer::updateColors();
        applyConfigToSimplePlayer(this, g_config);
    }
};

class $modify(GFPlayerObject, PlayerObject) {
    void updatePlayerFrame(int frame) {
        PlayerObject::updatePlayerFrame(frame);
        applyGradientToSprite(m_iconSprite, g_config.col1);
        applyGradientToSprite(m_iconSpriteSecondary, g_config.col2);
        applyGradientToSprite(m_iconGlow, g_config.lines);
    }
    void updatePlayerShipFrame(int frame) {
        PlayerObject::updatePlayerShipFrame(frame);
        applyGradientToSprite(m_vehicleSprite, g_config.col1);
        applyGradientToSprite(m_vehicleSpriteSecondary, g_config.col2);
        applyGradientToSprite(m_vehicleGlow, g_config.lines);
    }
    void updatePlayerRollFrame(int frame) {
        PlayerObject::updatePlayerRollFrame(frame);
        applyGradientToSprite(m_iconSprite, g_config.col1);
        applyGradientToSprite(m_iconSpriteSecondary, g_config.col2);
        applyGradientToSprite(m_iconGlow, g_config.lines);
    }
    void updatePlayerBirdFrame(int frame) {
        PlayerObject::updatePlayerBirdFrame(frame);
        applyGradientToSprite(m_vehicleSprite, g_config.col1);
        applyGradientToSprite(m_vehicleSpriteSecondary, g_config.col2);
        applyGradientToSprite(m_vehicleGlow, g_config.lines);
    }
    void updatePlayerDartFrame(int frame) {
        PlayerObject::updatePlayerDartFrame(frame);
        applyGradientToSprite(m_iconSprite, g_config.col1);
        applyGradientToSprite(m_iconSpriteSecondary, g_config.col2);
        applyGradientToSprite(m_iconGlow, g_config.lines);
    }
    void updatePlayerSwingFrame(int frame) {
        PlayerObject::updatePlayerSwingFrame(frame);
        applyGradientToSprite(m_iconSprite, g_config.col1);
        applyGradientToSprite(m_iconSpriteSecondary, g_config.col2);
        applyGradientToSprite(m_iconGlow, g_config.lines);
    }
};

class $modify(AUEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;

        auto btnSpr = ButtonSprite::create("RF", 34, true, "bigFont.fnt", "GJ_button_01.png", 24.f, 0.5f);
        auto btn = CCMenuItemSpriteExtra::create(btnSpr, this, menu_selector(AUEditorUI::onOpenRandomFillBtn));
        btn->setID("artemis13-randomfill-btn"_spr);

        auto menu = CCMenu::create();
        menu->setPosition({48.f, CCDirector::sharedDirector()->getWinSize().height - 45.f});
        menu->addChild(btn);
        this->addChild(menu);

        this->setKeyboardEnabled(true);
        return true;
    }

    void keyDown(enumKeyCodes key) {
        auto kb = CCDirector::sharedDirector()->getKeyboardDispatcher();
        if (key == KEY_M && kb && kb->getAltKeyPressed()) {
            RandomFillPopup::create(m_editorLayer)->show();
            return;
        }
        EditorUI::keyDown(key);
    }

    void onOpenRandomFillBtn(CCObject*) {
        RandomFillPopup::create(m_editorLayer)->show();
    }
};

class $modify(AUEditorPauseLayer, EditorPauseLayer) {
    bool init(LevelEditorLayer* layer) {
        if (!EditorPauseLayer::init(layer)) return false;

        auto spr = ButtonSprite::create("RF / Mod", 75, true, "goldFont.fnt", "GJ_button_04.png", 24.f, 0.5f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(AUEditorPauseLayer::onOpenSettings));
        auto menu = CCMenu::create();
        menu->setPosition({CCDirector::sharedDirector()->getWinSize().width - 65.f, 45.f});
        menu->addChild(btn);
        this->addChild(menu);
        return true;
    }

    void onOpenSettings(CCObject*) {
        ArtemisSettingsPopup::create()->show();
    }
};

class $modify(AUPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto spr = ButtonSprite::create("A13", 45, true, "goldFont.fnt", "GJ_button_04.png", 24.f, 0.5f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(AUPauseLayer::onOpenSettings));
        auto menu = CCMenu::create();
        menu->setPosition({CCDirector::sharedDirector()->getWinSize().width - 55.f, 55.f});
        menu->addChild(btn);
        this->addChild(menu);
    }

    void onOpenSettings(CCObject*) {
        ArtemisSettingsPopup::create()->show();
    }
};

class $modify(AUMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        auto spr = ButtonSprite::create("A13", 42, true, "goldFont.fnt", "GJ_button_04.png", 24.f, 0.5f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(AUMenuLayer::onOpenHub));
        btn->setID("artemis13-info-btn"_spr);

        if (auto profileBtn = this->getChildByIDRecursive("profile-button")) {
            auto menu = CCMenu::create();
            menu->setPosition({profileBtn->getPositionX(), profileBtn->getPositionY() + 42.f});
            menu->addChild(btn);
            this->addChild(menu);
        } else {
            auto menu = CCMenu::create();
            menu->setPosition({45.f, 115.f});
            menu->addChild(btn);
            this->addChild(menu);
        }

        return true;
    }

    void onOpenHub(CCObject*) {
        InfoHubPopup::create()->show();
    }
};
