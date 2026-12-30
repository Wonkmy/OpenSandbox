#include "JournalUI.h"
#include "Climb.h"
#include "ClimbHUD.h"
#include "Multiplayer.h"
#include "ResourcePack.h"
#include "Expedition.h"
#include "Landscape.h"
#include "MountainUI.h"
#include "Progression.h"
#include "Settings.h"
#include "Trial.h"
#include "Wind.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <future>
#include <string>
#include <vector>

// 图鉴只在打开时扫描目录，只上传当前翻看的那张照片。
struct AlbumPage { std::string path; int mountain; };
static std::vector<AlbumPage> pages[topicCount];
static Texture2D previewPhoto{};
static int photoIndex=0;
static bool albumLoaded=false;
static bool surveyTab=false,localAlbum=false;
static const char* surveyNote="";
static std::future<Image> previewRead;
static std::string readingPath,wantedPath;

void CloseAlbum(bool exiting)
{
    // 收起手记时不等待解码。退出游戏前回收最后一份后台图像。
    surveyTab=localAlbum=false;
    LoadPhotoTags("");
    surveyNote="";
    wantedPath.clear();
    if (exiting && previewRead.valid()) { UnloadImage(previewRead.get()); }
    if (previewPhoto.id) { UnloadTexture(previewPhoto); previewPhoto={}; }
    for (auto& list:pages) { list.clear(); }
    albumLoaded=false;
}

static void SelectPhoto(int topic,int index)
{
    if (previewPhoto.id) { UnloadTexture(previewPhoto); previewPhoto={}; }
    albumTopic=topic; photoIndex=index;
    wantedPath.clear();
    if (index>=0 && index<int(pages[topic].size()))
    {
        // 原来同步 LoadTexture，连续翻动高分辨率照片会卡住输入。
        // previewPhoto=LoadTexture(pages[topic][index].path.c_str());
        wantedPath=pages[topic][index].path;
    }
    if (multiplayer) { LoadPhotoTags(wantedPath); }
}

static void UpdateAlbumPreview()
{
    // 最多同时解码一张，只将玩家最后选中的照片上传给 GPU。
    if (previewRead.valid())
    {
        if (previewRead.wait_for(std::chrono::seconds(0))!=std::future_status::ready) { return; }
        Image image=previewRead.get();
        if (readingPath==wantedPath)
        {
            wantedPath.clear();
            if (IsImageValid(image)) { previewPhoto=LoadTextureFromImage(image); }
            if (previewPhoto.id) { SetTextureFilter(previewPhoto,TEXTURE_FILTER_BILINEAR); }
        }
        UnloadImage(image);
    }
    if (wantedPath.empty()) { return; }
    readingPath=wantedPath;
    previewRead=std::async(std::launch::async,[path=readingPath]()
    {
        Image image=LoadImage(path.c_str());
        if (IsImageValid(image))
        {
            float scale=fminf(1168.f/image.width,604.f/image.height);
            if (scale<1) { ImageResize(&image,std::max(1,int(image.width*scale)),std::max(1,int(image.height*scale))); }
        }
        return image;
    });
}

static void ReadAlbum(int selected)
{
    // PhotoReady(true); // 等待写入时先显示提示，主循环仍可响应返回。
    albumLoaded=true;
    for (auto& list:pages) { list.clear(); }
    // if (DirectoryExists(SNOW_SAVE("FieldJournal")))  // 沿用拍摄时的目录。
    if (DirectoryExists(PhotoFolder()))
    {
        // auto files=LoadDirectoryFilesEx(SNOW_SAVE("FieldJournal"),".png",false);
        auto files=LoadDirectoryFilesEx(PhotoFolder(),".png",false);
        for (unsigned i=0;i<files.count;i++)
        {
            int topic=-1,id=-1;
            long long stamp=0;
            // 仅枚举 PNG，读前三段即可兼容旧照片和多人机位后缀 _pN。
            if (std::sscanf(GetFileName(files.paths[i]),"%lld_%d_%d",&stamp,&topic,&id)!=3) { continue; }
            if (topic<0 || topic>=topicCount || id<0 || id>=5) { continue; }
            if (localAlbum && id!=selected) { continue; }
            pages[topic].push_back({files.paths[i],id});
        }
        UnloadDirectoryFiles(files);
    }
    for (int i=0;i<topicCount;i++)
    {
        auto& list=pages[i];
        std::sort(list.begin(),list.end(),[](const AlbumPage& a,const AlbumPage& b){return a.path>b.path;});
        if (albumTopic<0 && !list.empty()) { albumTopic=i; }
    }
    if (localAlbum && ((albumTopic<5 && albumTopic!=selected) ||
        (albumTopic>=landscapeTopic && albumTopic!=landscapeTopic+selected))) { albumTopic=selected; }
    SelectPhoto(std::max(0,albumTopic),0);
}

