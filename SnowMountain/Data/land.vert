#version 330
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec2 vertexTexCoord;
out float across;
out float marsh;
flat out int plantMaterial;
uniform mat4 mvp;
// uniform int kind; // 同一批次内按顶点区分材质，避免切换绘制状态。
layout(location=4) in float sceneKind;
flat out int kind;
out float rockRoof;
uniform vec4 floraMotion; // 玩家 XZ、场景时间、风力
uniform vec2 floraTrail;  // 滞后的玩家位置，让拨开的草丛逐渐回弹
uniform vec3 eye;
out vec3 pos;
out vec3 norm;

// 两个根部顶点和一个叶尖构成一片叶，保留风吹和经过时的拨开效果。
void meadowBlade(){
    /* 原弯叶用三个三角形，密集草甸里腰部的细分开销较大。
    const int corners[9]=int[9](0,1,2,2,1,3,2,3,4);
    int corner=corners[gl_VertexID%9];
    float blade=float(gl_VertexID/9);
    float t=corner<2?0.:(corner<4?.52:1.);
    float edge=corner==4?0.:(corner%2==0?-1.:1.);
    */
    int corner=gl_VertexID%3;
    float blade=float(gl_VertexID/3);
    float t=corner==2?1.:0.;
    float edge=corner==2?0.:(corner==0?-1.:1.);
    vec2 root=vertexPosition.xz;
    float seed=fract(dot(root,vec2(4.137,7.713)));
    float angle=seed*6.283185+blade*2.39996;
    vec2 outward=vec2(cos(angle),sin(angle)),side=vec2(-outward.y,outward.x);
    float dist=length(vertexPosition-eye);
    float fade=1.-smoothstep(vertexTexCoord.y-6.,vertexTexCoord.y,dist);
    float h=vertexTexCoord.x*(.74+.32*fract(seed+blade*.37));
    float phase=dot(root,vec2(.61,.32))-floraMotion.z*2.14;
    float gust=.5+.5*sin(phase+.84*sin(root.y*.74+root.x*.18));
    float wind=clamp(floraMotion.w,0.,1.);
    vec2 bend=outward*(.28+.045*blade)+vec2(.90,.37)*(.18+gust*(.27+.38*wind));
    float contact=0.;
    if(dist<4.){
        vec2 delta=root-floraMotion.xy,tail=root-floraTrail;
        contact=1.-smoothstep(.16,1.46,min(length(delta),length(tail)));
        vec2 push=mix(delta,tail,.56);
        bend+=push*inversesqrt(.025+dot(push,push))*contact*1.16;
    }
    float width=(.014+.012*seed)*(1.+.88*smoothstep(6.,36.,dist));
    // vec2 foot=outward*(.025+.014*blade)+side*edge*width*(1.-.67*t);
    // 补回取消腰部后减少的叶片投影面积，草束数量和可视距离不变。
    vec2 foot=outward*(.025+.014*blade)+side*edge*width*1.17;
    pos.xz+=foot+bend*(h*t*t*fade);
    pos.y+=dot(foot,vertexNormal.xz)+h*t*fade*(1.-.61*contact);
    norm=normalize(vec3(-vertexNormal.x*.53,.84,-vertexNormal.z*.53)+vec3(outward.x,0.,outward.y)*.39);
    across=t;
    marsh=fract(seed+blade*.37)*.65+.35*gust;
}

void main(){
    kind=int(sceneKind);
    // 主山体洞内顶点与露天地表共用原材质，遮蔽在洞口连续插值。
    rockRoof=kind==14?1.:0.;
    if(kind==14){kind=0;}
    pos=vertexPosition;
    norm=vertexNormal;
    across=vertexTexCoord.x;
    marsh=vertexTexCoord.y;
    plantMaterial=0;
    if(kind==9){meadowBlade();}
    if(kind==11 || kind==12){
        // UV 的高位是叶尖权重。枝基不动，采样坐标不随风摆变化。
        float tip=floor(across)*.5;
        across-=2.*tip;
        if(floraMotion.z>0. || floraMotion.w>0.){
            float t=floraMotion.z;
            float gust=sin(dot(pos.xz,vec2(.47,.25))-t*1.87)+.38*sin(pos.y*1.61+t*3.4);
            pos.xz+=vec2(.81,.4)*gust*tip*(.043+.10*clamp(floraMotion.w,0.,1.));
            if(kind==12){
                float range=distance(eye,pos);
                vec2 delta=pos.xz-mix(floraMotion.xy,floraTrail,.48);
                float push=(1.-smoothstep(.28,1.58,length(delta)))*(1.-smoothstep(2.6,4.,range));
                pos.xz+=delta*inversesqrt(dot(delta,delta)+.05)*.52*tip*push;
                pos.y-=.27*tip*push+smoothstep(39.,47.,range)*1.9;
            }
        }
    }
    if(kind==6){
        plantMaterial=int(vertexTexCoord.y+.5);
        // 静态阴影阶段不传场景时间，植物保持原位。
        if(floraMotion.z>0. || floraMotion.w>0.){
            float height=vertexTexCoord.x;
            float dist=length(pos-eye);
            float wind=clamp(floraMotion.w,0.,1.);
            // 风速只影响振幅，天气过渡时不让累计时间放大摆动频率。
            float wave=dot(pos.xz,vec2(.64,.33))-floraMotion.z*2.14;
            vec2 sway=vec2(sin(wave),.45*sin(wave*1.7))*(.065+.16*wind);
            vec2 delta=pos.xz-floraMotion.xy;
            vec2 tail=pos.xz-floraTrail;
            vec2 stepAhead=floraMotion.xy-floraTrail;
            stepAhead*=inversesqrt(1.+dot(stepAhead,stepAhead));
            // 快走时迎面的叶子提前轻轻抬开，走过后才松开脚边的草。
            float contact=1.-smoothstep(.32,1.78,min(length(delta),length(tail)));
            contact=max(contact,.58*(1.-smoothstep(.4,2.08,length(delta-stepAhead))));
            contact*=1.-smoothstep(.65,1.7,abs(pos.y-height-eye.y+1.64));
            vec2 bend=mix(delta,tail,.58);
            bend*=inversesqrt(.055+dot(bend,bend));
            pos.xz+=height*(sway+contact*.67*bend);
            pos.y-=height*(.32*contact+smoothstep(52.,70.,dist));
        }
    }
    gl_Position=mvp*vec4(pos,1.);
}
