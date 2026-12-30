#include "Climbers.h"
#include "ClimbSession.h"
#include "Outfit.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>

// 手势只接管上身。以肩为原点，分别给上臂和前臂指定方向，混合时保持骨段长度。
using HandSign=snow::net::Gesture;
static bool GestureArm(HandSign kind,float t,float blend,float side,Vector3 shoulder,Vector3& elbow,Vector3& hand)
{
    if (blend<=0) { return false; }
    Vector3 upper{},lower{};
    switch (kind)
    {
    case HandSign::Wave:
        if (side<0) { return false; }
        upper={.23f,.145f,.106f};
        lower={.145f*sinf(9*t),.22f,.032f};
        break;
    case HandSign::Follow:
        // 右手指路，左手向前带一下。
        upper={.06f*side,-.036f,.28f};
        lower={-.05f*side,.046f,.25f};
        if (side<0)
        {
            upper={-.11f,-.24f,.11f};
            lower={.035f,.12f+.17f*sinf(5*t),.20f};
        }
        break;
    case HandSign::Wait:
        if (side<0) { return false; }
        upper={.09f,-.11f,.26f};
        lower={-.075f,.19f,.17f};
        break;
    case HandSign::Danger:
        // 两只手臂前后错开，交叉示警。
        upper={-.11f*side,-.115f,.25f};
        lower={-.205f*side,.19f+.04f*sinf(8*t),.076f*side};
        break;
    case HandSign::Thanks:
        if (side<0) { return false; }
        upper={.067f,-.184f,.21f};
        lower={-.061f,.16f,.19f};
        break;
    case HandSign::Come:
        if (side<0) { return false; }
        upper={.062f,-.045f,.28f};
        lower={-.05f,.18f,.19f*cosf(7*t)};
        break;
    case HandSign::Photo:
        upper={.070f,.013f,.28f};
        lower={-.189f*side,.147f+.04f*side,.09f};
        break;
    case HandSign::Cheer:
        upper={side*.17f,.205f+.093f*sinf(7*t),.048f};
        lower={-side*(.055f-.079f*sinf(7*t)),.246f,.031f};
        break;
    default: return false;
    }
    Vector3 arc={.083f*side,0,.16f};
    arc=arc*(4*blend*(1-blend));
    Vector3 forearm=hand-elbow;
    elbow=shoulder+Vector3Normalize(Vector3Lerp(elbow-shoulder,upper,blend)+arc)*.29f;
    hand=elbow+Vector3Normalize(Vector3Lerp(forearm,lower,blend)+arc)*.255f;
    return true;
}