static void DrawAlbum(int id)
{
    if (!albumLoaded && !PhotoReady())
    {
        CenterText(640,340,"照片保存中",23,teal);
        return;
    }
    if (Button(850,154,110,37,"全部",!localAlbum) && localAlbum) { localAlbum=false; albumLoaded=false; }
    if (Button(972,154,145,37,routes[id].name,localAlbum) && !localAlbum) { localAlbum=true; albumLoaded=false; }
    if (!albumLoaded) { ReadAlbum(id); }
    const char* notes[]={
        "雾杉峰的林下住客，靠近时会窜入草丛。","银脊山的草甸里，长耳朵最先露出来。",
        "星落峰的岩坡间，留意贴近地面的小身影。","沉月岭的猎手，会追逐蜥蜴和林蛙。",
        "天穹峰的岩羊幼崽，能在较高的岩坡活动。","先观察林缘，受惊的鸟会飞离地面。",
        "白天留意岩块边缘的动静。","晴朗的白天，草叶上方常有蝶影。",
        "沿着水边的浅滩寻找。","在水草附近捕食，靠近时容易惊动。",
        "在湿地与溪岸间觅食。","鹿群在靠近水源的缓坡吃草。",
        "在林缘跟随鹿群，夜间仍会活动。"
    };
    int count=0;
    for (auto& list:pages) { if (!list.empty()) { count++; } }
    int topics=localAlbum?WildCount+1:topicCount;
    Label(164,161,TextFormat("收录  %02d / %d",count,topics),20,teal);
    for (int slot=0;slot<topics;slot++)
    {
        // 本山只列当地代表动物、八种共通动物和这一座山的风景。
        int i=localAlbum?(slot==0?id:slot==WildCount?landscapeTopic+id:4+slot):slot;
        int columns=localAlbum?2:3;
        float x=164.f+slot%columns*(localAlbum?174:116),y=203.f+slot/columns*(localAlbum?70:59);
        float w=localAlbum?167.f:109.f;
        bool found=!pages[i].empty();
        bool over=UIHit(RectUI(x,y,w,51));
        Box(x,y,w,51,i==albumTopic?gold:over?Color{51,78,98,255}:panel);
        CenterText(x+w*.5f,y+9,subjects[i],17,i==albumTopic?ink:found?paper:muted);
        const char* state=found?TextFormat("%d 张",int(pages[i].size())):"未收录";
        if (!multiplayer && !found && localAlbum && !run.trial && MountainUnlocked(id) && PhotoPay(id,i)>0)
        {
            state=TextFormat("首次收录 +%d 金币",PhotoPay(id,i));
        }
        CenterText(x+w*.5f,y+30,state,13,i==albumTopic?ink:found?teal:muted);
        if (over && MenuClick()) { SelectPhoto(i,0); uiClick.store(true); }
    }
    UpdateAlbumPreview();
    auto& list=pages[albumTopic];
    int total=int(list.size());
    Label(536,161,subjects[albumTopic],23,gold);
    if (total)
    {
        Label(666,165,TextFormat("%s   /   %d 张",routes[list[photoIndex].mountain].name,total),17,muted);
    }
    Box(533,199,584,302,{6,15,23,255});
    if (previewPhoto.id)
    {
        float w=float(previewPhoto.width),h=float(previewPhoto.height);
        float scale=fminf(584/w,302/h);
        Rectangle frame=RectUI(825-w*scale*.5f,350-h*scale*.5f,w*scale,h*scale);
        DrawTexturePro(previewPhoto,{0,0,w,h},frame,{},0,WHITE);
        if (multiplayer && total) { DrawPhotoTools(frame,list[photoIndex].path); }
    }
    else
    {
        SymbolUI(PeakIcon,804,296,42,muted);
        const char* tip=albumTopic>=landscapeTopic?TextFormat("在这座山按 %s 拍摄风景",Shortcut(ActCamera)):TextFormat("把动物对准取景框中心，按 %s 拍摄",Shortcut(ActPhoto));
        CenterText(825,370,total?(wantedPath.empty()?"无法读取照片":"照片读取中"):tip,19,muted);
    }
    // 先提交当前预览，再换图，避免本帧仍在绘制的纹理被提前释放。
    bool prev=Button(534,513,105,42,"上一张",false,photoIndex>0);
    bool next=Button(1012,513,105,42,"下一张",false,photoIndex+1<total);
    CenterText(824,525,TextFormat("%d   /   %d",total?photoIndex+1:0,total),17,muted);
    if (prev || next)
    {
        rlDrawRenderBatchActive();
        SelectPhoto(albumTopic,photoIndex+(next?1:-1));
    }
    const char* note=albumTopic<landscapeTopic?notes[albumTopic]:routes[albumTopic-landscapeTopic].note;
    if (!multiplayer) { Label(166,580,note,18,teal); }
#ifdef SNOW_PACKED_TERRAIN
    const char* photoNote="照片保存在文档/SnowMountain/Photos，重试和下山均保留。";
#else
    const char* photoNote="照片保存在程序旁的 FieldJournal 目录，重试和下山均保留。";
#endif
    Label(166,614,multiplayer?"多人照片仅保存在本机。":run.trial?"试玩可以拍照和识别物种，照片不会保存到图鉴。":photoNote,16,muted);
}

