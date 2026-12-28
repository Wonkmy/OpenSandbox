#include "JournalUI.h"
#include "Climb.h"
#include "Expedition.h"
#include "Landscape.h"
#include "MountainUI.h"
#include "Settings.h"
#include "Trial.h"
#include "Wind.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

// 图鉴只在打开时扫描目录，只上传当前翻看的那张照片。
struct AlbumPage { std::string path; int mountain; };
static std::vector<AlbumPage> pages[topicCount];
static Texture2D previewPhoto{};
static int photoIndex=0;
static bool albumLoaded=false;

void CloseAlbum()
{
    if (previewPhoto.id) { UnloadTexture(previewPhoto); previewPhoto={}; }
    for (auto& list:pages) { list.clear(); }
    albumLoaded=false;
}

static void SelectPhoto(int topic,int index)
{
    if (previewPhoto.id) { UnloadTexture(previewPhoto); previewPhoto={}; }
    albumTopic=topic; photoIndex=index;
    if (index>=0 && index<int(pages[topic].size()))
    {
        previewPhoto=LoadTexture(pages[topic][index].path.c_str());
        if (previewPhoto.id) { SetTextureFilter(previewPhoto,TEXTURE_FILTER_BILINEAR); }
    }
}

static void ReadAlbum()
{
    PhotoReady(true);
    albumLoaded=true;
    if (DirectoryExists("../../FieldJournal"))
    {
        auto files=LoadDirectoryFilesEx("../../FieldJournal",".png",false);
        for (unsigned i=0;i<files.count;i++)
        {
            int topic=-1,id=-1;
            long long stamp=0;
            if (std::sscanf(GetFileName(files.paths[i]),"%lld_%d_%d.png",&stamp,&topic,&id)!=3) { continue; }
            if (topic<0 || topic>=topicCount || id<0 || id>=5) { continue; }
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
    SelectPhoto(std::max(0,albumTopic),0);
}

static void DrawAlbum()
{
    if (!albumLoaded) { ReadAlbum(); }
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
    Label(164,161,TextFormat("收录  %02d / %d",count,topicCount),20,teal);
    for (int i=0;i<topicCount;i++)
    {
        float x=164.f+i%3*116,y=203.f+i/3*59;
        bool found=!pages[i].empty();
        bool over=UIHit(RectUI(x,y,109,51));
        Box(x,y,109,51,i==albumTopic?gold:over?Color{51,78,98,255}:panel);
        CenterText(x+54,y+9,subjects[i],17,i==albumTopic?ink:found?paper:muted);
        CenterText(x+54,y+30,found?TextFormat("%d 张",int(pages[i].size())):"未收录",13,i==albumTopic?ink:found?teal:muted);
        if (over && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { SelectPhoto(i,0); uiClick.store(true); }
    }
    auto& list=pages[albumTopic];
    int total=int(list.size());
    Label(536,161,subjects[albumTopic],23,gold);
    if (total)
    {
        Label(698,165,TextFormat("%s     /     %d 张",routes[list[photoIndex].mountain].name,total),17,muted);
    }
    Box(533,199,584,302,{6,15,23,255});
    if (previewPhoto.id)
    {
        float w=float(previewPhoto.width),h=float(previewPhoto.height);
        float scale=fminf(584/w,302/h);
        DrawTexturePro(previewPhoto,{0,0,w,h},RectUI(825-w*scale*.5f,350-h*scale*.5f,w*scale,h*scale),{},0,WHITE);
    }
    else
    {
        SymbolUI(PeakIcon,804,296,42,muted);
        const char* tip=albumTopic>=landscapeTopic?"在这座山按 C 拍摄风景":"把动物对准取景框中心，按鼠标左键拍摄";
        CenterText(825,370,total?"无法读取照片":tip,19,muted);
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
    Label(166,580,note,18,teal);
    Label(166,614,run.trial?"试玩可以拍照和识别物种，照片不会保存到图鉴。":
        "照片保存在程序旁的 FieldJournal 目录，重试和下山均保留。",16,muted);
}

static void DrawJobs(int id,bool active)
{
    bool preview=!MountainUnlocked(id);
    if (preview) { active=false; }
    Label(165,159,TextFormat("%s   /   %d m",routes[id].name,routes[id].peak),23,paper);
    Label(473,164,preview?"委托预览    /    正式解锁后可完成并领取奖励":
        active?TextFormat("委托 %d / 4    已赚取 %d 金币",run.jobsDone,run.jobGold):"自由选择顺序，完成后立即获得金币",18,teal);
    for (int i=0;i<5;i++)
    {
        FieldJob job=i<4?jobs[id][i]:FieldJob{VisitSite,1,summitReward,"登顶","自行寻找路线，靠近山顶的橙色峰旗"};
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
        const char* input[]={"抵达时自动记录","C 相机   /   左键拍摄","F 标记新位置",
            TextFormat("按 %s 生火，再按 %s 休息",KeyLabel(settings.keys[8]),KeyLabel(settings.keys[5])),
            "B 扎营   /   在干地停留","离开基地后，停步长按 X 两秒","C 相机   /   左键拍摄"};
        Label(371,y+37,i==4?"登顶将结束本次探险":input[job.kind],15,muted);
        if (active && !done && i<4 && job.kind!=VisitSite)
        {
            const char* unit=job.kind==HighMarker || job.kind==VistaShot?" m":
                job.kind==CampNight || job.kind==FireRest?" 秒":"";
            CenterText(815,y+25,TextFormat("%d / %d%s",JobProgress(job),job.target,unit),15,muted);
        }
        GoldCoin(900,y+32,9);
        Label(919,y+22,TextFormat("+%d",job.reward),18,gold);
        CenterText(1041,y+23,preview?"未解锁":!active?(i==4?"最终目标":"可选"):done?"已完成":selected?"追踪中":"追踪",18,c);
        if (over && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            trip.tracked=i; trip.folded=false; uiClick.store(true);
        }
    }
    Label(165,585,preview?"试玩仅供漫游，照片、标记、委托和登顶均不计入正式记录。":"完成全部委托后登顶可达成最佳结局，也可在暂停菜单结束探险。",17,muted);
    Label(165,612,"C 摄影     B 露营     X 搜寻     F 标记     T 收起追踪",16,teal);
}

bool DrawJournal(int id,bool active)
{
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{4,13,23,164});
    Tile(128,65,1024,592);
    Label(165,95,"探险手记",32,paper);
    if (Button(417,88,163,46,"本山委托",!albumTab)) { albumTab=false; }
    if (Button(591,88,163,46,"摄影图鉴",albumTab)) { albumTab=true; }
    Box(164,146,951,1,Fade(muted,.36f));
    if (albumTab) { DrawAlbum(); } else { DrawJobs(id,active); }
    if (Button(929,588,185,45,"返回   Esc") || IsKeyPressed(KEY_ESCAPE))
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
    Tile(310,132,660,456);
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
    if (Button(350,503,580,47,"离开   Esc") || IsKeyPressed(KEY_ESCAPE)) { selection=2; }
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
    const char* status=TextFormat("体力 %.0f    体温 %.1f°C    海拔 %.0f m",run.energy,run.temp,run.alt);
    float size=fminf(24,lcd.width*.92f/MeasureTextEx(uiFont,status,24,1).x*24);
    float width=MeasureTextEx(uiFont,status,size,1).x;
    DrawRectangleRec({lcd.x,lcd.y+lcd.height-40,lcd.width,40},Fade(BLACK,.53f));
    DrawTextEx(uiFont,status,{center.x-width*.5f,lcd.y+lcd.height-20-size*.5f},size,1,paper);
    // 电子快门只作用在背屏，外面的山景和手套不闪白。
    if (trip.flash>0) { DrawRectangleRec(lcd,Fade(BLACK,trip.flash*5.5f)); }
}

void DrawFieldHUD(bool hud,bool handheld,float x,float z)
{
    float left=22-ox/scaleUI,top=22-oy/scaleUI,bottom=698+oy/scaleUI;
    if (trip.camera)
    {
        if (handheld)
        {
            Tile(444,bottom-42,392,42);
            CenterText(640,bottom-31,"滚轮变焦     鼠标左键拍摄     C 返回",19,paper);
        }
        else
        {
            // 机身素材或渲染目标不可用时保留原取景器，仍可完成摄影委托。
            float radius=.15f*std::min(GetScreenWidth(),GetScreenHeight());
            Vector2 center=UIPos(640,360);
            DrawRing(center,radius-1.5f,radius,0,360,72,Fade(paper,.5f));
            DrawCircleV(center,2.f*scaleUI,paper);
            Tile(380,bottom-58,520,58);
            CenterText(640,bottom-49,TextFormat("%.1fx    滚轮变焦     鼠标左键拍摄     C 返回",trip.zoom),19,paper);
            CenterText(640,bottom-23,TextFormat("体力 %.0f    体温 %.1f°C    海拔 %.0f m",run.energy,run.temp,run.alt),15,teal);
            if (trip.flash>0) { DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),Fade(paper,trip.flash*1.8f)); }
        }
        if (trip.messageTime>0)
        {
            float y=handheld?top-9:top+35;
            Tile(392,y,496,45); CenterText(640,y+12,trip.message,18,teal);
        }
        return;
    }
    if (!hud) { return; }
    float y=top+101;
    Tile(left,y,274,trip.folded?36:107);
    Label(left+15,y+8,run.trial?"单次试玩    J  浏览委托":TextFormat("J  委托   %d / 4",run.jobsDone),17,teal);
    Label(left+197,y+9,trip.folded?"T 展开":"T 收起",15,muted);
    if (run.trial && !trip.folded)
    {
        Label(left+15,y+36,trialAreas[mountain].name,20,gold);
        float distance=hypotf(x-trialSign.x,z-trialSign.z);
        Label(left+158,y+39,TextFormat("路牌 %.0f m",distance),16,muted);
        Label(left+15,y+66,"橙色围栏外可观景，按 X 查看路牌",15,paper);
        Label(left+15,y+87,"本局不计进度    Esc 暂停",14,muted);
    }
    else if (!trip.folded)
    {
        bool summit=trip.tracked==4;
        auto& job=jobs[mountain][summit?0:trip.tracked];
        Label(left+15,y+36,summit?"登顶":job.title,20,gold);
        if (!summit && job.kind!=VisitSite)
        {
            CenterText(left+211,y+40,TextFormat("%d / %d",JobProgress(job),job.target),15,muted);
        }
        const char* hint=summit?"靠近峰旗，或在暂停菜单结束探险":job.hint;
        float size=fminf(16,16*245.f/MeasureTextEx(uiFont,hint,16,1).x);
        Label(left+15,y+66,hint,size,paper);
        Label(left+15,y+87,"C 摄影     B 露营     X 长按搜寻",14,muted);
    }
    y+=trip.folded?44:115;
    if (trip.atEvent && !run.resting && !NearTrialSign(x,z))
    {
        Tile(left,y,274,49);
        Label(left+14,y+13,TextFormat("X  调查   %s",encounterNames[trip.event]),17,gold);
        y+=57;
    }
    if (trip.search>0)
    {
        Tile(left,y,274,46);
        Label(left+15,y+6,"正在搜寻    移动或松开 X 取消",15,paper);
        Meter(left+15,y+31,244,trip.search*.5f,teal);
        y+=54;
    }
    if (trip.messageTime>0)
    {
        Tile(left,y,274,42);
        float size=fminf(17,17*248.f/MeasureTextEx(uiFont,trip.message,17,1).x);
        CenterText(left+137,y+11,trip.message,size,teal);
    }
    if (run.seconds<6 && !run.resting && !run.falling && trip.messageTime<=0)
    {
        float fade=Smooth(0,.7f,run.seconds)*(1-Smooth(4.5f,6,run.seconds));
        float middle=top+156;
        Box(397,middle,486,98,Fade(ink,.69f*fade));
        CenterText(640,middle+11,TextFormat("%s   /   %d m",routes[mountain].name,routes[mountain].peak),30,Fade(paper,fade));
        CenterText(640,middle+59,run.trial?"自由漫游    /    试玩不记录进度，退出后仍锁定":"寻找山顶的橙色峰旗，或按 J 挑选沿途委托",18,Fade(gold,fade));
    }
}