// 造型页沿用游戏里的部件尺寸和关节，仅在近距离预览时细化轮廓、倒角和光照。
static int DrawPreviewPart(Vector3 a,Vector3 b,Vector3 side,Vector3 face,float w,float d,
                           float taper,Color color,bool rounded,bool caps)
{
    struct Point { Vector3 pos; Color tint; };
    Point ring[4][16];
    const float length=Vector3Distance(a,b);
    if (length<.00001f) { return 0; }
    const Vector3 axis=(b-a)/length;
    const float bevel=caps?fminf(length*.24f,fminf(w,d)*.30f):0;
    const float curve=rounded?.51f:.72f; // 脸部正面留出平面，四肢的截面更圆。
    auto shade=[&](Vector3 n)
    {
        // 光源固定在镜头左上方，旋转时高光沿衣物移动。右后方用冷色轮廓光提亮深色衣物。
        float key=fmaxf(0,Vector3DotProduct(n,{-.52f,.66f,.54f}));
        float rim=fmaxf(0,Vector3DotProduct(n,{.78f,.35f,-.52f}));
        float light=.72f+.12f*n.y+.40f*key;
        auto channel=[&](float v,float edge){ return static_cast<unsigned char>(fminf(255,v*light+edge*rim*rim)); };
        return Color{channel(color.r,23),channel(color.g,32),channel(color.b,42),255};
    };
    // 每个圆角采样四点。沿轴线依次放置底盖、下沿、上沿、顶盖，颜色按顶点平滑过渡。
    constexpr Vector2 arc[]={{1,0},{.866f,.5f},{.5f,.866f},{0,1}};
    for (int i=0;i<16;++i)
    {
        int corner=i/4;
        float sx=corner==0 || corner==3?1.f:-1.f,sy=corner<2?1.f:-1.f;
        Vector2 t=arc[corner%2?3-i%4:i%4];
        Vector3 edge=side*(sx*w*(1-curve+curve*t.x))+face*(sy*d*(1-curve+curve*t.y));
        Vector3 normal=Vector3Normalize(side*(sx*d*t.x)+face*(sy*w*t.y));
        Vector3 wall=Vector3Normalize(normal+axis*((1-taper)*Vector3DotProduct(normal,edge)/length));
        Color tint=shade(wall);
        ring[1][i]={a+axis*bevel+edge,tint};
        ring[2][i]={b-axis*bevel+edge*taper,tint};
        if (caps)
        {
            Vector3 inset=(side*(sx*t.x)+face*(sy*t.y))*bevel;
            ring[0][i]={a+edge-inset,shade(Vector3Normalize(normal*.35f-axis))};
            ring[3][i]={b+edge*taper-inset,shade(Vector3Normalize(normal*.35f+axis))};
        }
    }
    auto emit=[](const Point& v)
    {
        rlColor4ub(v.tint.r,v.tint.g,v.tint.b,255);
        rlVertex3f(v.pos.x,v.pos.y,v.pos.z);
    };
    const Point bottom{a,shade(axis*-1.f)},top{b,shade(axis)};
    for (int i=0;i<16;++i)
    {
        int j=(i+1)%16;
        for (int k=caps?0:1;k<(caps?3:2);++k)
        {
            emit(ring[k][i]); emit(ring[k][j]); emit(ring[k+1][j]);
            emit(ring[k][i]); emit(ring[k+1][j]); emit(ring[k+1][i]);
        }
        if (caps)
        {
            emit(bottom); emit(ring[0][j]); emit(ring[0][i]);
            emit(top); emit(ring[3][i]); emit(ring[3][j]);
        }
    }
    return caps?128:32;
}