static void DrawJobs(int id,bool active)
{
    bool preview=!MountainUnlocked(id);
    if (preview) { active=false; }
    Label(165,159,TextFormat("%s   /   %d m",routes[id].name,routes[id].peak),23,paper);
    Label(473,164,preview?"委托预览    /    正式解锁后可完成并领取奖励":
        active?TextFormat("本局委托 %d / 4    已赚取 %d 金币",run.jobsDone,run.jobGold):
        TextFormat("已记录 %d / 4    每次出发可重新完成委托",CompletedJobs(id)),18,teal);
    for (int i=0;i<5;i++)
    {
        FieldJob job=i<4?SceneJob(id,i):FieldJob{VisitSite,1,summitReward,"登顶","自行寻找路线，靠近山顶的橙色峰旗"};
        float y=202.f+i*72;
        bool done=active && i<4 && trip.done[i];
        bool selected=active && trip.tracked==i;
        bool over=active && !done && UIHit(RectUI(163,y,952,65));
        Color c=done?teal:selected || i==4?gold:paper;
        Box(163,y,952,65,selected?Color{57,64,65,255}:over?Color{40,63,83,255}:panel);
        if (selected) { Box(163,y+8,4,49,gold); }
        if (i==4) { SymbolUI(PeakIcon,180,y+17,30,gold); }
        else { CenterText(195,y+21,TextFormat("0%d",i+1),19,c); }
        Label(228,y+19,job.title,21,c);
        Label(371,y+10,job.hint,18,paper);
        const char* input="抵达时自动记录";
        if (job.kind==WildlifeShot || job.kind==VistaShot) { input=TextFormat("%s 相机   /   %s 拍摄",Shortcut(ActCamera),Shortcut(ActPhoto)); }
        else if (job.kind==HighMarker) { input=TextFormat("%s 标记新位置",Shortcut(ActMark)); }
        else if (job.kind==FireRest) { input=TextFormat("选中生火包按 %s，再按 %s 休息",Shortcut(ActUseSlot),Shortcut(ActRest)); }
        else if (job.kind==CampNight) { input=TextFormat("%s 扎营   /   在干地停留",Shortcut(ActCamp)); }
        else if (job.kind==FindSupplies) { input=TextFormat("离开基地后，停步长按 %s 两秒",Shortcut(ActUse)); }
        Label(371,y+37,i==4?"传送后按步行距离结算，登顶将结束探险":input,15,muted);
        if (active && !done && i<4 && job.kind!=VisitSite)
        {
            const char* unit=job.kind==HighMarker || job.kind==VistaShot?" m":
                job.kind==CampNight || job.kind==FireRest?" 秒":"";
            CenterText(795,y+15,TextFormat("%d / %d%s",JobProgress(job),job.target,unit),15,muted);
            Meter(747,y+41,96,float(JobProgress(job))/job.target,teal);
        }
        // 预览和在途都显示本次实际可得金额，完成后展示实收数。
        int pay=i==4?(active?SummitPay(id):summitReward):done?trip.paid[i]:JobPay(id,i);
        bool first=i<4 && !(research[id].jobs&(1<<i));
        GoldCoin(891,y+23,8);
        Label(909,y+11,TextFormat("+%d",pay),18,gold);
        CenterText(915,y+37,i==4?"登顶":done?"已获得":first?"首次":"再次",14,muted);
        CenterText(1041,y+23,preview?"未解锁":!active?(i==4?"最终目标":first?"可选":"已记录"):done?"已完成":selected?"追踪中":"追踪",18,c);
        if (over && MenuClick())
        {
            trip.tracked=i; trip.folded=false; uiClick.store(true);
        }
    }
    Label(165,585,preview?"试玩仅供漫游，照片、标记、委托和登顶均不计入正式记录。":"完成全部委托后登顶可达成最佳结局，也可在暂停菜单结束探险。",17,muted);
    Label(165,612,TextFormat("%s 摄影     %s 露营     %s 搜寻     %s 标记     %s 收起追踪",Shortcut(ActCamera),Shortcut(ActCamp),Shortcut(ActUse),Shortcut(ActMark),Shortcut(ActTrack)),16,teal);
}

