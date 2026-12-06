#pragma once
#include <Geode/Geode.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/PlayerObject.hpp>
#include <Geode/binding/UILayer.hpp>
#include <algorithm>
#include <cmath>
#include <string>
#include "../core/correction_feedback.hpp"

namespace zadkiel::feedback {
using namespace geode::prelude;
constexpr int tag = 0x5a4446;
inline bool enabled() {
    return Mod::get()->getSettingValue<bool>("correction-popups");
}
inline cocos2d::ccColor3B color(unsigned ticks) {
    switch (correctionColor(ticks)) {
        case CorrectionColor::green: return {100, 235, 125};
        case CorrectionColor::yellow: return {255, 224, 85};
        case CorrectionColor::orange: return {255, 154, 60};
        case CorrectionColor::red: return {255, 75, 85};
    }
    return {255,255,255};
}
inline void clear(PlayLayer& play) {
    if (auto* ui = play.m_uiLayer)
        if (auto* node = ui->getChildByTag(tag)) ui->removeChild(node, true);
}
inline void show(PlayLayer& play, unsigned ticks) {
    if (!enabled() || !ticks || ticks > 24 || !play.m_uiLayer || !play.m_player1 ||
        play.m_player1->m_isDead || play.m_isPaused || play.m_hasCompletedLevel) return;
    auto* ui = play.m_uiLayer;
    auto* player = play.m_player1;
    auto* parent = player->getParent();
    if (!parent) return;
    auto pos = ui->convertToNodeSpace(parent->convertToWorldSpace(player->getPosition()));
    auto size = cocos2d::CCDirector::sharedDirector()->getWinSize();
    if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || size.width < 40 || size.height < 60) return;
    pos.x = std::clamp(pos.x + 12.f, 18.f, size.width - 18.f);
    pos.y = std::clamp(pos.y + 24.f, 18.f, size.height - 42.f);
    auto* root = ui->getChildByTag(tag);
    if (!root) {
        root = cocos2d::CCNode::create();
        if (!root) return;
        ui->addChild(root, 101, tag);
    }
    if (root->getChildrenCount() >= 8) return;
    auto value = "-" + std::to_string(ticks);
    auto* label = cocos2d::CCLabelBMFont::create(value.c_str(), "bigFont.fnt");
    if (!label) return;
    label->setPosition(pos);
    label->setScale(0.20f);
    label->setColor(color(ticks));
    root->addChild(label);
    auto* pop = cocos2d::CCScaleTo::create(0.10f, 0.46f);
    auto* settle = cocos2d::CCScaleTo::create(0.10f, 0.36f);
    auto* rise = cocos2d::CCMoveBy::create(0.65f, {0.f, 22.f});
    auto* fade = cocos2d::CCSequence::create(cocos2d::CCDelayTime::create(0.18f),
        cocos2d::CCFadeOut::create(0.47f), nullptr);
    auto* scale = cocos2d::CCSequence::create(pop, settle, nullptr);
    auto* animation = cocos2d::CCSpawn::create(rise, fade, scale, nullptr);
    label->runAction(cocos2d::CCSequence::create(animation, cocos2d::CCRemoveSelf::create(true), nullptr));
}
}
