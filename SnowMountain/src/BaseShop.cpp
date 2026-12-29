#include "BaseShop.h"
#include "Multiplayer.h"
#include "Climb.h"
#include "Landscape.h"
#include "MountainUI.h"
#include "Progression.h"
#include "Settings.h"
#include "Trial.h"
#include "Wind.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

// 商品货架和背包共用图标。指南针、头灯与山峰和天气图标分开绘制。
void ShopIcon(int i,float x,float y,float size,Color c)
{
    if (frontMenu && i>=0 && i<6) { DrawEmblem(Emblem(i),x,y,size,c); return; }
    if (i<4) { SymbolUI(i,x,y,size,c); return; }
    auto p=[&](float a,float b){ return UIPos(x+a*size,y+b*size); };
    float r=scaleUI*size;
    if (i==4)
    {
        DrawCircleV(p(.5f,.5f),r*.46f,c);
        DrawCircleV(p(.5f,.5f),r*.395f,ink);
        DrawTriangle(p(.71f,.17f),p(.39f,.44f),p(.61f,.56f),paper);
        DrawTriangle(p(.29f,.83f),p(.61f,.56f),p(.39f,.44f),c);
        DrawCircleV(p(.5f,.5f),r*.06f,gold);
    }
    else
    {
        Box(x,y+size*.35f,size,size*.34f,c);
        DrawCircleV(p(.5f,.51f),r*.36f,c);
        DrawCircleV(p(.5f,.51f),r*.287f,ink);
        DrawCircleV(p(.5f,.51f),r*.196f,paper);
        DrawCircleV(p(.45f,.45f),r*.075f,WHITE);
    }
}

bool packing=false;
static int bagItem=-1;
// 旧 bagKey、bagPad、bagBinding 用于单个物资改键，现由整条快捷栏统一控制。
static const char* bagNote="";

void OpenClimbBackpack()
{
    screen=Backpack;
    bagItem=-1;
    // bagBinding=false; 已取消逐件改键弹窗。
    bagNote="";
    EnableCursor();
}