static void DrawResearch(int selected)
{
    Label(165,161,TextFormat("调查记录    %d / 20 项委托",TotalJobs()),21,paper);
    Label(503,163,"各山独立记录，可分多次完成",17,teal);
    GoldCoin(839,175,10);
    Label(860,162,TextFormat("%d",coins),21,gold);
    for (int i=0;i<5;i++)
    {
        float y=202.f+i*72;
        auto& record=research[i];
        bool ready=SurveyReady(i),open=MountainUnlocked(i);
        bool canClaim=open && ready && !record.claimed && !run.trial;
        Box(163,y,952,65,selected==i?Color{36,63,77,255}:panel);
        if (i==selected) { Box(163,y+7,4,51,teal); }
        SymbolUI(open?PeakIcon:LockIcon,181,y+18,27,open?gold:muted);
        Label(223,y+19,routes[i].name,21,paper);
        Label(339,y+10,TextFormat("委托  %d / 4",CompletedJobs(i)),16,paper);
        for (int j=0;j<4;j++)
        {
            Box(339+j*26.f,y+40,22,5,(record.jobs&(1<<j))?teal:Fade(muted,.22f));
        }
        bool scenic=record.photos&(1<<(landscapeTopic+i));
        bool local=record.photos&(1<<i);
        Label(482,y+11,scenic?"风景已收录":"风景未收录",16,scenic?teal:muted);
        Label(482,y+35,TextFormat("动物 %d / 2",std::min(2,RecordedAnimals(i))),16,RecordedAnimals(i)>=2?teal:muted);
        Label(639,y+10,subjects[i],18,local?teal:paper);
        Label(639,y+35,local?"已收录":"未收录",15,local?teal:muted);
        GoldCoin(793,y+32,9);
        Label(812,y+20,TextFormat("+%d",surveyReward),18,gold);
        const char* caption=record.claimed?"已领取":!open?"未解锁":run.trial?"试玩中":ready?"领取奖励":"调查中";
        if (Button(916,y+10,179,45,caption,canClaim,canClaim))
        {
            surveyNote=ClaimSurvey(i)?"调查奖励已领取":"存档失败，请重新领取";
        }
    }
    Label(165,577,"完成本山 4 项不同委托。拍下本山风景、上方指定的动物，再拍一种不同的动物。",16,paper);
    Label(165,611,surveyNote[0]?surveyNote:run.trial?"试玩不记录调查进度，无法领取奖励。":
        "每座山可领取一次。BEST END 仍需在同一局完成全部委托并登顶。",16,teal);
}

bool DrawJournal(int id,bool active)
{
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{4,13,23,164});
    MenuPanel(128,65,1024,592,multiplayer || albumTab?Banner::Summit:Banner::Survey,79,.13f);
    if (multiplayer)
    {
        if (frontMenu)
        {
            DrawEmblem(Emblem::Photo,164,91,38,apricot);
            DrawMenuHeading(215,95,"多人相册",32);
        }
        else { Label(165,95,"多人相册",32,paper); }
        DrawAlbum(id);
        if (Button(929,588,185,45,TextFormat("返回   %s",Shortcut(ActBack))) || MenuBack())
        {
            rlDrawRenderBatchActive(); CloseAlbum(); return true;
        }
        return false;
    }
    if (frontMenu)
    {
        DrawEmblem(Emblem::Journal,164,91,38,apricot);
        DrawMenuHeading(215,95,"探险手记",32);
    }
    else { Label(165,95,"探险手记",32,paper); }
    if (Button(384,88,163,46,"本山委托",!albumTab && !surveyTab)) { albumTab=surveyTab=false; }
    if (Button(558,88,163,46,"摄影图鉴",albumTab)) { albumTab=true; surveyTab=false; }
    bool pending=false;
    for (int i=0;i<5;i++)
    {
        if (!run.trial && !research[i].claimed && SurveyReady(i) && MountainUnlocked(i)) { pending=true; break; }
    }
    if (Button(732,88,185,46,"调查记录",surveyTab)) { albumTab=false; surveyTab=true; surveyNote=""; }
    if (pending) { DrawCircleV(UIPos(900,99),5*scaleUI,accents[2]); }
    Box(164,146,951,1,Fade(muted,.36f));
    if (surveyTab) { DrawResearch(id); }
    else if (albumTab) { DrawAlbum(id); }
    else { DrawJobs(id,active); }
    if (Button(929,588,185,45,TextFormat("返回   %s",Shortcut(ActBack))) || MenuBack())
    {
        rlDrawRenderBatchActive(); CloseAlbum(); return true;
    }
    return false;
}

