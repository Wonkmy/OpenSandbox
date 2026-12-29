#include "GroupPhoto.h"
#include "Controls.h"
#include "ClimbSession.h"
#include "Expedition.h"
#include "Multiplayer.h"
#include "MountainUI.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>

snow::net::Tripod LocalTripod()
{
    if (!trip.tripodActive) { return {}; }
    const auto& cam=trip.tripod;
    Vector3 p=cam.position,d=Vector3Normalize(cam.target-p);
    return {true,p.x,p.y,p.z,atan2f(d.x,-d.z),asinf(Clamp(d.y,-1,1))};
}

void DrawTripod(const snow::net::Tripod& stand,int slot,float zoom,float flash,int& triangles)
{
    // 视锥判断移到 DrawClimbers，机身与编号共用一次判断。
    Vector3 center={stand.x,stand.y,stand.z};
    Vector3 top=center-Vector3{0,.12f,0};
    for (int i=0;i<3;i++)
    {
        float a=stand.yaw+i*2*PI/3;
        Vector3 end=center+Vector3{.48f*cosf(a),-eyeHeight,.48f*sinf(a)};
        Vector3 slope;
        float h;
        if (FloorAt(end.x,end.z,end.y+.74f,h,slope) && fabsf(h-end.y)<.85f) { end.y=h; }
        DrawCylinderEx(top,end,.021f,.014f,5,{55,67,74,255});
    }
    Vector3 dir={sinf(stand.yaw)*cosf(stand.pitch),sinf(stand.pitch),-cosf(stand.yaw)*cosf(stand.pitch)};
    DrawCubeV(center,{.24f,.18f,.19f},{38,46,57,255});
    float barrel=.25f+.07f*zoom;
    DrawCylinderEx(center,center+dir*barrel,.085f,.067f,8,{61,78,94,255});
    // 机身色带和画面中的机位编号用同一颜色，房间内可区分不同人的相机。
    Color tint=accents[slot%6];
    DrawCylinderEx(center+dir*barrel,center+dir*(barrel+.01f),.06f,.06f,8,ColorLerp(tint,WHITE,flash));
    DrawCubeV(center+Vector3{0,-.045f,0},{.245f,.03f,.195f},tint);
    bool blink=flash>.05f; // 只有按下快门才闪灯。
    if (blink) { DrawCubeV(center+Vector3{0,.102f,0},{.038f,.024f,.038f},RED); }
    triangles+=blink?160:148;
}

#if 0 // 保留旧版自动倒计时。手动快门仅显示实时取景，不绘制定时提示。
void DrawCountdown(double now,bool framed,const std::vector<TripodTimer>& nearby)
{
    /* 旧版在同一个位置只显示一条提示，多个摄影者会相互覆盖。
    const char* hint=own?(framed?"已在画幅内    T 取消":"走入镜头    T 取消"):"队友正在定时合影";
    Tile(451,205,378,48);
    Label(468,218,TextFormat("合影  %02d 秒",int(ceil(left))),20,gold);
    CenterText(711,220,hint,17,paper);
    */
    // 本人固定在中上方，其他机位放在房间信息下方。
    if (trip.shutterAt>now)
    {
        int slot=OnlineSpawnSlot();
        Tile(412,205,456,48);
        Label(428,219,TextFormat("我的机位 %02d",slot+1),18,accents[slot%6]);
        CenterText(600,216,TextFormat("%02d 秒",int(std::ceil(trip.shutterAt-now))),22,gold);
        CenterText(720,220,framed?"已在画幅内":"走入镜头",17,paper);
        Label(793,220,"T 取消",16,muted);
    }
    if (nearby.empty()) { return; }
    // 默认六人房可显示全部队友。扩容后优先显示最先曝光的五台，标题显示总数。
    int count=std::min(5,int(nearby.size()));
    float x=22-ox/scaleUI,y=248-oy/scaleUI;
    Tile(x,y,274,44+count*36.f);
    SymbolUI(ClockIcon,x+13,y+9,20,teal);
    Label(x+42,y+10,TextFormat("附近合影   %d",int(nearby.size())),17,teal);
    for (int i=0;i<count;i++)
    {
        const auto& timer=nearby[i];
        const auto& owner=*timer.owner;
        int seconds=int(std::ceil(timer.untilMs*.001-now));
        float row=y+38.f+36*i;
        Color tint=accents[owner.slot%6];
        Box(x+12,row,39,27,Fade(tint,.16f));
        CenterText(x+31,row+5,TextFormat("%02d",owner.slot+1),16,tint);
        Font font=RoomNameFont();
        float width=MeasureTextEx(font,owner.name.c_str(),18,1).x;
        float size=fminf(18,145*18/fmaxf(width,1));
        DrawTextEx(font,owner.name.c_str(),UIPos(x+61,row+(27-size)*.5f),size*scaleUI,scaleUI,paper);
        CenterText(x+237,row+4,TextFormat("%02d 秒",seconds),17,seconds<=3?gold:muted);
    }
}
#endif