// 基地内选择装备、预览下一级并单独确认，售出后保留升级等级。
static bool DrawWorkshop(bool trial)
{
    static int slot=PackStraps;
    static const char* receipt="";
    const char* names[]={"登山背包","帐篷","保暖衣","头灯"};
    const char* stats[]={"负重影响减缓","露营体力恢复加成","穿上后失温减缓","满电照明时间"};
    const char* notes[]={"背包仍为 10 kg，负重对步速和体力的影响更小。","扎营时恢复更快，夜间仍需注意体温。",
        "穿上后生效，可减缓风雪和湖面寒潮引起的失温。","每次出发充满电，仅开灯时耗电。"};
    const Color tint[]={teal,gold,accents[1],accents[5]};
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{4,13,23,192});
    MenuPanel(196,82,888,556,Banner::Camp,80,.13f);
    DrawMenuHeading(234,108,"装备升级",33);
    Label(433,121,TextFormat("完成不同委托    %d / 20",TotalJobs()),18,teal);
    GoldCoin(850,132,12);
    Label(874,118,TextFormat("%d 金币",coins),22,gold);
    Box(234,164,808,1,Fade(muted,.3f));
    for (int i=0;i<GearCount;i++)
    {
        float y=186+i*89.f;
        Rectangle card=RectUI(234,y,270,79);
        bool over=UIHit(card);
        if (over && MenuClick()) { slot=i; receipt=""; uiClick.store(true); }
        Box(234,y,270,79,i==slot?ColorLerp(panel,tint[i],.15f):panel);
        DrawInk(Ink::Frame,234,y,270,79,i==slot?apricot:over?ivory:Fade(muted,.18f));
        if (i==PackStraps) { SymbolUI(BagIcon,254,y+20,38,tint[i]); }
        else if (i==TentLining)
        {
            // 旧三角轮廓替换为手绘雪峰徽记。
            DrawEmblem(Emblem::Peak,251,y+17,44,tint[i]);
        }
        else { ShopIcon(i==CoatLining?3:5,252,y+18,42,tint[i]); }
        Label(311,y+12,names[i],22,paper);
        Label(441,y+16,TextFormat("LV %d",gearLevel[i]),16,tint[i]);
        for (int n=0;n<maxGearLevel;n++) { Box(312+n*56.f,y+53,51,5,n<gearLevel[i]?tint[i]:Fade(muted,.22f)); }
    }
    int level=gearLevel[slot];
    bool full=level==maxGearLevel;
    int cost=full?0:upgradePrice[level],required=full?0:upgradeJobs[level];
    bool missing=(slot==CoatLining && !pack[3]) || (slot==LampCell && !pack[5]);
    const char* unit=slot==LampCell?" 秒":"%";
    Box(525,186,517,346,{11,26,40,255});
    DrawBanner(Banner::Survey,525,186,517,90);
    Label(556,209,names[slot],29,paper);
    Label(940,218,TextFormat("LV %d",level),19,tint[slot]);
    Label(556,261,stats[slot],19,muted);
    Label(556,292,TextFormat("%d%s",GearEffect(slot,level),unit),37,paper);
    if (!full)
    {
        Label(714,302,">",24,muted);
        Label(770,292,TextFormat("%d%s",GearEffect(slot,level+1),unit),37,tint[slot]);
        GoldCoin(928,312,10);
        Label(948,297,TextFormat("%d",cost),23,gold);
    }
    Label(556,355,notes[slot],17,muted);
    Box(556,395,455,1,Fade(muted,.22f));
    const char* state=trial?"试玩仅预览":full?"已达最高级":missing?"请先购买该装备":
        TotalJobs()<required?TextFormat("需完成 %d 项不同委托",required):coins<cost?"金币不足":nullptr;
    Label(556,409,receipt[0]?receipt:full?"升级已完成":coins<cost?TextFormat("还差 %d 金币",cost-coins):
        TextFormat("升级后余额    %d 金币",coins-cost),17,teal);
    if (Button(555,454,456,54,state?state:TextFormat("确认升级    /    %d 金币",cost),true,!state))
    {
        receipt=UpgradeGear(slot)?"升级成功，所有山峰生效":"存档失败，升级已取消";
    }
    Label(235,574,"升级对所有山峰生效，售出再购入仍保留。",17,muted);
    if (Button(826,557,216,52,TextFormat("返回补给站   %s",Shortcut(ActBack))) || MenuBack()) { receipt=""; return true; }
    return false;
}

bool terrainLoadFailed=false;