bool DrawEncounter()
{
    int e=trip.event;
    const char* accept[]={"撬开箱盖    -8 体力   /   生火包","拉回背包    -12 体力   /   +8 金币","留下能量棒    -1 根   /   +10 金币"};
    const char* other[]={"取侧袋热饮    -4 体力","只拿外袋的能量棒","就地避风    体温 +0.5°C"};
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{5,15,25,152});
    MenuPanel(310,132,660,456,Banner::Camp,126);
    Label(352,166,"途中奇遇",18,teal);
    Label(351,204,encounterNames[e],32,gold);
    Label(352,266,encounterStory[e],19,paper);
    Label(352,305,TextFormat("体力 %.0f    体温 %.1f°C    能量棒 %d    负重 %.2f / 10 kg",run.energy,run.temp,run.items[0],Weight(run.items)),17,muted);
    bool full=e!=2 && (!CanCollect(e==0?2:0) || (e==0 && !CanCollect(1)));
    if (run.trial) { Label(352,336,"试玩补给仅限本局，金币奖励需正式解锁。",16,gold); }
    else if (full) { Label(352,336,"装不下的物资将折算为 2 金币",16,gold); }
    int selection=-1;
    bool allowed=(!run.trial || e==0) && (e==2?run.items[0]>0:run.energy>(e==0?8:12));
    if (Button(350,371,580,54,accept[e],true,allowed)) { selection=0; }
    if (Button(350,437,580,52,other[e],false,e!=0 || run.energy>4)) { selection=1; }
    if (Button(350,503,580,47,TextFormat("离开   %s",Shortcut(ActBack))) || MenuBack()) { selection=2; }
    if (selection<0) { return false; }
    ResolveEncounter(selection);
    return true;
}

// 在机身的局部坐标中绘制，取景圈、读数和背屏随手腕一起转动。
void DrawCameraReadout(Rectangle lcd,float zoom)
{
    Vector2 center{lcd.x+lcd.width*.5f,lcd.y+lcd.height*.5f};
    float radius=.15f*fminf(lcd.width,lcd.height);
    Color lines=Fade(WHITE,.22f);
    for (int i=1;i<=2;i++)
    {
        float x=lcd.x+lcd.width*i/3,y=lcd.y+lcd.height*i/3;
        DrawRectangleRec({x,lcd.y,1.5f,lcd.height},lines);
        DrawRectangleRec({lcd.x,y,lcd.width,1.5f},lines);
    }
    // 与动物摄影的中心判定区等比缩放，不会提前提示被遮挡的动物。
    DrawRing(center,radius-3,radius+1,0,360,64,Fade(BLACK,.32f));
    DrawRing(center,radius-2,radius,0,360,64,Fade(WHITE,.85f));
    DrawCircleV(center,4,Fade(BLACK,.48f));
    DrawCircleV(center,2.5f,WHITE);

    DrawRectangleRec({lcd.x+12,lcd.y+12,60,34},Fade(BLACK,.55f));
    DrawTextEx(uiFont,"AF",{lcd.x+25,lcd.y+16},26,1,paper);
    DrawRectangleRec({lcd.x+lcd.width-100,lcd.y+12,88,34},Fade(BLACK,.55f));
    DrawTextEx(uiFont,TextFormat("%.1fx",zoom),{lcd.x+lcd.width-88,lcd.y+16},26,1,paper);
    const char* status=multiplayer?TextFormat("体力 %.0f    海拔 %.0f m",run.energy,run.alt):
        TextFormat("体力 %.0f    体温 %.1f°C    海拔 %.0f m",run.energy,run.temp,run.alt);
    float size=fminf(24,lcd.width*.92f/MeasureTextEx(uiFont,status,24,1).x*24);
    float width=MeasureTextEx(uiFont,status,size,1).x;
    DrawRectangleRec({lcd.x,lcd.y+lcd.height-40,lcd.width,40},Fade(BLACK,.53f));
    DrawTextEx(uiFont,status,{center.x-width*.5f,lcd.y+lcd.height-20-size*.5f},size,1,paper);
    // 背屏保留电子快门，整窗眨眼在界面绘制结束后叠加。
    if (trip.flash>0) { DrawRectangleRec(lcd,Fade(BLACK,trip.flash*5.5f)); }
}