// 角色局部坐标：X 向右，Y 向上，Z 向前。关节和衣物共用一批顶点，不为每件装备建网格。
int DrawClimberModel(const ClimberPose& p,const ClimbSession* scene,Vector3 lamp,float distance)
{
    const auto& look=p.look;
    int faceStyle=look.style[0],coat=look.style[1],pants=look.style[2],boot=look.style[3];
    // 以前固定使用橙色外套和深蓝裤子，现在按四个独立色号取色。
    const Color hair=OutfitColor(look.color[0]),shell=OutfitColor(look.color[1]);
    const Color trouser=OutfitColor(look.color[2]),shoe=OutfitColor(look.color[3]);
    const Color orange=coat==1?ColorLerp(shell,WHITE,.53f):ColorBrightness(shell,-.14f);
    constexpr Color navy={43,59,76,255};
    constexpr Color rubber={29,34,42,255},pack={31,104,107,255},flap={57,140,138,255};
    constexpr Color strap={47,51,56,255},snow={232,227,205,255},glass={83,186,212,255};
    bool close=distance<18,farAway=distance>46;
    Vector3 front={sinf(p.yaw),0,-cosf(p.yaw)},right={-front.z,0,front.x},up={0,1,0};
    auto world=[&](Vector3 v){ return p.feet+right*v.x+up*v.y+front*v.z; };
    Vector3 lightDir={.4f,.53f,.74f};
    float light=1.03f,emission=0,fog=0;
    if (scene)
    {
        const auto& play=*scene;
        lightDir={Vector3DotProduct(right,play.skySun),play.skySun.y,Vector3DotProduct(front,play.skySun)};
        Vector3 delta=p.feet+up-play.camera.position;
        float beam=Smooth(.85f,.97f,Vector3DotProduct(Vector3Normalize(delta),lamp))*(1-Smooth(7,30,distance));
        beam=fmaxf(beam,ClimberLightAt(p.feet+up));
        light=Lerp((.34f+.66f*play.daylightFactor)*(1-.15f*play.weather.y),1,beam);
        fog=(1-expf(-distance*(.001f+.046f*play.weather.z)))*Smooth(.065f,.18f,play.weather.z);
        fog=1-(1-fog)*expf(-.014f*play.weather.w*fminf(24,distance));
        if (mountain==0)
        {
            float depth=fminf(distance,85)*(1-.76f*Smooth(12,64,fmaxf(p.feet.y,play.y)));
            fog=Lerp(fog,1,(1-Smooth(14,51,play.y))*(1-expf(-fmaxf(0,depth-3)*.026f)));
        }
    }
    Vector3 mist=Vector3Lerp({58,82,122},{187,205,229},scene?scene->daylightFactor:1.f)*fog;
    int count=0;
    auto vertex=[](Vector3 v){ rlVertex3f(v.x,v.y,v.z); };
    auto tri=[&](Vector3 a,Vector3 b,Vector3 c){ vertex(a); vertex(b); vertex(c); ++count; };
    auto paint=[&](Color color,Vector3 normal)
    {
        float sunlit=fmaxf(0,Vector3DotProduct(normal,lightDir));
        float shade=fmaxf(emission,(.74f+.10f*normal.y+.30f*sunlit)*light)*(1-fog);
        auto channel=[&](float value,float haze){ return static_cast<unsigned char>(fminf(255,value*shade+haze)); };
        rlColor4ub(channel(color.r,mist.x),channel(color.g,mist.y),channel(color.b,mist.z),
                   static_cast<unsigned char>(255*p.alpha));
    };

    // 两端不同宽度的截面沿骨段旋转。四边截面用于四肢，近景躯干才用八边截面。
    auto part=[&](Vector3 a,Vector3 b,float w,float d,float taper,Color color,bool rounded=false,bool caps=true)
    {
        const Vector2 corners[]={{1,1},{-1,1},{-1,-1},{1,-1}};
        const Vector2 chamfer[]={{1,.55f},{.58f,1},{-.58f,1},{-1,.55f},{-1,-.55f},{-.58f,-1},{.58f,-1},{1,-.55f}};
        int n=rounded && !farAway?8:4;
        const auto* profile=n==8?chamfer:corners;
        Vector3 axis=Vector3Normalize(b-a);
        // 用右轴在截面上的投影稳定衣袖方向，横放的防潮垫改用竖轴。
        Vector3 side=fabsf(axis.x)>.92f?Vector3{0,1,0}:Vector3Normalize(Vector3{1,0,0}-axis*axis.x);
        Vector3 face=Vector3CrossProduct(side,axis);
        if (!scene)
        {
            // 只有造型页不传场景。实机、三脚架和照片继续使用下方的低面数模型。
            count+=DrawPreviewPart(world(a),world(b),world(side)-p.feet,world(face)-p.feet,
                                   w,d,taper,color,rounded,caps);
            return;
        }
        Vector3 base[8],top[8];
        for (int i=0;i<n;++i)
        {
            Vector3 edge=side*(w*profile[i].x)+face*(d*profile[i].y);
            base[i]=world(a+edge);
            top[i]=world(b+edge*taper);
        }
        for (int i=0;i<n;++i)
        {
            int j=(i+1)%n;
            Vector2 edge=Vector2Subtract(profile[j],profile[i]);
            paint(color,Vector3Normalize(side*(edge.y*d)-face*(edge.x*w)));
            tri(base[i],base[j],top[j]);
            tri(base[i],top[j],top[i]);
        }
        // 绑带和袖口两端嵌入主体，无需封口。
        if (!caps) { return; }
        paint(color,axis);
        for (int i=2;i<n;++i) { tri(top[0],top[i-1],top[i]); }
        paint(color,axis*-1.f);
        for (int i=2;i<n;++i) { tri(base[0],base[i],base[i-1]); }
    };

    Vector3 slope=farAway?Vector3{}:p.slope;
    if (!farAway && p.grounded)
    {
        Vector3 center={p.feet.x,p.ground+.018f,p.feet.z},last{};
        for (int i=0;i<=8;++i)
        {
            Vector3 edge=front*(.38f*cosf(i*PI/4))+right*(.30f*sinf(i*PI/4));
            edge.y=Vector3DotProduct(edge,slope);
            if (i)
            {
                rlColor4ub(13,19,28,static_cast<unsigned char>(130*p.alpha*(1-fog)));
                vertex(center);
                rlColor4ub(13,19,28,0);
                vertex(center+last); vertex(center+edge); ++count;
            }
            last=edge;
        }
    }
    float swing=sinf(p.step)*p.walk;
    float bob=(.025f+.028f*p.sprint)*cosf(2*p.step)*p.walk;
    float lean=.048f+.09f*p.sprint+.035f*p.walk+.14f*p.slide;
    Vector3 hip={.025f*swing,.868f+bob-.047f*p.sprint-.19f*p.slide,0};
    Vector3 chest=hip+Vector3{-.034f*swing,.50f+.009f*p.breath,lean};
    const float t=p.gestureTime;
    float gesture=p.gesture==HandSign::None?0:Smooth(0,.32f,t)*(1-Smooth(2.47f,2.98f,t));
    gesture*=1-p.whistle; // 吹哨时右手自然收向嘴边，图标仍按原计时淡出。
    float thanks=p.gesture==HandSign::Thanks?gesture*(.5f-.5f*cosf(5*t)):0;
    chest.z+=.055f*thanks;
    if (p.gesture==HandSign::Cheer) { chest.y+=.03f*gesture*sinf(7*t); }
    Vector3 across={1,0,-.11f*swing};
    Vector3 head=chest+Vector3{0,.246f,.032f};
    // 倒地时重心偏向左掌。先把上身压向屈起的腿，再抬髋伸膝，背包跟随躯干。
    float down=p.down,brace=p.brace,kneel=p.kneel;
    if (down>0 || kneel>0)
    {
        float fold=4*down*(1-down);
        Vector3 spine=chest-hip;
        hip=Vector3Lerp(hip,{-.055f,.176f,-.083f},down);
        hip.z+=.105f*brace-.09f*fold;
        hip=Vector3Lerp(hip,{.027f,.447f,-.074f},kneel);
        chest=hip+Vector3Lerp(spine,
            {-.274f+.184f*brace,.348f-.045f*brace,.194f+.178f*brace},down);
        chest.z+=.16f*fold;
        chest=Vector3Lerp(chest,hip+Vector3{0,.367f+.075f*p.pull,.344f-.11f*p.pull},kneel);
        across={1,.29f*down*(1-.55f*brace),-.07f*kneel};
        head=chest+Vector3{-.076f*down,.246f-.047f*down-.019f*kneel,.032f+.076f*down+.081f*kneel};
    }
    float headPitch=p.pitch*.55f-.29f*thanks;
    Vector3 nod={0,cosf(headPitch),-sinf(headPitch)};
    Vector3 gaze={0,-nod.z,nod.y};
    // 单反由胸前抬到眼前。手腕、机身和镜头共用一个支点，跟随视线俯仰。
    float cameraLift=Smooth(0,1,p.camera);
    Vector3 lens={0,sinf(p.pitch*cameraLift),cosf(p.pitch*cameraLift)};
    Vector3 cameraUp={0,lens.z,-lens.y};
    Vector3 body=Vector3Lerp(chest+Vector3{.11f,-.31f,.232f},head+gaze*.255f-nod*.014f,cameraLift);
    body.y-=.012f*p.flash;
    Vector3 travel={Vector3DotProduct(p.direction,right),0,Vector3DotProduct(p.direction,front)};
    for (int sign:{-1,1})
    {
        float s=float(sign);
        Vector3 thigh=hip+Vector3{s*.099f,0,0};
        // 前摆时抬脚，支撑脚沿坡面后移。侧移和倒走都使用实际水平运动方向。
        float reach=swing*s*(.235f+.09f*p.sprint);
        float lift=fmaxf(0,cosf(p.step)*s)*p.walk*(.14f+.09f*p.sprint);
        Vector3 foot={s*.128f+travel.x*reach*.38f,.105f+lift,travel.z*reach+.22f*p.slide};
        if (down>0)
        {
            // 一腿伸出、一腿收拢，起身时先把脚收回到膝下。
            float reachOut=sign<0?.65f:.285f;
            foot=Vector3Lerp(foot,{s*.195f,.105f,reachOut*(1-.62f*brace)},down);
        }
        if (kneel>0) { foot=Vector3Lerp(foot,{s*.18f,.105f,sign<0?.31f:-.44f},kneel); }
        Vector3 offset=right*foot.x+front*foot.z;
        foot.y+=Clamp(Vector3DotProduct(slope,offset),-.21f,.21f);
        if (farAway) { part(foot,thigh,.066f,.085f,1.24f,trouser); }
        else
        {
            // 两段等长腿的膝盖取朝前的解，屈膝量随脚下高度、步幅而变。
            Vector3 leg=thigh-foot;
            float bend=sqrtf(fmaxf(.002f,.395f*.395f-.25f*Vector3LengthSqr(leg)));
            Vector3 knee=(foot+thigh)*.5f+Vector3Normalize({0,-leg.z,leg.y})*bend;
            if (kneel>0 && sign>0) { knee=Vector3Lerp(knee,{.19f,.096f,-.017f},kneel); }
            // 轮廓由裤管收放和鞋帮高度决定。裤袋、护膝与鞋底只在近处画。
            float width=pants==4?.094f:pants==2?.053f:.071f;
            part(knee-up*.03f,thigh+up*.04f,pants==4?.091f:.077f,.088f,1.18f,trouser);
            part(foot,knee+up*.025f,width,width, pants==2?1.55f:1.08f,trouser);
            constexpr float cuff[]={.018f,.076f,.148f,.201f,.042f};
            constexpr float toe[]={.154f,.14f,.157f,.165f,.145f};
            if (scene) { part(foot+Vector3{0,-.096f,.05f},foot+up*.02f,boot==3?.101f:.085f,toe[boot],.83f,shoe); }
            else
            {
                // 预览中把鞋面和鞋帮分开，鞋跟平贴外底，侧面不再露出斜切的底角。
                float halfWidth=boot==3?.101f:.085f;
                Vector3 mid=foot+Vector3{0,0,.05f};
                part(mid-up*.081f,mid-up*.005f,halfWidth,toe[boot],.88f,shoe);
                part(foot-up*.041f,foot+up*.035f,halfWidth,.103f,.88f,shoe);
                for (int i=0;i<3;++i)
                {
                    Vector3 lace=foot+Vector3{0,-.007f+.016f*i,.098f-.002f*i};
                    part(lace-across*.044f,lace+across*.044f,.0035f,.005f,1,ColorLerp(shoe,snow,.6f));
                }
            }
            if (boot!=0) { part(foot,foot+up*cuff[boot],boot==3?.097f:.081f,.092f,1,shoe); }
            if (close)
            {
                Color seam=ColorBrightness(trouser,-.30f);
                if (pants==1)
                {
                    Vector3 pocket=Vector3Lerp(thigh,knee,.52f)+Vector3{s*.087f,0,0};
                    part(pocket-up*.068f,pocket+up*.068f,.035f,.075f,1,seam);
                }
                if (pants==2) { part(foot+up*.12f,foot+up*.18f,.077f,.078f,1,seam,false,false); }
                if (pants==3) { part(knee+Vector3{0,-.083f,.062f},knee+Vector3{0,.08f,.08f},.079f,.049f,1,rubber); }
                Vector3 sole=foot+Vector3{0,-.10f,.052f};
                part(sole,sole+up*.026f,boot==3?.104f:.089f,toe[boot]+.005f,1,boot==0?snow:rubber,false,false);
                if (boot==3) { part(foot+up*.162f,foot+up*.207f,.104f,.101f,1,snow,false,false); }
                if (boot==4) { part(foot+Vector3{0,-.059f,.157f},foot+Vector3{0,.012f,.12f},.063f,.03f,1,rubber); }
            }
        }

        Vector3 shoulder=chest+across*(s*.222f)-up*.023f;
        // 走跑只改变摆臂角和屈肘角，保持前臂长度。
        float arm=-s*swing*(.58f+.27f*p.sprint)-.08f-.18f*p.sprint;
        float forearm=arm+.47f+.70f*p.sprint;
        Vector3 elbow=shoulder+Vector3{s*(.060f+.18f*p.slide),-.29f*cosf(arm),.29f*sinf(arm)};
        Vector3 hand=elbow+Vector3{s*.011f,-.255f*cosf(forearm),.255f*sinf(forearm)};
        if (down>0)
        {
            // 左手掌贴住脚下这一层坡面，右手先扶膝再向同伴伸出。
            Vector3 palm={-.57f+.135f*brace,.075f,.205f};
            palm.y+=Clamp(Vector3DotProduct(slope,right*palm.x+front*palm.z),-.14f,.19f);
            Vector3 grip=sign<0?palm:hip+Vector3{.257f,.158f+.19f*brace,.438f};
            float plant=sign<0?Smooth(.38f,.95f,down):down;
            hand=Vector3Lerp(hand,grip,plant);
            elbow=Vector3Lerp(elbow,(shoulder+hand)*.5f+Vector3{s*.129f,-.044f,-.09f},plant);
        }
        if (kneel>0)
        {
            // 半跪探身，双手前伸，最后向胸口收臂拉起同伴。
            Vector3 grip=shoulder+Vector3{-s*.075f,-.36f+.237f*p.pull,.403f-.12f*p.pull};
            hand=Vector3Lerp(hand,grip,kneel);
            elbow=Vector3Lerp(elbow,(shoulder+hand)*.5f+Vector3{s*.101f,-.116f,-.066f},kneel);
        }
        bool posing=GestureArm(p.gesture,t,gesture,s,shoulder,elbow,hand);
        if (sign>0 && p.whistle>0)
        {
            // 右手拢到嘴边，屈肘向外，左臂仍可摆动。举起相机时让位给握机动作。
            float lift=p.whistle*(1-Smooth(0,.3f,p.camera));
            Vector3 mouth=head+gaze*.185f-nod*.061f+across*.043f;
            elbow=Vector3Lerp(elbow,shoulder+Vector3{.01f,.01f+.11f*gaze.y,.275f},lift);
            hand=Vector3Lerp(hand,mouth,lift);
            // 先向外抬手再收近面部，避免手套直线穿过胸前。
            hand.z+=.18f*4*lift*(1-lift);
        }
        if (p.camera>.01f)
        {
            // 右手握快门，左手托镜头，收机沿相同路径回到摆臂。
            Vector3 grip=body+Vector3{s*.123f,0,0}-cameraUp*.026f;
            if (sign<0) { grip+=lens*.11f-cameraUp*.055f; }
            float hold=Smooth(0,.46f,p.camera);
            hand=Vector3Lerp(hand,grip,hold);
            Vector3 joint=(shoulder+grip)*.5f+Vector3{s*.10f,-.185f,.032f};
            elbow=Vector3Lerp(elbow,joint,hold);
        }
        if (farAway) { part(hand,shoulder,.06f,.07f,1.4f,shell); }
        else
        {
            part(elbow-up*.035f,shoulder+up*.052f,.072f,.082f,1.28f,shell);
            part(hand,elbow+up*.028f,.061f,.065f,1.26f,orange);
            if (!posing) { part(hand-up*.09f,hand+up*.03f,.055f,.072f,1.1f,rubber); }
            else
            {
                // 近处再补手套的拇指、食指，大远景只看双臂剪影。
                Vector3 direction=Vector3Normalize(hand-elbow);
                if (p.gesture==HandSign::Wait || p.gesture==HandSign::Thanks) { direction=up; }
                if (p.gesture==HandSign::Photo) { direction={-s,0,0}; }
                if (p.gesture==HandSign::Follow && sign>0) { direction={0,0,1}; }
                Vector3 palm=hand+Vector3Lerp(up*-.09f,direction*.107f,gesture);
                part(hand-direction*.016f,palm,.054f,.044f,1.05f,rubber);
                if (close && gesture>.12f)
                {
                    Vector3 thumb={-.059f*s,.018f,.008f};
                    if (p.gesture==HandSign::Thanks) { thumb={-.018f,.085f,0}; }
                    if (p.gesture==HandSign::Photo) { thumb={0,-s*.112f,0}; }
                    Vector3 base=hand+(palm-hand)*.60f-across*(s*.032f);
                    part(base,base+thumb*gesture,.026f,.025f,.89f,rubber);
                    if ((p.gesture==HandSign::Follow && sign>0) || p.gesture==HandSign::Photo)
                    {
                        part(palm,palm+direction*(.072f*gesture),.022f,.024f,.9f,rubber);
                    }
                }
            }
        }
    }

    // 长款下摆、拼色肩片、连帽和绗缝外层共用身体骨架。
    float hem=coat==4?.183f:.046f;
    part(hip-up*hem,chest+up*.07f,coat==4?.23f:.195f,.14f,coat==4?1.02f:1.17f,shell,true);
    if (!farAway && coat==2)
    {
        part(chest+Vector3{0,-.012f,-.086f},chest+Vector3{0,.168f,-.13f},.207f,.16f,.84f,orange,true);
    }
    if (close)
    {
        if (coat==1) { part(chest-up*.063f,chest+up*.071f,.236f,.174f,1,orange,true); }
        if (coat==3)
        {
            for (int i=0;i<4;++i)
            {
                Vector3 bottom=Vector3Lerp(hip,chest,i*.26f);
                part(bottom,bottom+up*.118f,.215f+.006f*i,.171f,1.02f,i%2?shell:orange,true,false);
            }
        }
        if (coat==4) { part(hip-up*.184f,hip-up*.146f,.235f,.149f,1,orange,true,false); }
        part(chest+up*.047f,chest+up*.135f,.155f,.156f,.92f,orange,true);
        part(hip+up*.016f,hip+up*.092f,.213f,.158f,1,strap,true,false);
        part(hip+Vector3{0,-hem,.146f},chest+Vector3{0,.07f,.177f},.009f,.009f,1,strap,false,false);
        if (!scene)
        {
            // 拉链头和腰扣在细节视图可见，实机沿用原来的简化织带。
            Vector3 pull=chest+Vector3{0,-.064f,.175f};
            part(pull-up*.026f,pull+up*.018f,.013f,.008f,1,snow);
            Vector3 buckle=hip+Vector3{0,.054f,.163f};
            part(buckle-up*.027f,buckle+up*.027f,.043f,.012f,1,navy);
            buckle.z+=.012f;
            part(buckle-up*.014f,buckle+up*.014f,.027f,.005f,1,ColorLerp(navy,snow,.58f));
        }
    }

    /* 原先所有人戴整面护目镜，遮住了自定义五官。
    part(head-nod*.136f,head+nod*.135f,.142f,.156f,.87f,orange,true);
    part(head+gaze*.123f-nod*.075f,head+gaze*.125f+nod*.065f,.117f,.049f,1,rubber);
    part(head+gaze*.172f-nod*.012f,head+gaze*.172f+nod*.051f,.104f,.017f,1,glass);
    */
    constexpr Color skinTone[]={{228,169,123,255},{193,129,91,255},{242,190,149,255},{144,89,65,255},{214,151,106,255}};
    constexpr float jaw[]={.114f,.104f,.096f,.111f,.127f};
    constexpr float crown[]={.151f,.164f,.143f,.192f,.128f};
    const Color skin=skinTone[faceStyle];
    auto at=[&](float x,float y,float z){ return head+Vector3{x,0,0}+nod*y+gaze*z; };
    part(at(0,-.139f,0),at(0,.109f,0),jaw[faceStyle],.126f,.134f/jaw[faceStyle],skin,true);
    part(at(0,.069f,-.012f),at(0,crown[faceStyle],-.022f),faceStyle==3?.164f:.146f,.163f,.84f,hair,close);
    if (!farAway)
    {
        part(at(0,-.051f,-.082f),at(0,.091f,-.073f),.139f,.085f,1,hair);
        if (faceStyle==1) { part(at(-.061f,.041f,.118f),at(.018f,.158f,.085f),.071f,.054f,1,hair); }
        if (faceStyle==2) { part(at(0,.109f,-.123f),at(0,.213f,-.175f),.086f,.085f,.81f,hair,true); }
        if (faceStyle==3)
        {
            for (float s:{-1.f,1.f}) { part(at(s*.115f,-.012f,-.039f),at(s*.114f,.143f,0),.055f,.126f,1,hair,true); }
        }
        if (faceStyle==4) { part(at(0,-.163f,.048f),at(0,-.048f,.062f),.082f,.096f,1.48f,hair,true); }
    }
    if (close)
    {
        // 眼距、眉形、鼻型和嘴宽属于整套头部预设。眉须和发色联动，肤色保持自然。
        constexpr float eyeGap[]={.052f,.048f,.057f,.061f,.05f};
        constexpr float arch[]={.006f,.013f,.002f,.01f,-.006f};
        float z=.126f*(1+(.134f/jaw[faceStyle]-1)*.58f);
        Color brow=ColorBrightness(hair,-.24f);
        for (float s:{-1.f,1.f})
        {
            float x=s*eyeGap[faceStyle];
            part(at(x,-.012f,z),at(x,.012f,z),.012f,.012f,1,rubber);
            if (!scene) { part(at(x+.003f,.002f,z+.012f),at(x+.003f,.008f,z+.012f),.003f,.002f,1,snow); }
            part(at(x-s*.023f,.028f,z+.003f),at(x+s*.023f,.028f+arch[faceStyle],z+.003f),.006f,.013f,1,brow);
            part(at(s*.12f,-.052f,0),at(s*.12f,.007f,0),.022f,.025f,.96f,skin);
        }
        part(at(0,-.052f,z+.007f),at(0,.008f,z),.014f+.002f*faceStyle,.021f,.59f,ColorBrightness(skin,-.11f));
        float mouth=faceStyle==4?.16f:z-.005f;
        part(at(0,-.085f,mouth),at(0,-.074f,mouth),.028f+.003f*faceStyle,.01f,1,ColorBrightness(skin,-.52f));
    }

    if (p.lamp>.01f)
    {
        Vector3 bulb=head+gaze*.178f+nod*.096f;
        if (close) { part(bulb-gaze*.032f,bulb+gaze*.035f,.069f,.038f,1,rubber); }
        emission=1.12f*p.lamp;
        part(bulb+gaze*.033f,bulb+gaze*.053f,.047f,.026f,1,{255,239,184,255});
        emission=0;
    }
    if (p.camera>.025f)
    {
        float size=Smooth(0,.23f,p.camera);
        part(body-lens*(.055f*size),body+lens*(.055f*size),.129f*size,.079f*size,1,rubber);
        if (!farAway)
        {
            Vector3 rim=body+lens*(.043f+(.128f+.063f*p.zoom)*size);
            part(body+lens*.043f,rim,.072f*size,.07f*size,.83f,navy,close);
            if (close)
            {
                Vector3 finder=body+cameraUp*(.087f*size);
                part(finder-lens*.043f,finder+lens*.033f,.048f*size,.022f*size,.8f,rubber);
                // 快门时镜片短暂泛亮，不对其他玩家的整屏做闪白。
                emission=p.flash*1.8f;
                part(rim,rim+lens*.007f,.045f*size,.045f*size,1,glass,true);
                emission=0;
            }
        }
    }

    // 背包随上身前倾和左右摆动，不跟着抬头低头翻转。
    Vector3 base=hip+Vector3{0,.035f,-.209f},lid=chest+Vector3{0,.089f,-.223f};
    part(base,lid,.192f,.122f,.94f,pack,true);
    if (farAway) { return count; }
    part(lid-up*.036f,lid+up*.068f,.198f,.136f,.88f,flap);
    if (close)
    {
        // 横绑防潮垫、压带、胸前双肩带和反光条。
        Vector3 roll=lid+Vector3{0,.119f,0};
        part(roll-Vector3{.266f,0,0},roll+Vector3{.266f,0,0},.079f,.084f,1,navy,true);
        for (float s:{-1.f,1.f})
        {
            Vector3 band={s*.14f,0,0};
            part(roll+band-Vector3{.016f,0,0},roll+band+Vector3{.016f,0,0},.083f,.088f,1,strap,true,false);
            part(hip+Vector3{.095f*s,.09f,.148f},chest+Vector3{.155f*s,.072f,.139f},.021f,.023f,1.25f,strap,false,false);
            part(base+band+Vector3{0,.014f,-.123f},lid+band+Vector3{0,0,-.121f},.017f,.013f,1,strap,false,false);
        }
        part(lid+Vector3{0,-.178f,-.133f},lid+Vector3{0,-.149f,-.133f},.085f,.012f,1,snow);
    }
    return count;
}