bool DrawBaseShop(int choice)
{
    static int selected=0,quantity=1;
    // 背包叠加在商店上方，屏蔽下层按钮的悬停和点击。
    // static bool selling=false;
    static bool bagOpen=false;
    static bool confirming=false;
    static bool workshop=false;
    bool trial=!MountainUnlocked(choice);
    int fee=trial?trialAreas[choice].price:0;
    auto shopButton=[](float x,float y,float w,float h,const char* title,bool accent=false,bool enabled=true)
    {
        return Button(x,y,w,h,title,accent,enabled,!bagOpen && !confirming && !workshop);
    };
    static char receipt[160]={};
    if (terrainLoadFailed)
    {
        terrainLoadFailed=false;
        std::snprintf(receipt,sizeof(receipt),"山体加载失败，请检查游戏文件");
    }
    if (trialPaymentFailed)
    {
        trialPaymentFailed=false;
        std::snprintf(receipt,sizeof(receipt),"入场费未扣除，请检查存档目录");
    }
    const char* units[]={"根","瓶","包","件","台","盏"};
    const char* benefits[]={"补充 32 点体力","体温回升 1.4°C","生火取暖 24 秒","减缓 38% 失温","查看峰顶方位","照亮前方山路"};
    const char* tips[]={"体力不足时食用，体力已满时不消耗。","低温时饮用，每瓶可用一次。","点燃后留在火堆附近，休息时也能取暖。",
        "穿上后持续保暖，可重复穿戴。","仅指示方位，遇到断崖请绕行。","每次出发充满电，可连续照明 3 分钟。"};
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{6,17,21,75});
    DrawInk(Ink::Line,55,94,1168,3,Fade(sage,.36f));
    // Esc 优先关闭最上层弹窗。
    if (shopButton(55,31,132,44,"返回选山") || (!bagOpen && !confirming && !workshop && MenuBack()))
    {
        // packing=false; quantity=1; receipt[0]=0;
        packing=false; quantity=1; receipt[0]=0;
        return false;
    }
    DrawMenuHeading(215,22,trial?"试玩补给站":"基地补给站",36);
    Label(219,67,"B A S E   C A M P    /    S U P P L Y",13,gold);
    // 山名作为主标题，海拔和时间单独排在下方。
    // SymbolUI(PeakIcon,639,35,32,paper);
    // Label(682,39,TextFormat("%s   %d m    /    09:00 出发",routes[choice].name,routes[choice].peak),21);
    // 山峰信息整体对齐 1280 宽设计画布的中心。
    DrawInk(Ink::Brush,483,8,314,84,Fade(ink,.90f));
    float titleX=640-(56+MeasureTextEx(uiFont,routes[choice].name,50,1).x)*.5f;
    SymbolUI(PeakIcon,titleX,16,44,paper);
    DrawMenuHeading(titleX+56,12,routes[choice].name,50);
    CenterText(640,64,TextFormat("%d m    /    09:00 出发",routes[choice].peak),21,muted);
    bool docked=settings.showFPS && statsDocked;
    float walletX=docked?800.f:1030.f;
    Box(walletX,27,193,54,ink);
    GoldCoin(walletX+31,54,14);
    CenterText(walletX+114,38,TextFormat("%d 金币",coins),25,gold);

    DrawInk(Ink::Panel,51,99,1176,71,{15,35,39,235});
    // if (!selling)
    {
        Label(76,122,"天气",20,muted);
        const char* forecasts[]={"自动","晴天","阴天","大雾","暴风雪"};
        for (int j=0;j<5;j++)
        {
            if (shopButton(140+j*94.f,113,86,42,forecasts[j],departureWeather==j-1)) { departureWeather=j-1; }
        }
        const char* effects[]={
            "天气随时间和海拔变化，越过雪线后风雪渐强，体温下降更快。",
            "风小，视野清晰，行进更省体力。高海拔处仍会失温。",
            "气温比晴天低，行进稍慢，停下休息时体温下降更快。",
            "能见度低，远处路旗难以看清，行进变慢，体力消耗增加。",
            "强风吹雪遮挡视线，体力消耗大，失温快，露天休息恢复更慢。"
        };
        const char* effect=effects[departureWeather+1];
        float size=docked?fminf(17,17*346/MeasureTextEx(uiFont,effect,17,1).x):17;
        Label(626,124,effect,size,muted);
    }
    // else
    // {
    // float weight=Weight(pack);
    // SymbolUI(BagIcon,76,117,32,teal);
    // Label(122,120,TextFormat("负重  %.2f / 10 kg",weight),21,weight>10.001f?gold:teal);
    // Meter(335,132,231,weight/10,teal);
    // Label(600,123,TextFormat("步速 -%.0f%%    体力消耗 +%.0f%%",weight*loadSlow*100,weight*loadCost*100),18,muted);
    // Label(953,123,"售出可收回一半金币",18,gold);
    // }

    Label(57,184,"补给货架",24,paper);
    // 选中状态和右栏实物插图已说明浏览关系。
    // Label(190,189,"选择商品查看详情",16,muted);
    DrawInk(Ink::Line,175,197,564,2,Fade(ivory,.32f));
    // // 背包只排列已拥有的物品，售罄后自动切换到剩余物品。
    // int slot=0;
    for (int i=0;i<6;i++)
    {
    // if (selling && !pack[i]) { continue; }
    // if (selling && !pack[selected]) { selected=i; quantity=1; }
        float x=55+235.f*(i%3),y=222+179.f*(i/3);
    // slot++;
        Color tint=accents[i];
        Rectangle card=RectUI(x,y,222,167);
        bool hover=!bagOpen && !confirming && !workshop && UIHit(card);
        if (hover && MenuClick())
        {
            selected=i; quantity=1; receipt[0]=0; uiClick.store(true);
        }
        DrawInk(Ink::Panel,x-2,y-2,226,171,selected==i?Color{38,62,61,255}:Color{16,35,39,247});
        DrawInk(Ink::Frame,x,y,222,167,selected==i?apricot:hover?ivory:Fade(sage,.27f));
        DrawInk(Ink::Brush,x+63,y+30,96,45,Fade(tint,.10f));
        ShopIcon(i,x+76,y+10,70,selected==i?apricot:ivory);
        Label(x+13,y+10,i<3?"消耗品":"装备",15,muted);
        // if (pack[i]) { Label(x+162,y+10,"已携带",15,teal); }
    // if (selling && pack[i]>limit[i]) { Label(x+162,y+10,"超限",15,gold); }
        CenterText(x+111,y+88,supplies[i],23,paper);
        Box(x+14,y+123,194,1,Fade(tint,.24f));
        GoldCoin(x+25,y+144,9);
        Label(x+42,y+132,TextFormat("%d",price[i]),20,gold);
        // 商店只展示单件重量，具体持有量在背包内显示。
        Label(x+117,y+134,TextFormat("%.2f kg",kg[i]),16,muted);
    }

    // if (selling && !slot)
    // {
    // CenterText(640,318,"背包空空，去补给站挑选物资吧",26,paper);
    // if (receipt[0]) { CenterText(640,373,receipt,19,teal); }
    // if (Button(478,610,324,62,"返回商店",true)) { selling=false; receipt[0]=0; }
    // return false;
    // }
    int i=selected;
    MenuPanel(772,184,451,384,Banner::Camp,115,.16f);
    ShopIcon(i,795,205,56,accents[i]);
    Label(871,200,supplies[i],29,paper);
    // 原名称旁的数量移到说明行右侧，明确标示背包持有量。
    // float countX=871+MeasureTextEx(uiFont,supplies[i],29,1).x+14;
    // Label(countX,204,TextFormat("x%d",pack[i]),23,teal);
    if (i==3) { benefits[i]=TextFormat("减缓 %d%% 失温",CoatProtection()); }
    if (i==5) { tips[i]=TextFormat("出发满电，可照明 %d 秒。",LampCapacity()); }
    Label(872,238,benefits[i],18,accents[i]);
    Label(1109,209,TextFormat("%.2f kg",kg[i]),18,muted);
    const char* ownedText=TextFormat("已拥有 x%d",pack[i]);
    float countX=1192-MeasureTextEx(uiFont,ownedText,21,1).x;
    float tipSize=fminf(17,17*(countX-808)/MeasureTextEx(uiFont,tips[i],17,1).x);
    Label(796,272,tips[i],tipSize,muted);
    Label(countX,270,ownedText,21,paper);
    Box(796,304,403,1,Fade(muted,.3f));
