#pragma once
#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/Button.hpp>
#include <Geode/loader/Loader.hpp>
#include <Geode/utils/cocos.hpp>
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include "../core/presets.hpp"

namespace zadkiel::panel {
using namespace geode::prelude;

struct Stats {
    unsigned inputs{}, probes{}, delivered{}, fallbacks{}, matches{}, mismatches{}, largest{};
    std::uint64_t totalTicks{};
    float dt{};
    std::string status;
};
Stats readStats();

constexpr std::array<char const*,5> featureKeys{
    "extended-modes","basic-interactions","linked-dual","static-slopes","portal-boundaries"
};
inline bool getBool(char const* key) { return Mod::get()->getSettingValue<bool>(key); }
inline int getInt(char const* key) { return static_cast<int>(Mod::get()->getSettingValue<std::int64_t>(key)); }
inline void setBool(char const* key, bool value) { Mod::get()->setSettingValue<bool>(key,value); }
inline void setInt(char const* key, int value) { Mod::get()->setSettingValue<std::int64_t>(key,value); }
inline Profile current() {
    int flags = 0;
    for (unsigned i=0; i<featureKeys.size(); ++i)
        if (getBool(featureKeys[i])) flags |= 1 << i;
    return {getBool("adaptive-early"),getInt("early-window"),getInt("survival-horizon"),
        getInt("prediction-budget"),flags};
}
inline void apply(Profile p) {
    if (!valid(p)) return;
    setBool("adaptive-early",false);
    setInt("early-window",p.window);
    setInt("survival-horizon",p.horizon);
    setInt("prediction-budget",p.budget);
    for (unsigned i=0; i<featureKeys.size(); ++i) setBool(featureKeys[i],(p.features & (1 << i)) != 0);
    setBool("delay-test",false);
    setBool("script-test",false);
    setBool("require-trajectory",false);
    setBool("adaptive-early",p.enabled);
}
inline std::string slotKey(unsigned i) { return "profile-slot-" + std::to_string(i); }
inline std::optional<Profile> slot(unsigned i) {
    if (i>=3) return std::nullopt;
    return decodeProfile(Mod::get()->getSavedValue<std::string>(slotKey(i),""));
}
inline void saveSlot(unsigned i) {
    if (i<3) Mod::get()->setSavedValue<std::string>(slotKey(i),encodeProfile(current()));
}
inline void persist() { (void)Mod::get()->saveData(); }

inline constexpr cocos2d::ccColor3B white{239,240,246};
inline constexpr cocos2d::ccColor3B muted{160,166,183};
inline constexpr cocos2d::ccColor3B accent{155,205,255};
inline constexpr cocos2d::ccColor3B green{123,224,164};
inline constexpr cocos2d::ccColor3B orange{255,182,107};

inline cocos2d::CCLayerColor* rectangle(cocos2d::CCNode* parent, float x,float y,float w,float h,
                                          cocos2d::ccColor4B tint) {
    auto* n=cocos2d::CCLayerColor::create(tint,w,h);
    if (!n) return nullptr;
    n->setPosition({x,y});
    parent->addChild(n);
    return n;
}
inline cocos2d::CCLabelBMFont* label(cocos2d::CCNode* parent,std::string const& value,
        float x,float y,float scale,cocos2d::ccColor3B tint,float width=0,bool left=false) {
    auto* n=cocos2d::CCLabelBMFont::create(value.c_str(),"bigFont.fnt");
    if (!n) return nullptr;
    n->setAnchorPoint(left?cocos2d::CCPoint{0.f,.5f}:cocos2d::CCPoint{.5f,.5f});
    if (width>0 && n->getContentSize().width>0)
        scale=std::min(scale,width/n->getContentSize().width);
    n->setScale(scale);
    n->setPosition({x,y});
    n->setColor(tint);
    parent->addChild(n);
    return n;
}
inline cocos2d::CCNode* chip(std::string const& text,float w,float h,bool selected=false,bool enabled=true) {
    auto* node=cocos2d::CCNode::create();
    if (!node) return nullptr;
    node->setContentSize({w,h});
    node->setAnchorPoint({.5f,.5f});
    rectangle(node,0,0,w,h,selected?cocos2d::ccColor4B{55,78,105,255}:cocos2d::ccColor4B{37,41,53,255});
    if (selected) rectangle(node,0,0,w,1.5f,{155,205,255,255});
    label(node,text,w/2,h/2,.27f,enabled?(selected?accent:white):muted,w-6);
    return node;
}
class Panel : public geode::Popup {
    cocos2d::CCNode* body{};
    int page=0;
    std::string notice;
    bool refreshQueued=false;
    static constexpr float width=424.f,height=276.f;

