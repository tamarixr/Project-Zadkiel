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
#include <cmath>
#include <Geode/cocos/label_nodes/CCLabelTTF.h>
#include <Geode/cocos/draw_nodes/CCDrawNode.h>
#include "../core/panel_layout.hpp"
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

inline constexpr cocos2d::ccColor3B white{244,244,244};
inline constexpr cocos2d::ccColor3B muted{160,160,160};
inline constexpr cocos2d::ccColor3B accent{244,244,244};
inline constexpr cocos2d::ccColor3B green{158,223,174};
inline constexpr cocos2d::ccColor3B orange{239,183,121};
inline bool lightTheme() { return Mod::get()->getSavedValue<bool>("panel-light",false); }
inline cocos2d::ccColor4B surface(int shade, unsigned alpha=255) {
    auto v=static_cast<unsigned char>(lightTheme()?255-shade:shade);
    return {v,v,v,static_cast<unsigned char>(alpha)};
}
inline cocos2d::ccColor4F rgba(cocos2d::ccColor4B c) {
    return {c.r/255.f,c.g/255.f,c.b/255.f,c.a/255.f};
}
inline cocos2d::CCDrawNode* rounded(cocos2d::CCNode* parent,float x,float y,float w,float h,
        float radius,cocos2d::ccColor4B tint) {
    auto* n=cocos2d::CCDrawNode::create();
    if(!n) return nullptr;
    radius=std::clamp(radius,0.f,std::min(w,h)*.5f);
    std::array<cocos2d::CCPoint,32> vertices{};
    constexpr float pi=3.14159265358979323846f;
    std::array<cocos2d::CCPoint,4> centers{{{w-radius,radius},{w-radius,h-radius},
        {radius,h-radius},{radius,radius}}};
    for(unsigned corner=0;corner<4;++corner)
        for(unsigned i=0;i<8;++i) {
            float angle=(-.5f+corner*.5f+static_cast<float>(i)/14.f)*pi;
            vertices[corner*8+i]=cocos2d::CCPoint{centers[corner].x+radius*std::cos(angle),
                centers[corner].y+radius*std::sin(angle)};
        }
    n->drawPolygon(vertices.data(),static_cast<unsigned>(vertices.size()),rgba(tint),0.f,{0,0,0,0});
    n->setPosition({x,y});
    parent->addChild(n);
    return n;
}
inline cocos2d::CCDrawNode* rectangle(cocos2d::CCNode* parent,float x,float y,float w,float h,
        cocos2d::ccColor4B tint) {
    return rounded(parent,x,y,w,h,std::min(5.f,h*.5f),tint);
}
inline cocos2d::CCNode* label(cocos2d::CCNode* parent,std::string const& value,
        float x,float y,float scale,cocos2d::ccColor3B tint,float width=0,bool left=false) {
    cocos2d::CCNode* n=nullptr;
    auto* text=cocos2d::CCLabelTTF::create(value.c_str(),"Segoe UI",scale*72.f);
    if(!text || text->getContentSize().width<=0.f)
        text=cocos2d::CCLabelTTF::create(value.c_str(),"Arial",scale*72.f);
    float fit=.5f;
    if(text && text->getContentSize().width>0.f) n=text;
    else {
        n=cocos2d::CCLabelBMFont::create(value.c_str(),"bigFont.fnt");
        fit=scale;
    }
    if(!n) return nullptr;
    n->setAnchorPoint(left?cocos2d::CCPoint{0.f,.5f}:cocos2d::CCPoint{.5f,.5f});
    if(width>0 && n->getContentSize().width>0)
        fit=std::min(fit,width/n->getContentSize().width);
    n->setScale(fit);
    n->setPosition({x,y});
    if(lightTheme()) {
        if(tint.r==tint.g && tint.g==tint.b) {
            auto v=static_cast<unsigned char>(255-tint.r);
            tint={v,v,v};
        } else if(tint.g>tint.r) tint={32,111,65};
        else tint={145,81,18};
    }
    if(auto* ttf=typeinfo_cast<cocos2d::CCLabelTTF*>(n)) ttf->setColor(tint);
    else if(auto* bitmap=typeinfo_cast<cocos2d::CCLabelBMFont*>(n)) bitmap->setColor(tint);
    parent->addChild(n);
    return n;
}
inline cocos2d::CCNode* chip(std::string const& text,float w,float h,bool selected=false,bool enabled=true) {
    auto* node=cocos2d::CCNode::create();
    if(!node) return nullptr;
    node->setContentSize({w,h});
    node->setAnchorPoint({.5f,.5f});
    rounded(node,0,0,w,h,6.f,surface(selected?75:38));
    if(selected) rounded(node,5,2,w-10,1.5f,.7f,surface(220));
    label(node,text,w/2,h/2,.27f,enabled?white:muted,w-6);
    return node;
}
class Panel : public geode::Popup {
    cocos2d::CCNode* body{};
    int page=0;
    std::string notice;
    bool refreshQueued=false;
    static constexpr float width=panelWidth,height=panelHeight;
    PanelPosition position{};
    cocos2d::CCPoint dragOffset{};
    int dragID=-1;
    bool closed=false;