#if 0
    // 旧商店的仓库、售出切换和底部物资栏已停用。
    if (Button(796,318,195,41,"购买",!selling)) { selling=false; quantity=1; receipt[0]=0; }
    if (Button(1003,318,196,41,"售出",selling)) { selling=true; quantity=1; receipt[0]=0; }
    int unit=selling?price[i]/2:price[i];
    int space=(i<3?99:1)-owned[i];
    int maxQty=selling?owned[i]:std::min(space,coins/unit);
    quantity=std::clamp(quantity,1,std::max(1,maxQty));
    if (Button(796,375,42,40,"-",false,quantity>1)) { quantity--; receipt[0]=0; }
    if (Button(947,375,42,40,"+",false,quantity<maxQty)) { quantity++; receipt[0]=0; }
    CenterText(892,383,TextFormat("%d %s",quantity,units[i]),21,paper);
    int total=unit*quantity;
    const char* action=selling?"确认售出":"确认购买";
    if (maxQty==0) { action=selling?"暂无可售":space==0?(i<3?"库存已满":"已拥有"):"金币不足"; }
    if (Button(1003,375,196,40,maxQty?TextFormat("%s  %s%d",action,selling?"+":"-",total):action,true,maxQty>0))
    {
        // 先卖仓库余量，售出已携带物品时同步减少背包数量。
        int prev=pack[i],change=selling?-quantity:quantity;
        coins-=change*unit;
        owned[i]+=change;
        pack[i]=std::min(pack[i],owned[i]);
        if (SaveProgress())
        {
            std::snprintf(receipt,sizeof(receipt),"%s %s x%d    金币 %s%d",selling?"已售出":"已购入",supplies[i],quantity,selling?"+":"-",total);
        }
        else
        {
            coins+=change*unit; owned[i]-=change; pack[i]=prev;
            std::snprintf(receipt,sizeof(receipt),"存档失败，交易已取消");
        }
        quantity=1;
    }
    int fromPack=quantity-(owned[i]-pack[i]);
    const char* note=selling?"按原价的一半回收，优先售出仓库物资。":"购入后存入基地仓库，出发前可选择携带。";
    if (selling && maxQty && fromPack>0) { note=TextFormat("本次将售出背包中的 %d %s%s",fromPack,units[i],supplies[i]); }
    Label(796,427,note,16,selling && fromPack>0 && maxQty?gold:muted);
    Box(796,460,403,1,Fade(muted,.3f));
    Label(796,474,TextFormat("仓库 %d %s     已携带 %d / %d %s",owned[i]-pack[i],units[i],pack[i],limit[i],units[i]),18,paper);
    bool full=pack[i]>=limit[i],heavy=Weight(pack)+kg[i]>10.001f;
    int change=0;
    if (Button(796,508,195,42,"放回仓库",false,pack[i]>0)) { change=-1; }
    const char* take=full?"已达上限":owned[i]==pack[i]?"仓库无货":heavy?"背包超重":TextFormat("携带 1 %s",units[i]);
    if (Button(1003,508,196,42,take,false,!full && !heavy && owned[i]>pack[i])) { change=1; }
    if (change)
    {
        pack[i]+=change;
        if (!SaveProgress()) { pack[i]-=change; std::snprintf(receipt,sizeof(receipt),"背包保存失败"); }
        else { std::snprintf(receipt,sizeof(receipt),"%s %s x1",change>0?"已携带":"已放回",supplies[i]); }
    }
    if (receipt[0]) { Label(405,188,receipt,17,teal); }
    // 出发栏只统计背包实际重量，不包含仓库。
    Box(55,587,1168,109,{10,25,40,249});
    SymbolUI(BagIcon,76,603,26,teal);
    Label(111,606,"出发背包",20,paper);
    float load=Weight(pack);
    Label(220,606,TextFormat("%.2f / 10 kg",load),19,teal);
    Meter(79,639,272,load/10,teal);
    Label(79,657,TextFormat("步速 -%.0f%%    体力消耗 +%.0f%%",load*loadSlow*100,load*loadCost*100),16,muted);
    for (int k=0;k<6;k++)
    {
        float x=383+k*92.f;
        // 点击背包内的物品可以直接查看详情、放回仓库。
        bool hover=UIHit(RectUI(x,605,82,72));
        Box(x,605,82,72,hover?Color{47,75,94,255}:panel);
        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            selected=k; quantity=1; receipt[0]=0; uiClick.store(true);
        }
        ShopIcon(k,x+23,611,36,pack[k]?accents[k]:Fade(muted,.32f));
        CenterText(x+41,652,TextFormat("x%d",pack[k]),16,pack[k]?paper:muted);
    }
    if (Button(959,608,239,65,load>0?"开始攀登":"空背包出发",true))
    {
        packing=false; quantity=1; selling=false; receipt[0]=0;
        return true;
    }