    void refresh() {
        if (refreshQueued) return;
        refreshQueued=true;
        geode::queueInMainThread([self=geode::Ref<Panel>(this)] {
            self.data()->refreshQueued=false;
            if (self.data()->getParent()) self.data()->render();
        });
    }
    void button(std::string const& title,float x,float y,float w,float h,
                std::function<void()> action,bool selected=false,bool enabled=true) {
        auto* display=chip(title,w,h,selected,enabled);
        if (!display) return;
        auto* item=geode::Button::createWithNode(display,[action=std::move(action)](geode::Button*) {
            action();
        });
        if (!item) return;
        item->setPosition({x,y});
        item->setScaleMultiplier(.95f);
        item->setEnabled(enabled);
        body->addChild(item,2);
    }
    void change(std::function<void()> action,std::string message={}) {
        action();
        notice=std::move(message);
        persist();
        refresh();
    }
    void adjust(char const* title,char const* key,int step,int lo,int hi,float y,std::string extra) {
        rectangle(body,16,y-12,392,24,{26,29,39,255});
        label(body,title,24,y,.29f,white,158,true);
        label(body,std::move(extra),194,y,.25f,muted,100,true);
        auto val=getInt(key);
        label(body,std::to_string(val),315,y,.36f,accent,37);
        button("-",349,y,26,19,[=,this]{change([=]{setInt(key,std::max(lo,getInt(key)-step));});},false,val>lo);
        button("+",388,y,26,19,[=,this]{change([=]{setInt(key,std::min(hi,getInt(key)+step));});},false,val<hi);
    }
    void toggle(char const* title,char const* key,float x,float y,float w=190.f) {
        bool on=getBool(key);
        rectangle(body,x,y-12,w,24,{26,29,39,255});
        label(body,title,x+7,y,.27f,white,w-53,true);
        button(on?"ON":"OFF",x+w-25,y,42,18,[=,this]{
            change([=]{setBool(key,!getBool(key));});
        },on);
    }
    void timing() {
        auto p=current();
        int selected=presetIndex(p);
        for (unsigned i=0;i<presets.size();++i)
            button(std::string(presets[i].name),52.f+i*80.f,196,75,23,[this,i]{
                change([i]{apply(presets[i].values);},"Preset applied");
            },selected==static_cast<int>(i));
        auto active=selected>=0?std::string(presets[static_cast<unsigned>(selected)].name):"Custom";
        label(body,p.enabled?"Active: "+active:"Correction disabled",18,175,.27f,p.enabled?green:muted,205,true);
        label(body,fmt::format("{:.1f} ms max delay",p.window*1000.f/240.f),347,175,.26f,accent,132);
        adjust("Early window","early-window",1,0,24,153,"ticks");
        adjust("Survival horizon","survival-horizon",4,1,120,125,fmt::format("{:.0f} ms",p.horizon*1000.f/240.f));
        adjust("Search budget","prediction-budget",1,1,10,97,"milliseconds");
        label(body,"Custom profiles",19,76,.29f,white,180,true);
        for (unsigned i=0;i<3;++i) {
            float x=17.f+132.f*i;
            bool exists=slot(i).has_value();
            rectangle(body,x,28,125,38,{26,29,39,255});
            label(body,fmt::format("Slot {}  {}",i+1,exists?"saved":"empty"),x+62.5f,57,.23f,muted,115);
            button("Load",x+33,39,53,17,[this,i]{
                if(auto p=slot(i)) change([p]{apply(*p);},fmt::format("Loaded slot {}",i+1));
            },false,exists);
            button("Save",x+92,39,53,17,[this,i]{
                change([i]{saveSlot(i);},fmt::format("Saved slot {}",i+1));
            });
        }
    }
    void modes() {
        label(body,"Compatibility",18,194,.36f,white,220,true);
        label(body,"Experimental - unsupported contacts use raw input.",18,175,.25f,muted,388,true);
        toggle("Other gamemodes","extended-modes",16,152);
        toggle("Orbs and pads","basic-interactions",218,152);
        toggle("Linked dual","linked-dual",16,124);
        toggle("Static slopes","static-slopes",218,124);
        toggle("Portal boundaries","portal-boundaries",16,96);
        toggle("Correction popups","correction-popups",218,96);
        toggle("Adaptive correction","adaptive-early",16,68);
        toggle("Prediction HUD","show-overlay",218,68);
        rectangle(body,16,27,392,24,{26,29,39,255});
        label(body,"Portal transitions, dynamic effects and platformer remain limited.",24,39,.24f,muted,376,true);
    }
    void diagnostics() {
        auto s=readStats();
        std::array<std::pair<std::string,std::string>,4> values{{
            {"Inputs",std::to_string(s.inputs)},{"Probes",std::to_string(s.probes)},
            {"Delivered",std::to_string(s.delivered)},{"Fallbacks",std::to_string(s.fallbacks)}
        }};
        for(unsigned i=0;i<values.size();++i) {
            float x=16.f+i*99.f;
            rectangle(body,x,166,95,37,{26,29,39,255});
            label(body,values[i].first,x+47.5f,194,.24f,muted,88);
            label(body,values[i].second,x+47.5f,178,.37f,i==2?green:accent,88);
        }
        label(body,s.status,18,153,.28f,orange,390,true);
        auto mean=s.delivered?static_cast<double>(s.totalTicks)/s.delivered:0.;
        label(body,fmt::format("Avg {:.1f}t  Max {}t  Native dt {:.4f}  Check {}/{}",mean,s.largest,s.dt,s.matches,s.mismatches),
            18,136,.24f,muted,390,true);
        toggle("Trajectory audit","trajectory-audit",16,114);
        toggle("Require matches","require-trajectory",218,114);
        toggle("Snapshot audit","snapshot-audit",16,86);
        toggle("Verbose trace","verbose-trace",218,86);
        toggle("Historical audit","late-replay-audit",16,58);
        toggle("Fixed delay test","delay-test",218,58);
        toggle("Restore test","transaction-restore-test",16,30);
        toggle("Scripted test","script-test",218,30);
    }
    void render() {
        if(body) body->removeFromParentAndCleanup(true);
        body=cocos2d::CCNode::create();
        if (!body) return;
        body->setPosition({0,0});
        m_mainLayer->addChild(body,5);
        rectangle(body,0,0,width,height,{17,19,27,255});
        rectangle(body,12,235,400,1,{53,60,78,255});
        label(body,"ZADKIEL",24,252,.53f,white,192,true);
        label(body,"INPUT CORRECTION",340,252,.23f,muted,130);
        std::array<std::string,3> titles{"Timing","Compatibility","Diagnostics"};
        for(int i=0;i<3;++i)
            button(titles[i],81.f+131.f*i,222,126,22,[this,i]{page=i;notice.clear();refresh();},page==i);
        if(page==0) timing();
        else if(page==1) modes();
        else diagnostics();
        rectangle(body,12,18,400,1,{53,60,78,255});
        std::string status=notice;
        if(status.empty()) {
            if(getBool("script-test") || getBool("delay-test")) status="Diagnostic input test overrides adaptive correction.";
            else if(getBool("require-trajectory")) status="Correction waits for matching trajectory samples.";
            else status=page==2?"Practice mode only for restoration and replay tests.":"Normal and practice mode. Assisted runs.";
        }
        label(body,status,212,9,.22f,muted,397);
    }
    bool initPanel() {
        if(!geode::Popup::init(width,height)) return false;
        m_bgSprite->setVisible(false);
        render();
        return true;
    }
public:
    static Panel* create() {
        auto* p=new Panel();
        if(p->initPanel()) {p->autorelease();return p;}
        delete p;
        return nullptr;
    }
    void onClose(cocos2d::CCObject* sender) override {
        persist();
        geode::Popup::onClose(sender);
    }
};
inline void attach(cocos2d::CCLayer* layer) {
    if(!layer || layer->getChildByID("zadkiel-launcher")) return;
    auto* display=chip("Zadkiel",76,23);
    if(!display) return;
    auto* button=geode::Button::createWithNode(display,[](geode::Button*) {
        if(auto* panel=Panel::create()) panel->show();
    });
    if(!button) return;
    button->setID("zadkiel-launcher");
    button->setPosition({47.f,56.f});
    layer->addChild(button,100);
}
}