// 上下黑幕同步平移，只有靠近画面中心的两条水平边带柔光。
static void DrawShutterBlink(float w,float h,float t)
{
    float closed=Smooth(0,.075f,t)*(1-Smooth(.095f,.215f,t));
    float edge=ceilf(h*.5f*closed);
    DrawRectangleRec({0,0,w,edge},BLACK);
    DrawRectangleRec({0,h-edge,w,edge},BLACK);
    // 闭合时白边收尽，奇数高度两块黑幕重叠一行，避免中间漏光。
    float soft=fminf(h*.035f,h*.5f-edge);
    if (soft<=0) { return; }
    float glow=Smooth(0,.12f,closed)*(1-Smooth(.90f,1.f,closed));
    auto rim=[&](float start,float end,Color a,Color b)
    {
        float y=edge+soft*start,span=soft*(end-start);
        DrawRectangleGradientEx({0,y,w,span},a,b,b,a);
        DrawRectangleGradientEx({0,h-y-span,w,span},b,a,a,b);
    };
    Color white=Fade(WHITE,.87f*glow),mist=Fade(WHITE,.25f*glow);
    rim(0,.27f,Fade(BLACK,glow),white);
    rim(.27f,.60f,white,mist);
    rim(.60f,1,mist,Fade(WHITE,0));
#if 0 // 旧弧形遮罩已停用，快门边缘始终保持水平。
    float soft=h*.036f;
    float depth=Lerp(-soft,h*.5f+soft*1.5f,closed);
    float curve=h*.34f*closed*(1-closed);
    const float band[]={-h,-1.4f*soft,-.58f*soft,-.14f*soft,.18f*soft,.52f*soft,soft};
    const Color tint[]={{4,7,10,255},{4,7,10,255},{34,39,45,250},{236,242,245,211},
                        {255,255,255,117},{255,255,255,35},{255,255,255,0}};
    rlSetTexture(rlGetTextureIdDefault());
    rlBegin(RL_QUADS);
    for (int side=0;side<2;++side)
    {
        auto point=[&](float u,int row)
        {
            float x=w*(u+1)*.5f,y=depth+curve*u*u+band[row];
            Color c=tint[row];
            rlColor4ub(c.r,c.g,c.b,c.a);
            rlVertex2f(side?w-x:x,side?h-y:y);
        };
        for (int i=0;i<40;++i)
        {
            float a=i*.05f-1,b=a+.05f;
            for (int j=0;j<6;++j)
            {
                point(a,j); point(a,j+1); point(b,j+1); point(b,j);
            }
        }
    }
    rlEnd();
    rlSetTexture(0);
#endif
}

void DrawPhotoFeedback(const RenderTexture2D& photo,Texture2D& fallback)
{
    if (trip.printAt<0) { return; }
    float t=float(GetTime()-trip.printAt);
    float w=float(GetScreenWidth()),h=float(GetScreenHeight());
    if (w<=0 || h<=0) { return; }
    // 利用黑幕动画期间上传已准备好的缩图，不等写盘，也不短暂显示空白相纸。
    bool ready=trip.printFromImage?UpdatePhotoThumbnail(fallback):IsRenderTextureValid(photo);
    if (t<.215f) { DrawShutterBlink(w,h,t); return; }
    t-=.215f;
    if (t>=1.25f) { trip.printAt=-1; return; }
    if (!ready) { return; }
    Texture2D picture=trip.printFromImage?fallback:photo.texture;

    // 按当前窗口等比放下整张照片，预留相纸白边和倾斜时的空间。
    float aspect=float(picture.width)/picture.height;
    float ih=fminf(.23f*w/(aspect+.18f),.23f*h/(1.16f+.08f*aspect));
    float iw=ih*aspect,border=.045f*ih;
    float pw=iw+2*border,ph=ih+3.5f*border;
    float turn=Smooth(0,.31f,t),settle=Smooth(.29f,.46f,t);
    float fly=Smooth(.76f,1.25f,t);
    float alpha=Smooth(0,.06f,t)*(1-Smooth(.78f,1,fly));
    float size=(.64f+.36f*turn)*(1-.94f*fly);
    float x=w*Lerp(.5f,.046f,fly);
    float y=h*(Lerp(.5f,.925f,fly)+.04f*(1-turn)-.065f*sinf(PI*fly));

    // 在独立透视镜头前绕相纸中心转动，深度测试关闭，山体不会挡住照片。
    Camera3D lens={{0,0,2},{0,0,0},{0,1,0},30,CAMERA_PERSPECTIVE};
    float unit=4*tanf(15*DEG2RAD)/h;
    BeginMode3D(lens);
    rlDisableDepthTest();
    rlPushMatrix();
    rlTranslatef((x-w*.5f)*unit,(h*.5f-y)*unit,0);
    rlRotatef(-4+2*turn+14*fly,0,0,1);
    rlRotatef(-76+83*turn-7*settle+46*fly,0,1,0);
    rlRotatef(10*(1-turn)-16*fly,1,0,0);
    rlScalef(size*unit,-size*unit,unit);
    Rectangle sheet={-pw*.5f,-ph*.5f,pw,ph};
    for (int i=1;i<=4;++i)
    {
        float spread=border*.23f*i;
        DrawRectangleRec({sheet.x-spread,sheet.y+border-spread,pw+2*spread,ph+2*spread},Fade(BLACK,.095f*alpha));
    }
    DrawRectangleRec({sheet.x,sheet.y+border*.22f,pw,ph},Fade({175,164,144,255},alpha));
    DrawRectangleRec(sheet,Fade({253,249,238,255},alpha));
    Rectangle image={sheet.x+border,sheet.y+border,iw,ih};
    // 渲染纹理从左下开始，原图缩略图已经是正向，只有前者需要翻转。
    Rectangle source={0,0,float(picture.width),trip.printFromImage?float(picture.height):-float(picture.height)};
    DrawTexturePro(picture,source,image,{},0,Fade(WHITE,alpha*(.4f+.6f*Smooth(0,.32f,t))));
    Color gleam=Fade(WHITE,alpha*.22f*(1-turn));
    DrawRectangleGradientEx(sheet,gleam,Fade(WHITE,0),Fade(WHITE,0),gleam);
    rlPopMatrix();
    EndMode3D();
}