// 原图始终不带字。单独保存拍摄当时的身份和位置，昵称允许空格、引号和中文。
bool SavePhotoTags(const std::string& path,const std::vector<PhotoTag>& tags)
{
    if (tags.empty()) { return true; }
    std::ofstream file(path+".people");
    for (const auto& t:tags)
    {
        file<<t.id<<" "<<t.x<<" "<<t.y<<" "<<t.self<<" "<<std::quoted(t.name)<<"\n";
    }
    file.close();
    return !file.fail();
}

namespace
{
std::vector<PhotoTag> people;
Font labelFont{};
bool showNames=false;
const char* message="";
}

void LoadPhotoTags(const std::string& path)
{
    people.clear();
    showNames=false;
    message="";
    if (labelFont.texture.id)
    {
        rlDrawRenderBatchActive();
        UnloadFont(labelFont);
        labelFont={};
    }
    if (path.empty()) { return; }
    std::ifstream input(path+".people");
    PhotoTag tag;
    while (people.size()<255 && input>>tag.id>>tag.x>>tag.y>>tag.self>>std::quoted(tag.name))
    {
        if (!tag.id || !std::isfinite(tag.x) || !std::isfinite(tag.y) || tag.x<0 || tag.x>1 ||
            tag.y<0 || tag.y>1 || !snow::net::ValidNickname(tag.name)) { continue; }
        people.push_back(tag);
    }
    if (people.empty()) { return; }
    // 使用照片自己的字图，离房后同伴的名字不一定仍在当前房间的字体里。
    std::string chars="我  #0123456789";
    for (const auto& t:people) { chars+=t.name; }
    labelFont=MakeNicknameFont(chars);
}

// 预览和导出共用标签排布。靠得太近时错开行，短引线保留与人物的对应关系。
static void PaintLabels(Rectangle frame,Image* image)
{
    Font font=labelFont.texture.id?labelFont:uiFont;
    float size=image?std::max(13.f,frame.height*.024f):std::max(11.f,14*scaleUI);
    float pad=size*.38f;
    std::vector<Rectangle> taken;
    for (const auto& t:people)
    {
        bool same=std::any_of(people.begin(),people.end(),[&](const PhotoTag& p){ return p.id!=t.id && p.name==t.name; });
        std::string text=(t.self?"我  ":"")+t.name;
        if (same) { text+=" #"+std::to_string(t.id); }
        float w=MeasureTextEx(font,text.c_str(),size,1).x+2*pad;
        float h=size+pad;
        Vector2 pin={frame.x+t.x*frame.width,frame.y+t.y*frame.height};
        Rectangle r={Clamp(pin.x-w*.5f,frame.x,frame.x+frame.width-w),
                     Clamp(pin.y-h-pad,frame.y,frame.y+frame.height-h),w,h};
        float start=r.y;
        for (int row=0;row<18;row++)
        {
            bool overlap=std::any_of(taken.begin(),taken.end(),[&](Rectangle other){ return CheckCollisionRecs(r,other); });
            if (!overlap) { break; }
            r.y=Clamp(start+(row%2?1:-1)*(1+row/2)*(h+2),frame.y,frame.y+frame.height-h);
        }
        taken.push_back(r);
        Vector2 from={r.x+r.width*.5f,r.y+h*.5f},pos={r.x+pad,r.y+pad*.42f};
        Color tint=t.self?gold:paper;
        Color bg={10,22,33,207};
        if (image)
        {
            ImageDrawLineEx(image,from,pin,std::max(1,int(size*.066f)),tint);
            ImageDrawRectangleRec(image,r,bg);
            ImageDrawTextEx(image,font,text.c_str(),pos,size,1,tint);
        }
        else
        {
            DrawLineEx(from,pin,1.3f*scaleUI,tint);
            DrawRectangleRounded(r,.29f,5,bg);
            DrawTextEx(font,text.c_str(),pos,size,1,tint);
        }
    }
}

static bool ExportPhoto(const std::string& path,bool withNames)
{
    namespace fs=std::filesystem;
    std::error_code error;
    fs::path folder=fs::path(path).parent_path()/"Exports";
    fs::create_directories(folder,error);
    if (error) { return false; }
    auto file=folder/(fs::path(path).stem().string()+(withNames?"_names.png":"_original.png"));
    if (!withNames) { return fs::copy_file(path,file,fs::copy_options::overwrite_existing,error); }
    Image image=LoadImage(path.c_str());
    if (!IsImageValid(image)) { return false; }
    PaintLabels({0,0,float(image.width),float(image.height)},&image);
    bool saved=ExportImage(image,file.string().c_str());
    UnloadImage(image);
    return saved;
}

void DrawPhotoTools(Rectangle frame,const std::string& path)
{
    if (Button(534,581,141,48,TextFormat("%s  %s昵称",Shortcut(ActNames),showNames?"隐藏":"显示"),showNames,!people.empty()) ||
        (!people.empty() && Pressed(ActNames))) { showNames=!showNames; }
    if (showNames) { PaintLabels(frame,nullptr); }
    bool original=Button(686,581,100,48,"导出原图");
    bool labeled=Button(797,581,120,48,"导出带昵称",false,!people.empty());
    if (original || labeled) { message=ExportPhoto(path,labeled)?"已导出到 Exports":"导出失败"; }
    Label(165,584,*message?message:people.empty()?"照片没有身份标签":TextFormat("按 %s 显示或隐藏昵称",Shortcut(ActNames)),17,teal);
}