    void place() {
        auto win=cocos2d::CCDirector::sharedDirector()->getWinSize();
        auto fitted=fitPanel(win.width,win.height,position);
        if(fitted.scale<=0) return;
        m_mainLayer->setScale(fitted.scale);
        m_mainLayer->setPosition({fitted.x,fitted.y});
    }
    void saveLayout() {
        auto* mod=Mod::get();
        mod->setSavedValue<double>("panel-x",position.x);
        mod->setSavedValue<double>("panel-y",position.y);
        mod->setSavedValue<double>("panel-scale",position.scale);
        mod->setSavedValue<int>("panel-page",page);
    }
    void restoreLayout() {
        auto* mod=Mod::get();
        position=sanitizePanel({
            static_cast<float>(mod->getSavedValue<double>("panel-x",.5)),
            static_cast<float>(mod->getSavedValue<double>("panel-y",.5)),
            static_cast<float>(mod->getSavedValue<double>("panel-scale",1.)),
        });
        page=std::clamp(mod->getSavedValue<int>("panel-page",0),0,3);
        place();
    }

    void refresh() {
        if (refreshQueued) return;
        refreshQueued=true;
        geode::queueInMainThread([self=geode::Ref<Panel>(this)] {
            self.data()->refreshQueued=false;
            if (!self.data()->closed && self.data()->getParent()) self.data()->render();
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
        item->setScaleMultiplier(.97f);
        item->setTouchPriority(-501);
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
        rectangle(body,16,y-12,392,24,surface(31));
        label(body,title,24,y,.29f,white,158,true);
        label(body,std::move(extra),173,y+4,.22f,muted,126,true);
        rounded(body,174,y-7,112,3,1.5f,surface(60));
        float progress=static_cast<float>(getInt(key)-lo)/static_cast<float>(hi-lo);
        if(progress>0.f) rounded(body,174,y-7,112*std::clamp(progress,0.f,1.f),3,1.5f,surface(210));
        auto val=getInt(key);
        label(body,std::to_string(val),315,y,.36f,accent,37);
        button("-",349,y,26,19,[=,this]{change([=]{setInt(key,std::max(lo,getInt(key)-step));});},false,val>lo);
        button("+",388,y,26,19,[=,this]{change([=]{setInt(key,std::min(hi,getInt(key)+step));});},false,val<hi);
    }
    void toggle(char const* title,char const* key,float x,float y,float w=190.f) {
        bool on=getBool(key);
        rectangle(body,x,y-12,w,24,surface(31));
        label(body,title,x+7,y,.27f,white,w-53,true);
        auto* display=cocos2d::CCNode::create();
        if(!display) return;
        display->setContentSize({36,18});
        display->setAnchorPoint({.5f,.5f});
        rounded(display,0,1,36,16,8.f,surface(on?225:66));
        rounded(display,on?20.f:3.f,3,12,12,6.f,surface(on?32:180));
        auto* item=geode::Button::createWithNode(display,[=,this](geode::Button*) {
            change([=]{setBool(key,!getBool(key));});
        });
        if(item) {
            item->setPosition({x+w-24,y});
            item->setTouchPriority(-501);
            item->setScaleMultiplier(.96f);
            body->addChild(item,2);
        }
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
            rectangle(body,x,28,125,38,surface(31));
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
        rectangle(body,16,27,392,24,surface(31));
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
            rectangle(body,x,166,95,37,surface(31));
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
    void appearance() {
        label(body,"Window",18,194,.37f,white,230,true);
        label(body,"Drag the title bar to move. Position and scale are saved.",18,175,.26f,muted,390,true);
        rectangle(body,16,133,392,29,surface(31));
        label(body,"Interface scale",24,147,.29f,white,155,true);
        label(body,fmt::format("{:.0f}%",position.scale*100.f),306,147,.35f,white,65);
        button("-",349,147,26,21,[this] {
            position.scale=std::max(.65f,position.scale-.1f);
            place();saveLayout();persist();refresh();
        },false,position.scale>.65f);
        button("+",388,147,26,21,[this] {
            position.scale=std::min(1.25f,position.scale+.1f);
            place();saveLayout();persist();refresh();
        },false,position.scale<1.25f);
        rectangle(body,16,99,392,27,surface(31));
        label(body,"Theme",24,112,.29f,white,160,true);
        button("Dark",302,112,76,20,[this]{change([]{Mod::get()->setSavedValue<bool>("panel-light",false);});},!lightTheme());
        button("Light",379,112,66,20,[this]{change([]{Mod::get()->setSavedValue<bool>("panel-light",true);});},lightTheme());
        button("Center window",112,78,186,25,[this]{
            position.x=position.y=.5f;place();saveLayout();persist();refresh();
        });
        button("Reset layout",312,78,186,25,[this]{
            position={};place();saveLayout();persist();refresh();
        });
        label(body,"The panel scales down to fit smaller windows.",18,44,.26f,muted,390,true);
    }
    void render() {
        if(body) body->removeFromParentAndCleanup(true);
        body=cocos2d::CCNode::create();
        if (!body) return;
        body->setPosition({0,0});
        m_mainLayer->addChild(body,5);
        rounded(body,-3,-5,width+6,height+6,12.f,{0,0,0,65});
        rounded(body,0,0,width,height,11.f,surface(61));
        rounded(body,1,1,width-2,height-2,10.f,surface(21));
        rectangle(body,12,235,400,1,surface(55));
        label(body,"zadkiel",20,260,.48f,white,190,true);
        label(body,"input correction",21,246,.23f,muted,190,true);
        rounded(body,190,258,44,2,1.f,surface(88));
        rounded(body,200,253,24,2,1.f,surface(88));
        bool on=getBool("adaptive-early");
        button(on?"Enabled":"Disabled",321,256,90,21,[this]{
            change([]{setBool("adaptive-early",!getBool("adaptive-early"));});
        },on);
        rounded(body,273,253,5,5,2.5f,on?cocos2d::ccColor4B{150,216,169,255}:surface(110));
        button("x",395,257,25,23,[this]{onClose(nullptr);});
        std::array<std::string,4> titles{"Timing","Compatibility","Diagnostics","Appearance"};
        for(int i=0;i<4;++i)
            button(titles[i],65.f+98.f*i,222,94,22,[this,i]{page=i;notice.clear();saveLayout();refresh();},page==i);
        if(page==0) timing();
        else if(page==1) modes();
        else if(page==2) diagnostics();
        else appearance();
        rectangle(body,12,18,400,1,surface(55));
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
        m_closeBtn->setVisible(false);
        m_closeBtn->setEnabled(false);
        m_noElasticity=true;
        restoreLayout();
        render();
        return true;
    }
    bool ccTouchBegan(cocos2d::CCTouch* touch,cocos2d::CCEvent*) override {
        if(closed || !touch) return false;
        auto point=m_mainLayer->convertToNodeSpace(touch->getLocation());
        if(dragID<0 && point.x>=0 && point.x<270 && point.y>=235 && point.y<=height) {
            dragID=touch->getID();
            dragOffset=m_mainLayer->getPosition()-touch->getLocation();
        }
        return true;
    }
    void ccTouchMoved(cocos2d::CCTouch* touch,cocos2d::CCEvent*) override {
        if(!touch || touch->getID()!=dragID) return;
        auto win=cocos2d::CCDirector::sharedDirector()->getWinSize();
        if(win.width<=0 || win.height<=0) return;
        auto center=touch->getLocation()+dragOffset;
        position.x=center.x/win.width;
        position.y=center.y/win.height;
        position=sanitizePanel(position);
        place();
    }
    void finishDrag(cocos2d::CCTouch* touch) {
        if(touch && touch->getID()==dragID) {
            dragID=-1;
            saveLayout();
            persist();
        }
    }
    void ccTouchEnded(cocos2d::CCTouch* touch,cocos2d::CCEvent*) override {finishDrag(touch);}
    void ccTouchCancelled(cocos2d::CCTouch* touch,cocos2d::CCEvent*) override {finishDrag(touch);}
public:
    void show() override {
        geode::Popup::show();
        place();
    }
    static Panel* create() {
        auto* p=new Panel();
        if(p->initPanel()) {p->autorelease();return p;}
        delete p;
        return nullptr;
    }
    void onClose(cocos2d::CCObject* sender) override {
        if(closed) return;
        closed=true;
        dragID=-1;
        saveLayout();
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
    button->setScaleMultiplier(.96f);
    layer->addChild(button,100);
}
}