#endif
    // 商店只负责购买，售出放在背包的物品弹窗中。
    int unit=price[i];
    int room=int(floorf((10.001f-Weight(pack))/kg[i]));
    int available=std::min(limit[i]-pack[i],room);
    int maxQty=std::max(0,std::min(available,coins/unit));
    quantity=std::clamp(quantity,1,std::max(1,maxQty));
    Label(796,326,"购买数量",20,paper);
    if (shopButton(972,317,46,43,"-",false,quantity>1)) { quantity--; receipt[0]=0; }
    if (shopButton(1153,317,46,43,"+",false,quantity<maxQty)) { quantity++; receipt[0]=0; }
    CenterText(1085,327,TextFormat("%d %s",quantity,units[i]),22,paper);
    int total=quantity*unit;
    Label(796,383,"合计花费",20,muted);
    GoldCoin(1095,395,10);
    CenterText(1150,381,TextFormat("%d",total),24,gold);
    Label(796,428,"购买后负重",18,muted);
    float after=Weight(pack)+quantity*kg[i];
    CenterText(1112,426,TextFormat("%.2f / 10 kg",fmaxf(0,after)),20,after>10.001f?gold:teal);
    const char* action="确认购买";
    if (!maxQty)
    {
        action=pack[i]>=limit[i]?(i<3?"已达携带上限":"已拥有该装备"):room<1?"背包空间不足":"金币不足";
    }
    if (shopButton(796,483,403,60,action,true,maxQty>0))
    {
        int change=quantity;
        coins-=change*unit;
        pack[i]+=change;
        if (SaveProgress())
        {
            std::snprintf(receipt,sizeof(receipt),"%s %s x%d    金币 %s%d","已购入",supplies[i],quantity,"-",total);
        }
        else
        {
            coins+=change*unit; pack[i]-=change;
            std::snprintf(receipt,sizeof(receipt),"存档失败，交易已取消");
        }
        quantity=1;
    }
    if (receipt[0]) { Label(395,188,receipt,17,teal); }
    // if (selling)
    // {
    // if (Button(478,610,324,62,"返回商店",true)) { selling=false; quantity=1; receipt[0]=0; }
    // return false;
    // }

    // 左下角保留负重摘要，整块均可点击，底部中央只放出发按钮。
    float load=Weight(pack);
    bool overweight=load>10.001f;
    for (int n=0;n<6;n++) { if (pack[n]>limit[n]) { overweight=true; } }
    bool hover=!bagOpen && !confirming && !workshop && UIHit(RectUI(55,587,310,109));
    Box(55,587,310,109,hover?Color{32,63,79,255}:ink);
    DrawInk(Ink::Frame,55,587,310,109,hover?apricot:Fade(sage,.45f));
    SymbolUI(BagIcon,76,603,26,teal);
    Label(111,606,"打开背包",20,paper);
    Label(220,606,TextFormat("%.2f / 10 kg",load),19,overweight?gold:teal);
    Meter(79,639,260,load/10,overweight?gold:teal);
    float penalty=LoadPenalty(load);
    Label(79,657,overweight?"物资超限，请打开背包售出":TextFormat("步速 -%.0f%%    体力消耗 +%.0f%%",penalty*loadSlow*100,penalty*loadCost*100),16,overweight?gold:muted);
    if (hover && MenuClick())
    {
        // selling=true; quantity=1; receipt[0]=0; uiClick.store(true);
        bagOpen=true; bagItem=-1; bagNote=""; receipt[0]=0; uiClick.store(true);
        return false;
    }
    if (shopButton(949,588,258,47,"装备升级")) { workshop=true; receipt[0]=0; return false; }
    if (shopButton(949,646,258,47,TextFormat("%s本山委托   %s",trial?"预览":"查看",Shortcut(ActJournal))) || (!bagOpen && !confirming && !workshop && Pressed(ActJournal)))
    {
        journalOpen=true; albumTab=false;
        return false;
    }
    if (trial)
    {
        CenterText(640,580,"补给站买卖照常结算，试玩不计进度",16,muted);
        const char* title=coins<fee?TextFormat("试玩还差 %d 金币",fee-coins):TextFormat("试玩一次    /    %d 金币",fee);
        if (shopButton(469,607,342,67,title,true,!overweight && coins>=fee)) { confirming=true; }
        if (confirming && DrawTrialConfirm(choice,confirming))
        {
            packing=false; quantity=1; receipt[0]=0;
            return true;
        }
    }
    else if (shopButton(469,607,342,67,"开始攀登",true,!overweight))
    {
        packing=false; quantity=1; receipt[0]=0;
        return true;
    }
    if (bagOpen && DrawBackpack(true)) { bagOpen=false; }
    if (workshop && DrawWorkshop(trial)) { workshop=false; }
    return false;
}

