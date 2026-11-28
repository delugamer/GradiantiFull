#include <Geode/Geode.hpp>
#include <Geode/modify/GJGarageLayer.hpp>
#include <Geode/modify/SimplePlayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ColorPickPopup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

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

void saveGradientConfig() {
    auto mod = Mod::get();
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

void loadGradientConfig() {
    auto mod = Mod::get();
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
    loadGradientConfig();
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
            m_angleLabel->setString(fmt::format("Angulo: {} deg", static_cast<int>(ch.angle)).c_str());
        }
        if (m_offsetLabel) {
            m_offsetLabel->setString(fmt::format("Desplazamiento: {:.2f}", ch.offset).c_str());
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
        auto& ch = currentChannel();
        ch.enabled = !ch.enabled;
        refreshUI();
    }

    void onPickStartColor(CCObject*) {
        auto& ch = currentChannel();
        auto popup = ColorPickPopup::create(ch.startColor);
        popup->setCallback([this](ccColor4B const& color) {
            currentChannel().startColor = {color.r, color.g, color.b};
            refreshUI();
        });
        popup->show();
    }

    void onPickEndColor(CCObject*) {
        auto& ch = currentChannel();
        auto popup = ColorPickPopup::create(ch.endColor);
        popup->setCallback([this](ccColor4B const& color) {
            currentChannel().endColor = {color.r, color.g, color.b};
            refreshUI();
        });
        popup->show();
    }

    void onSwapColors(CCObject*) {
        auto& ch = currentChannel();
        std::swap(ch.startColor, ch.endColor);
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
        saveGradientConfig();
        if (auto garage = CCScene::get()->getChildByType<GJGarageLayer>(0)) {
            garage->updatePlayerColors();
        }
        Notification::create("Gradientes guardados!", NotificationIcon::Success)->show();
        this->onClose(sender);
    }

    bool init() override {
        if (!Popup::init(400.f, 275.f)) return false;
        this->setTitle("Artemis13 utils - Gradientes");

        auto winSize = m_mainLayer->getContentSize();
        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        m_mainLayer->addChild(menu);

        const char* tabNames[3] = {"Color 1", "Color 2", "Lineas / Glow"};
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

        auto prevText = CCLabelBMFont::create("Vista Previa", "bigFont.fnt");
        prevText->setScale(0.32f);
        prevText->setPosition({72.f, winSize.height / 2.f - 58.f});
        m_mainLayer->addChild(prevText);

        float rightX = 255.f;

        m_enableToggle = CCMenuItemToggler::createWithStandardSprites(
            this, menu_selector(GradiantiFullPopup::onToggleEnable), 0.75f
        );
        m_enableToggle->setPosition({160.f, winSize.height - 92.f});
        menu->addChild(m_enableToggle);

        auto enableLbl = CCLabelBMFont::create("Activar Gradiente", "bigFont.fnt");
        enableLbl->setAnchorPoint({0.f, 0.5f});
        enableLbl->setScale(0.45f);
        enableLbl->setPosition({180.f, winSize.height - 92.f});
        m_mainLayer->addChild(enableLbl);

        m_startColorSpr = CCSprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
        m_startColorSpr->setScale(0.75f);
        auto startBtn = CCMenuItemSpriteExtra::create(m_startColorSpr, this, menu_selector(GradiantiFullPopup::onPickStartColor));
        startBtn->setPosition({175.f, winSize.height - 130.f});
        menu->addChild(startBtn);

        auto startLbl = CCLabelBMFont::create("Inicio", "goldFont.fnt");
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

        auto endLbl = CCLabelBMFont::create("Final", "goldFont.fnt");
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

        auto saveSpr = ButtonSprite::create("Aplicar y Guardar", 130, true, "goldFont.fnt", "GJ_button_01.png", 28.f, 0.65f);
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
// 2. VENTANA DE CONFIRMACION / EDICION DE POST EN EDITOR
// ==========================================
class LevelPostConfirmPopup : public geode::Popup {
protected:
    TextInput* m_messageInput = nullptr;
    CCLabelBMFont* m_counterLabel = nullptr;
    std::string m_defaultText;

    void updateCounter() {
        if (!m_messageInput || !m_counterLabel) return;
        std::string txt = m_messageInput->getString();
        m_counterLabel->setString(fmt::format("Caracteres: {}/140", txt.size()).c_str());
    }

    void onResetText(CCObject*) {
        if (m_messageInput) {
            m_messageInput->setString(m_defaultText);
            updateCounter();
        }
    }

    void onConfirmPost(CCObject* sender) {
        if (!m_messageInput) return;
        std::string finalMsg = m_messageInput->getString();
        if (finalMsg.size() > 140) {
            finalMsg = finalMsg.substr(0, 140);
        }
        clipboard::write(finalMsg);
        Notification::create("Post confirmado y copiado para tu perfil!", NotificationIcon::Success)->show();
        this->onClose(sender);
    }

    bool init(std::string const& levelName, int levelId, std::string const& creatorName, int attempts, int jumps) {
        if (!Popup::init(380.f, 220.f)) return false;
        this->setTitle("Confirmar Post de Nivel");

        auto winSize = m_mainLayer->getContentSize();
        std::string creator = creatorName.empty() ? "Yo" : creatorName;
        m_defaultText = fmt::format(
            "Me pase {} (ID:{}) por {} | Int:{} Saltos:{}",
            levelName, levelId, creator, attempts, jumps
        );
        if (m_defaultText.size() > 140) {
            m_defaultText = m_defaultText.substr(0, 140);
        }

        auto infoLbl = CCLabelBMFont::create("Revisa o modifica el mensaje antes de confirmar:", "bigFont.fnt");
        infoLbl->setScale(0.36f);
        infoLbl->setPosition({winSize.width / 2.f, winSize.height - 52.f});
        m_mainLayer->addChild(infoLbl);

        m_messageInput = TextInput::create(330.f, "Escribe tu mensaje...");
        m_messageInput->setPosition({winSize.width / 2.f, winSize.height - 96.f});
        m_messageInput->setString(m_defaultText);
        m_messageInput->setMaxCharCount(140);
        m_messageInput->setCallback([this](std::string const&) {
            updateCounter();
        });
        m_mainLayer->addChild(m_messageInput);

        m_counterLabel = CCLabelBMFont::create("Caracteres: 0/140", "goldFont.fnt");
        m_counterLabel->setScale(0.45f);
        m_counterLabel->setPosition({winSize.width / 2.f, winSize.height - 132.f});
        m_mainLayer->addChild(m_counterLabel);
        updateCounter();

        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        m_mainLayer->addChild(menu);

        auto resetSpr = ButtonSprite::create("Restaurar", 90, true, "bigFont.fnt", "GJ_button_05.png", 26.f, 0.55f);
        auto resetBtn = CCMenuItemSpriteExtra::create(resetSpr, this, menu_selector(LevelPostConfirmPopup::onResetText));
        resetBtn->setPosition({winSize.width / 2.f - 65.f, 34.f});
        menu->addChild(resetBtn);

        auto confirmSpr = ButtonSprite::create("Confirmar", 105, true, "goldFont.fnt", "GJ_button_01.png", 26.f, 0.6f);
        auto confirmBtn = CCMenuItemSpriteExtra::create(confirmSpr, this, menu_selector(LevelPostConfirmPopup::onConfirmPost));
        confirmBtn->setPosition({winSize.width / 2.f + 65.f, 34.f});
        menu->addChild(confirmBtn);

        return true;
    }

public:
    static LevelPostConfirmPopup* create(std::string const& levelName, int levelId, std::string const& creatorName, int attempts, int jumps) {
        auto ret = new LevelPostConfirmPopup();
        if (ret && ret->init(levelName, levelId, creatorName, attempts, jumps)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

// ==========================================
// 3. HOOKS EN GARAGE, SIMPLEPLAYER, PLAYER Y EDITOR
// ==========================================
class $modify(GFGarageLayer, GJGarageLayer) {
    bool init() {
        if (!GJGarageLayer::init()) return false;

        auto btnSpr = CircleButtonSprite::createWithSpriteFrameName(
            "GJ_paintBtn_001.png", 1.0f, CircleBaseColor::Cyan, CircleBaseSize::Small
        );
        auto btn = CCMenuItemSpriteExtra::create(
            btnSpr, this, menu_selector(GFGarageLayer::onOpenGradiantiFull)
        );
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

class $modify(AULevelEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;

        auto btnSpr = ButtonSprite::create("Post", 40, true, "bigFont.fnt", "GJ_button_01.png", 26.f, 0.55f);
        auto btn = CCMenuItemSpriteExtra::create(
            btnSpr, this, menu_selector(AULevelEditorUI::onOpenPostConfirm)
        );
        btn->setID("artemis13-editor-post-btn"_spr);

        auto menu = CCMenu::create();
        menu->setPosition({48.f, CCDirector::sharedDirector()->getWinSize().height - 45.f});
        menu->addChild(btn);
        this->addChild(menu);

        return true;
    }

    void onOpenPostConfirm(CCObject*) {
        std::string levelName = "Nivel";
        int levelId = 0;
        std::string creatorName = "";
        int attempts = 0;
        int jumps = 0;

        if (m_editorLayer && m_editorLayer->m_level) {
            auto lvl = m_editorLayer->m_level;
            levelName = lvl->m_levelName;
            levelId = lvl->m_levelID.value();
            creatorName = lvl->m_creatorName;
            attempts = lvl->m_attempts.value();
            jumps = lvl->m_jumps.value();
        }

        LevelPostConfirmPopup::create(levelName, levelId, creatorName, attempts, jumps)->show();
    }
};
