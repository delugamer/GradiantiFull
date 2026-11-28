#include <Geode/Geode.hpp>
#include <Geode/modify/GJGarageLayer.hpp>
#include <Geode/modify/SimplePlayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ColorPickPopup.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

// ==========================================
// ESTRUCTURA Y CONFIGURACION DE GRADIENTES
// ==========================================
struct ChannelGradient {
    bool enabled = false;
    ccColor3B startColor = {255, 0, 128};
    ccColor3B endColor = {0, 220, 255};
    float angle = 90.0f;     // 0 a 360 grados
    float offset = 0.0f;     // -0.5 a 0.5
};

struct GradientConfig {
    ChannelGradient col1;
    ChannelGradient col2;
    ChannelGradient lines;   // Glow / Contorno / Lineas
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

// ==========================================
// APLICACION SEGURA DE GRADIENTE (SIN SHADER GLSL)
// ==========================================
static ccColor3B lerpColor3B(ccColor3B a, ccColor3B b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto r = static_cast<GLubyte>(a.r + (b.r - a.r) * t);
    auto g = static_cast<GLubyte>(a.g + (b.g - a.g) * t);
    auto bl = static_cast<GLubyte>(a.b + (b.b - a.b) * t);
    return {r, g, bl};
}

void applyGradientToSprite(CCSprite* sprite, ChannelGradient const& ch) {
    if (!sprite || !ch.enabled) return;

    // Calcula un factor t entre 0 y 1 usando angulo y desplazamiento
    // sin compilar shaders GLSL externos que puedan fallar en drivers AMD.
    float rad = ch.angle * 3.14159265f / 180.0f;
    float dirMix = (std::cos(rad) + std::sin(rad)) * 0.25f + 0.5f + ch.offset;
    ccColor3B blended = lerpColor3B(ch.startColor, ch.endColor, dirMix);
    sprite->setColor(blended);
}

void applyConfigToSimplePlayer(SimplePlayer* player, GradientConfig const& cfg) {
    if (!player) return;
    applyGradientToSprite(player->m_firstLayer, cfg.col1);
    applyGradientToSprite(player->m_secondLayer, cfg.col2);
    applyGradientToSprite(player->m_outlineSprite, cfg.lines);
    applyGradientToSprite(player->m_detailSprite, cfg.lines);
}

// ==========================================
// POPUP DE PERSONALIZACION: GRADIANTIFULL
// ==========================================
class GradiantiFullPopup : public geode::Popup {
protected:
    int m_activeTab = 0; // 0 = Color 1, 1 = Color 2, 2 = Lineas/Glow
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

        if (m_enableToggle) {
            m_enableToggle->toggle(ch.enabled);
        }
        if (m_startColorSpr) {
            m_startColorSpr->setColor(ch.startColor);
        }
        if (m_endColorSpr) {
            m_endColorSpr->setColor(ch.endColor);
        }
        if (m_angleSlider) {
            m_angleSlider->setValue(ch.angle / 360.0f);
        }
        if (m_offsetSlider) {
            m_offsetSlider->setValue(ch.offset + 0.5f);
        }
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

        this->setTitle("GradiantiFull - por Artemis13");

        auto winSize = m_mainLayer->getContentSize();
        auto menu = CCMenu::create();
        menu->setPosition({0, 0});
        m_mainLayer->addChild(menu);

        // Pestanas: Color 1, Color 2, Lineas/Glow
        const char* tabNames[3] = {"Color 1", "Color 2", "Lineas / Glow"};
        for (int i = 0; i < 3; ++i) {
            auto spr = ButtonSprite::create(tabNames[i], 85, true, "goldFont.fnt", "GJ_button_04.png", 26.f, 0.6f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(GradiantiFullPopup::onTab));
            btn->setTag(i);
            btn->setPosition({winSize.width / 2.f + (i - 1) * 115.f, winSize.height - 52.f});
            menu->addChild(btn);
            m_tabButtons.push_back(btn);
        }

        // Vista previa del icono a la izquierda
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

        // Panel derecho de controles
        float rightX = 255.f;

        // Activar gradiente en esta capa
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

        // Boton Color Inicio
        m_startColorSpr = CCSprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
        m_startColorSpr->setScale(0.75f);
        auto startBtn = CCMenuItemSpriteExtra::create(m_startColorSpr, this, menu_selector(GradiantiFullPopup::onPickStartColor));
        startBtn->setPosition({175.f, winSize.height - 130.f});
        menu->addChild(startBtn);

        auto startLbl = CCLabelBMFont::create("Inicio", "goldFont.fnt");
        startLbl->setScale(0.45f);
        startLbl->setPosition({175.f, winSize.height - 152.f});
        m_mainLayer->addChild(startLbl);

        // Boton Invertir Colores
        auto swapSpr = ButtonSprite::create("<->", 35, true, "bigFont.fnt", "GJ_button_05.png", 24.f, 0.5f);
        auto swapBtn = CCMenuItemSpriteExtra::create(swapSpr, this, menu_selector(GradiantiFullPopup::onSwapColors));
        swapBtn->setPosition({245.f, winSize.height - 130.f});
        menu->addChild(swapBtn);

        // Boton Color Fin
        m_endColorSpr = CCSprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
        m_endColorSpr->setScale(0.75f);
        auto endBtn = CCMenuItemSpriteExtra::create(m_endColorSpr, this, menu_selector(GradiantiFullPopup::onPickEndColor));
        endBtn->setPosition({315.f, winSize.height - 130.f});
        menu->addChild(endBtn);

        auto endLbl = CCLabelBMFont::create("Final", "goldFont.fnt");
        endLbl->setScale(0.45f);
        endLbl->setPosition({315.f, winSize.height - 152.f});
        m_mainLayer->addChild(endLbl);

        // Slider Angulo
        m_angleLabel = CCLabelBMFont::create("Angulo: 90 deg", "bigFont.fnt");
        m_angleLabel->setScale(0.38f);
        m_angleLabel->setPosition({rightX, winSize.height - 174.f});
        m_mainLayer->addChild(m_angleLabel);

        m_angleSlider = Slider::create(this, menu_selector(GradiantiFullPopup::onAngleChanged), 0.7f);
        m_angleSlider->setPosition({rightX, winSize.height - 190.f});
        m_mainLayer->addChild(m_angleSlider);

        // Slider Desplazamiento
        m_offsetLabel = CCLabelBMFont::create("Desplazamiento: 0.00", "bigFont.fnt");
        m_offsetLabel->setScale(0.38f);
        m_offsetLabel->setPosition({rightX, winSize.height - 212.f});
        m_mainLayer->addChild(m_offsetLabel);

        m_offsetSlider = Slider::create(this, menu_selector(GradiantiFullPopup::onOffsetChanged), 0.7f);
        m_offsetSlider->setPosition({rightX, winSize.height - 228.f});
        m_mainLayer->addChild(m_offsetSlider);

        // Boton Aplicar y Guardar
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
// HOOKS EN EL JUEGO (GARAGE, SIMPLEPLAYER, PLAYER)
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
        btn->setID("gradiantifull-btn"_spr);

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