bool DrawBackpack(bool shop)
{
    static int sellCount=1;
    static char saleNote[128]={};
    const int* items=shop?pack:run.items;
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{4,13,23,158});
    MenuPanel(254,158,772,404,Banner::Camp,82);
    SymbolUI(BagIcon,290,192,34,gold);
    if (frontMenu) { DrawMenuHeading(336,193,"登山背包",28); }
    else { Label(336,193,"登山背包",28); }
    if (shop)
    {
        GoldCoin(589,210,10);
        Label(609,199,TextFormat("%d 金币",coins),19,gold);
    }
    if (multiplayer) { Label(770,200,"多人模式    免费物资",19,teal); }
    else
    {
        Label(770,200,TextFormat("负重   %.2f / 10 kg",Weight(items)),19,teal);
        Meter(292,246,694,Weight(items)/10,teal);
    }
    bool modal=bagItem>=0;
    // 商店用六个格子显示全部装备，攀登时保留原四个快捷物资格。
    float step=shop?117.f:177.f;
    for (int i=0;i<(shop?6:4);i++)
    {
        float x=292+i*step,w=shop?109.f:163.f,cx=x+w*.5f;
        Rectangle cell=RectUI(x,275,w,166);
        bool hover=!modal && items[i]>0 && UIHit(cell);
        Color tint=items[i]?accents[i]:muted;
        Box(x,275,w,166,hover?Color{52,78,99,255}:panel);
        if (frontMenu) { DrawInk(Ink::Frame,x,275,w,166,hover?apricot:Fade(muted,.22f)); }
        else if (hover) { DrawRectangleRoundedLinesEx(cell,.12f,6,2*scaleUI,tint); }
        if (shop)
        {
            ShopIcon(i,cx-22,299,44,items[i]?tint:Fade(muted,.35f));
            CenterText(cx,354,supplies[i],19,items[i]?paper:muted);
            CenterText(cx,392,items[i]?TextFormat("x%d",items[i]):"未持有",18,items[i]>limit[i]?gold:tint);
        }
        else
        {
            SymbolUI(i,x+55,295,52,tint);
            CenterText(x+81,355,TextFormat("%s  x%d",supplies[i],run.items[i]),20,paper);
            const char* state=!run.items[i]?"无物资":run.equipped[i]?"快捷栏":"背包内";
            CenterText(x+81,399,state,17,tint);
        }
        if (hover && MenuClick())
        {
            bagItem=i;
            sellCount=1;
            bagNote="";
            uiClick.store(true);
        }
    }
    if (multiplayer)
    {
        if (items[4]) { Label(293,452,run.guiding?"引导仪已开启":"引导仪已携带",17,gold); }
        if (items[5]) { Label(601,452,run.lampOn?"头灯 开":"头灯 关",17,gold); }
    }
    if (!multiplayer && !shop && run.items[4]) { Label(293,452,TextFormat("引导仪%s   0.80 kg",run.guiding?"已开启":"已携带"),17,gold); }
    if (!multiplayer && !shop && run.items[5])
    {
        int left=int(ceilf(run.battery));
        Label(601,452,TextFormat("头灯   %.2f kg    剩余 %02d:%02d",kg[5],left/60,left%60),17,gold);
    }
    const char* tip=shop?"点击物品选择售出数量，按原价的一半回收。":"点击物品调整快捷栏，放回背包不改变负重。";
    if (multiplayer) { tip="点击物品调整快捷栏。"; }
    Label(293,489,bagNote[0]?bagNote:tip,17,muted);
    if (!modal)
    {
        return Button(792,475,194,51,shop?"关闭背包":TextFormat("关闭背包   %s",Shortcut(ActBag)),true) || MenuBack();
    }

    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{4,13,23,176});
    MenuPanel(401,210,478,300,Banner::Survey,79);
    int i=bagItem;
    ShopIcon(i,437,242,41,accents[i]);
    Label(495,248,supplies[i],25);
    // 只有基地允许售出，取消或保存失败时不改变持有量。
    if (shop)
    {
        int unit=price[i]/2;
        Label(673,248,TextFormat("持有 %d 件",pack[i]),19,muted);
        if (Button(792,232,55,42,"X") || MenuBack()) { bagItem=-1; return false; }
        Label(438,306,"售出数量",21,paper);
        if (Button(577,297,44,43,"-",false,sellCount>1)) { sellCount--; }
        if (Button(705,297,44,43,"+",false,sellCount<pack[i])) { sellCount++; }
        if (Button(761,297,82,43,"全部",false,sellCount<pack[i])) { sellCount=pack[i]; }
        CenterText(663,307,TextFormat("%d",sellCount),21,paper);
        int total=unit*sellCount;
        Label(438,363,TextFormat("单价 %d 金币",unit),19,muted);
        CenterText(737,360,TextFormat("收回 %d 金币",total),22,gold);
        if (Button(435,420,192,54,"取消")) { bagItem=-1; }
        if (Button(647,420,196,54,"确认售出",true))
        {
            pack[i]-=sellCount;
            coins+=total;
            if (SaveProgress())
            {
                std::snprintf(saleNote,sizeof(saleNote),"已售出 %s x%d    金币 +%d",supplies[i],sellCount,total);
                bagNote=saleNote;
            }
            else
            {
                pack[i]+=sellCount;
                coins-=total;
                bagNote="存档失败，交易已取消";
            }
            bagItem=-1;
        }
        return false;
    }
    // 点击携带直接回到固定格，不再分配独立快捷键。
    {
        if (Button(792,232,55,42,"X") || MenuBack()) { bagItem=-1; return false; }
        const char* effects[]={"恢复 32 点体力","体温回升 1.4°C","生火取暖 24 秒","穿上后降温减缓 38%"};
        effects[3]=TextFormat("穿上后降温减缓 %d%%",CoatProtection());
        Label(438,308,multiplayer?onlineEffects[i]:effects[i],19,muted);
        Label(438,352,run.equipped[i]?TextFormat("快捷栏选中后按 %s 使用",Shortcut(ActUseSlot)):"当前在背包内",19,teal);
        if (Button(435,420,192,54,"携带",true,!run.equipped[i]))
        {
            run.equipped[i]=true;
            if (i==3) { run.coatOn=true; }
            bagNote="已放入快捷栏";
            bagItem=-1;
        }
        if (Button(647,420,196,54,"放回背包",false,run.equipped[i]))
        {
            run.equipped[i]=false;
            if (i==3) { run.coatOn=false; }
            bagItem=-1;
        }
        return false;
    }

