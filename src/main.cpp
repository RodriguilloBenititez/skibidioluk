#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/GameManager.hpp>

using namespace geode::prelude;

namespace volume {
    bool active = false;      // el nivel actual usa su propio volumen
    std::string key;          // identificador del nivel actual
    float globalMusic = 1.f;  // volumen general del jugador
    float globalSfx = 1.f;

    FMODAudioEngine* engine() { return FMODAudioEngine::sharedEngine(); }

    void set(float music, float sfx) {
        engine()->setBackgroundMusicVolume(music);
        engine()->setEffectsVolume(sfx);
    }

    void apply(float music, float sfx) {
        if (!active) {
            globalMusic = engine()->m_musicVolume;
            globalSfx = engine()->m_sfxVolume;
            active = true;
        }
        set(music, sfx);
    }

    void restore() {
        if (!active) return;
        set(globalMusic, globalSfx);
        active = false;
    }

    void save() {
        auto mod = Mod::get();
        mod->setSavedValue<bool>("on-" + key, true);
        mod->setSavedValue<double>("music-" + key, engine()->m_musicVolume);
        mod->setSavedValue<double>("sfx-" + key, engine()->m_sfxVolume);
    }

    void load(GJGameLevel* level) {
        // los niveles creados en el editor no tienen ID, se usa el nombre
        key = level->m_levelType == GJLevelType::Editor
            ? "local-" + std::string(level->m_levelName)
            : std::to_string(level->m_levelID.value());

        auto mod = Mod::get();
        if (mod->getSavedValue<bool>("on-" + key, false)) {
            apply(
                static_cast<float>(mod->getSavedValue<double>("music-" + key, 1.0)),
                static_cast<float>(mod->getSavedValue<double>("sfx-" + key, 1.0))
            );
        }
    }
}

class VolumePopup : public Popup {
protected:
    Slider* m_music = nullptr;
    Slider* m_sfx = nullptr;
    CCLabelBMFont* m_musicLabel = nullptr;
    CCLabelBMFont* m_sfxLabel = nullptr;

    bool init() {
        if (!Popup::init(300.f, 210.f)) return false;
        this->setTitle("Volumen de este nivel");

        m_musicLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_musicLabel->setScale(.45f);
        m_mainLayer->addChildAtPosition(m_musicLabel, Anchor::Center, ccp(0, 48));

        m_music = Slider::create(this, menu_selector(VolumePopup::onSlider), .8f);
        m_mainLayer->addChildAtPosition(m_music, Anchor::Center, ccp(0, 26));

        m_sfxLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_sfxLabel->setScale(.45f);
        m_mainLayer->addChildAtPosition(m_sfxLabel, Anchor::Center, ccp(0, -4));

        m_sfx = Slider::create(this, menu_selector(VolumePopup::onSlider), .8f);
        m_mainLayer->addChildAtPosition(m_sfx, Anchor::Center, ccp(0, -26));

        auto reset = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Usar general"),
            this, menu_selector(VolumePopup::onReset)
        );
        m_buttonMenu->addChildAtPosition(reset, Anchor::Bottom, ccp(0, 30));

        this->refresh();
        return true;
    }

    void refreshLabels() {
        auto engine = volume::engine();
        m_musicLabel->setString(
            fmt::format("Musica: {:.0f}%", engine->m_musicVolume * 100.f).c_str()
        );
        m_sfxLabel->setString(
            fmt::format("Efectos: {:.0f}%", engine->m_sfxVolume * 100.f).c_str()
        );
    }

    void refresh() {
        m_music->setValue(volume::engine()->m_musicVolume);
        m_sfx->setValue(volume::engine()->m_sfxVolume);
        this->refreshLabels();
    }

    void onSlider(CCObject*) {
        volume::apply(m_music->getValue(), m_sfx->getValue());
        volume::save();
        this->refreshLabels();
    }

    void onReset(CCObject*) {
        Mod::get()->setSavedValue<bool>("on-" + volume::key, false);
        volume::restore();
        this->refresh();
    }

public:
    void onClose(CCObject* sender) override {
        (void) Mod::get()->saveData(); // escribe al disco de inmediato
        Popup::onClose(sender);
    }

    static VolumePopup* create() {
        auto ret = new VolumePopup();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

class $modify(PlayLayer) {
    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        volume::restore();
        volume::load(level);
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) {
            volume::restore();
            return false;
        }
        return true;
    }

    void onQuit() {
        volume::restore();
        PlayLayer::onQuit();
    }
};

class $modify(VolumePauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto menu = this->getChildByID("right-button-menu");
        if (!menu) return;

        auto button = CCMenuItemSpriteExtra::create(
            CCSprite::create("volume-button.png"_spr),
            this, menu_selector(VolumePauseLayer::onLevelVolume)
        );
        button->setID("level-volume-button"_spr);
        menu->addChild(button);
        menu->updateLayout();
    }

    void onLevelVolume(CCObject*) {
        VolumePopup::create()->show();
    }

    // los deslizadores normales de la pausa tambien actualizan el nivel
    void musicSliderChanged(CCObject* sender) {
        PauseLayer::musicSliderChanged(sender);
        if (volume::active) volume::save();
    }

    void sfxSliderChanged(CCObject* sender) {
        PauseLayer::sfxSliderChanged(sender);
        if (volume::active) volume::save();
    }

    void goEdit() {
        volume::restore();
        PauseLayer::goEdit();
    }
};

// evita que el volumen de un nivel se guarde como volumen general
class $modify(GameManager) {
    void encodeDataTo(DS_Dictionary* dict) {
        if (!volume::active) return GameManager::encodeDataTo(dict);

        float music = volume::engine()->m_musicVolume;
        float sfx = volume::engine()->m_sfxVolume;

        volume::set(volume::globalMusic, volume::globalSfx);
        m_bgVolume = volume::globalMusic;
        m_sfxVolume = volume::globalSfx;

        GameManager::encodeDataTo(dict);

        volume::set(music, sfx);
        m_bgVolume = music;
        m_sfxVolume = sfx;
    }
};