void DrawFieldHUD(bool hud,bool handheld,float x,float z)
{
    float left=22-ox/scaleUI,top=22-oy/scaleUI,bottom=698+oy/scaleUI;
    if (trip.camera)
    {
        const char* cameraKeys=TextFormat("%s / %s 变焦    %s 拍摄    %s 返回",
            Shortcut(ActZoomIn),Shortcut(ActZoomOut),Shortcut(ActPhoto),Shortcut(ActCamera));
        if (handheld)
        {
            if (multiplayer)
            {
                Tile(343,bottom-42,594,42);
                const char* tip=TextFormat("%s    %s 架设 / 收回三脚架",cameraKeys,Shortcut(ActTripod));
                CenterText(640,bottom-31,tip,fminf(19.f,565.f*19/MeasureTextEx(uiFont,tip,19,1).x),paper);
            }
            else
            {
                Tile(444,bottom-42,392,42);
                CenterText(640,bottom-31,cameraKeys,fminf(19.f,370.f*19/MeasureTextEx(uiFont,cameraKeys,19,1).x),paper);
            }
        }
        else
        {
            // 机身素材或渲染目标不可用时保留原取景器，仍可完成摄影委托。
            float radius=.15f*std::min(GetScreenWidth(),GetScreenHeight());
            Vector2 center=UIPos(640,360);
            DrawRing(center,radius-1.5f,radius,0,360,72,Fade(paper,.5f));
            DrawCircleV(center,2.f*scaleUI,paper);
            Tile(380,bottom-58,520,58);
            CenterText(640,bottom-49,TextFormat("%.1fx    %s",trip.zoom,cameraKeys),17,paper);
            CenterText(640,bottom-23,multiplayer?TextFormat("%s 架设 / 收回三脚架",Shortcut(ActTripod)):
                TextFormat("体力 %.0f    体温 %.1f°C    海拔 %.0f m",run.energy,run.temp,run.alt),15,teal);
            // if (trip.flash>0) { DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),Fade(paper,trip.flash*1.8f)); }
            // 无机身素材时也走同一个眨眼效果，避免重复闪白。
        }
        if (trip.messageTime>0)
        {
            float y=handheld?top-9:top+35;
            Tile(392,y,496,45); CenterText(640,y+12,trip.message,18,teal);
        }
        return;
    }
    if (!hud) { return; }
    // 左上角从山峰卡下沿顺排，每块面板返回下一块的起点。
    float y=top+101;
    if (multiplayer) { y=DrawRoomStatus(left,y); }
    y=DrawClimbVitals(left,y);
    if (multiplayer)
    {
        if (trip.messageTime>0)
        {
            Tile(left,y,274,42);
            CenterText(left+137,y+11,trip.message,fminf(15.f,248.f*15/MeasureTextEx(uiFont,trip.message,15,1).x),teal);
        }
        return;
    }
    Tile(left,y,274,trip.folded?36:107);
    Label(left+15,y+8,run.trial?TextFormat("试玩   %s 浏览委托",Shortcut(ActJournal)):TextFormat("%s  委托   %d / 4",Shortcut(ActJournal),run.jobsDone),16,teal);
    CenterText(left+222,y+9,TextFormat("%s %s",Shortcut(ActTrack),trip.folded?"展开":"收起"),14,muted);
    if (run.trial && !trip.folded)
    {
        Label(left+15,y+36,trialAreas[mountain].name,20,gold);
        float distance=hypotf(x-trialSign.x,z-trialSign.z);
        Label(left+158,y+39,TextFormat("路牌 %.0f m",distance),16,muted);
        Label(left+15,y+66,TextFormat("橙色围栏外可观景，按 %s 查看路牌",Shortcut(ActUse)),15,paper);
        Label(left+15,y+87,TextFormat("本局不计进度    %s 暂停",Shortcut(ActPause)),14,muted);
    }
    else if (!trip.folded)
    {
        bool summit=trip.tracked==4;
        auto job=SceneJob(mountain,summit?0:trip.tracked);
        Label(left+15,y+36,summit?"登顶":job.title,20,gold);
        if (!summit && job.kind!=VisitSite)
        {
            CenterText(left+211,y+40,TextFormat("%d / %d",JobProgress(job),job.target),15,muted);
        }
        const char* hint=summit?"靠近峰旗，或在暂停菜单结束探险":job.hint;
        float size=fminf(16,16*245.f/MeasureTextEx(uiFont,hint,16,1).x);
        Label(left+15,y+66,hint,size,paper);
        // 根据追踪内容提示操作，保留自己找路的空间。
        const char* controls=TextFormat("%s 摄影   %s 露营   %s 长按搜寻",Shortcut(ActCamera),Shortcut(ActCamp),Shortcut(ActUse));
        if (SurveyReady(mountain) && !research[mountain].claimed) { controls=TextFormat("调查完成，按 %s 领取奖励",Shortcut(ActJournal)); }
        else if (summit) { controls=run.jobsDone==4?"登顶即可达成 BEST END":TextFormat("%s 查看未完成委托",Shortcut(ActJournal)); }
        else if (job.kind==CampNight) { controls=TextFormat("在干地按 %s 扎营，连续休息 5 秒",Shortcut(ActCamp)); }
        else if (job.kind==FireRest)
        {
            controls=run.items[2] || run.warm?TextFormat("选生火包按 %s    %s 休息",Shortcut(ActUseSlot),Shortcut(ActRest)):
                TextFormat("在溪岸停步，长按 %s 搜寻生火包",Shortcut(ActUse));
        }
        else if (job.kind==WildlifeShot || job.kind==VistaShot) { controls=TextFormat("%s 打开相机    %s 拍摄",Shortcut(ActCamera),Shortcut(ActPhoto)); }
        else if (job.kind==HighMarker) { controls=TextFormat("%s 标记新位置    %s 查看地图",Shortcut(ActMark),Shortcut(ActMap)); }
        else if (job.kind==FindSupplies) { controls=TextFormat("停步长按 %s 两秒   搜寻点相隔 14 m",Shortcut(ActUse)); }
        Label(left+15,y+87,controls,fminf(14.f,245.f*14/MeasureTextEx(uiFont,controls,14,1).x),muted);
    }
    y+=trip.folded?44:115;
    if (trip.atEvent && !run.resting && !NearTrialSign(x,z))
    {
        Tile(left,y,274,49);
        Label(left+14,y+13,TextFormat("%s  调查   %s",Shortcut(ActUse),encounterNames[trip.event]),17,gold);
        y+=57;
    }
    if (trip.search>0)
    {
        Tile(left,y,274,46);
        Label(left+15,y+6,TextFormat("正在搜寻    移动或松开 %s 取消",Shortcut(ActUse)),15,paper);
        Meter(left+15,y+31,244,trip.search*.5f,teal);
        y+=54;
    }
    if (trip.messageTime>0)
    {
        // 大倍率 HUD 下，搜寻和奇遇提示可能堆到第一格的常驻名称上。
        float messageX=left;
        if (y+42>bottom-128) { messageX=503; y=top+177; }
        Tile(messageX,y,274,42);
        float size=fminf(17,17*248.f/MeasureTextEx(uiFont,trip.message,17,1).x);
        CenterText(messageX+137,y+11,trip.message,size,teal);
    }
    if (run.seconds<6 && !run.resting && !run.falling && trip.messageTime<=0)
    {
        float fade=Smooth(0,.7f,run.seconds)*(1-Smooth(4.5f,6,run.seconds));
        float middle=top+156;
        Box(397,middle,486,98,Fade(ink,.69f*fade));
        CenterText(640,middle+11,TextFormat("%s   /   %d m",routes[mountain].name,routes[mountain].peak),30,Fade(paper,fade));
        CenterText(640,middle+59,run.trial?"自由漫游    /    试玩不记录进度，退出后仍锁定":TextFormat("寻找山顶的橙色峰旗，或按 %s 挑选沿途委托",Shortcut(ActJournal)),18,Fade(gold,fade));
    }
}