#if 0 // 原逐件绑定和按键互换弹窗，改成共用右键使用。
    // 只在确认时更新按键。物资之间允许互换，移动和休息键不能被覆盖。
    // 按打开弹窗的设备改键，另一套绑定保持不变。左摇杆留给光标。
    int* list=bagPad?settings.pads:settings.keys;
    int k=bagPad?ReadBinding(true):GetKeyPressed();
    if (Pressed(ActConfirm) || (bagPad && k>=stickUp && k<=stickRight)) { k=0; }
    if (k<0 || MenuBack() || Button(435,420,192,54,"取消"))
    {
        bagBinding=false;
        bagNote="";
        return false;
    }
    if (k)
    {
        if (!ValidBinding(ActFood+i,k,bagPad)) { bagNote="此键已保留或不可用，请换一个键。"; }
        else if (std::find(list,list+ActFood,k)!=list+ActFood ||
                 std::find(list+ActBag,list+ControlCount,k)!=list+ControlCount)
        {
            bagNote="该按键已被占用，请换一个键。";
        }
        else { bagKey=k; bagNote=""; }
    }
    int other=-1;
    for (int j=0;j<4;j++)
    {
        if (i!=j && list[ActFood+j]==bagKey) { other=j; }
    }
    Label(438,306,"按下新的快捷键，或直接确认",19,paper);
    Box(734,289,106,51,panel);
    CenterText(787,301,bagPad?PadLabel(bagKey):KeyLabel(bagKey),19,gold);
    Label(438,358,bagNote[0]?bagNote:other<0?(bagPad?"可按住 LB 或 RB 再按其他键":"支持数字、字母、空格及修饰键"):
        TextFormat("确认后将与%s互换快捷键",supplies[other]),17,muted);
    if (Button(647,420,196,54,"确认携带",true,!bagNote[0]))
    {
        if (other>=0) { list[ActFood+other]=list[ActFood+i]; }
        list[ActFood+i]=bagKey;
        run.equipped[i]=true;
        if (i==3) { run.coatOn=true; }
        bagNote=SaveSettings()?"已携带，快捷键已保存":"已携带，快捷键仅本次有效";
        bagItem=-1;
        bagBinding=false;
    }
    return false;
#endif
}
