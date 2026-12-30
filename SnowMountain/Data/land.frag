#version 330
in vec3 pos;
in vec3 norm;
in float across;
in float marsh;
flat in int plantMaterial;
uniform sampler2D meadowTex;
uniform sampler2D floorTex,floorN,barkTex,barkN,leafTex,leafN,waterEnv,edgeTex,edgeN;
uniform vec3 biome; // 山体高差、雪线比例、山峰编号
out vec4 color;
uniform sampler2D snowTex,snowN,stoneTex,stoneN,depthTex;
uniform vec3 eye,sun;
uniform vec3 lampDirection;
uniform int partyCount;
uniform int fireCount;
uniform vec4 fireLights[6]; // xyz 为火焰中心，w 为随燃料和添柴变化的亮度
uniform vec4 partyLights[6]; // 五盏队友灯，三脚架快门额外容纳摄影者的灯光
uniform vec3 partyDirs[6];
uniform vec4 weather; // 时间、阴云、雾、风雪
uniform mat4 lightVP,ridgeVP;
uniform vec3 forestGrid; // 透光图每行层数、最低高度、层间距倒数
uniform sampler2D ridgeTex;
// uniform int kind; // 每个三角形使用所属物体的材质。
flat in int kind;
in float rockRoof;
uniform int shadowQuality;
uniform float eyeBoost;
uniform vec4 groundArrow; // 中心 XZ、指向山路的单位向量
uniform float guideHeight;
uniform vec4 guideTint;
uniform float mountainHaze;
uniform float daylightFactor;
uniform float grove;
float hash(vec2 p){
    vec3 q=fract(p.xyx*vec3(.1031,.11369,.13787));
    q+=dot(q,q.yzx+19.19);
    return fract((q.x+q.y)*q.z);
}
float noise(vec2 p){
    vec2 i=floor(p),u=fract(p);
    u=u*u*(3.-2.*u);
    return mix(mix(hash(i),hash(i+vec2(1,0)),u.x),
               mix(hash(i+vec2(0,1)),hash(i+1.),u.x),u.y);
}
/* 旧阴影只有近景覆盖，改用两级投影和连续权重。
float shadow(vec3 p){
    vec3 q=(lightVP*vec4(p,1.)).xyz*.5+.5;
    float border=max(abs(q.x-.5),abs(q.y-.5));
    if(border>.499 || q.z<0. || q.z>1.){return 1.;}
    float sum=0.;
    for(int i=-1;i<=1;i++){
        for(int j=-1;j<=1;j++){
            vec2 rg=texture(depthTex,q.xy+vec2(i,j)/3072.).rg;
            sum+=step(q.z-.000018,rg.x+rg.y/255.);
        }
    }
    return mix(sum/9.,1.,smoothstep(.43,.49,border));
}
*/
vec3 triplanar(sampler2D tex,vec3 p,vec3 w){
    return texture(tex,p.zy).rgb*w.x+texture(tex,p.xz).rgb*w.y+texture(tex,p.xy).rgb*w.z;
}
// 同水面一样，超过像素分辨率的细节逐步滤掉。
float resolved(vec3 p){
    return 1.-smoothstep(.23,.82,length(fwidth(p)));
}
float filteredField(vec3 p){
    return (noise(p.xz+p.y*vec2(.41,-.73))-.5)*resolved(p);
}
float visibility(sampler2D depths,mat4 vp,vec3 p,float bias){
    if(shadowQuality==0){return 1.;}
    vec3 q=(vp*vec4(p,1.)).xyz*.5+.5;
    float edge=max(abs(q.x-.5),abs(q.y-.5));
    if(edge>.496 || q.z<=0. || q.z>=1.){return 1.;}
    vec2 size=vec2(textureSize(depths,0));
    vec2 cell=q.xy*size-.5;
    if(shadowQuality==1){
        vec2 rg=texelFetch(depths,ivec2(q.xy*size),0).rg;
        return mix(step(q.z-bias,rg.x+rg.y/255.),1.,smoothstep(.42,.495,edge));
    }
    float sum=0.,weight=0.;
    for(int i=-1;i<=1;i++){
        for(int j=-1;j<=1;j++){
            vec2 tap=round(cell)+vec2(i,j);
            vec2 w=max(vec2(0.),1.5-abs(tap-cell));
            vec2 rg=texelFetch(depths,ivec2(tap),0).rg;
            sum+=w.x*w.y*step(q.z-bias,rg.x+rg.y/255.);
            weight+=w.x*w.y;
        }
    }
    return mix(sum/weight,1.,smoothstep(.42,.495,edge));
}
// 地表和草叶在同一世界坐标取色。风掠过的高光与草叶摆动同步。
vec3 meadowTone(vec2 p,float light){
    // vec3 shade=vec3(.027,.192,.125),bright=vec3(.38,.59,.068);
    vec3 shade=vec3(.067,.093,.036),bright=vec3(.24,.318,.073);
    int id=int(biome.z);
    if(id==1){shade=vec3(.062,.229,.102); bright=vec3(.54,.67,.085);}
    if(id==2){shade=vec3(.035,.143,.117); bright=vec3(.235,.375,.112);}
    if(id==3){shade=vec3(.124,.164,.049); bright=vec3(.557,.337,.059);}
    if(id==4){shade=vec3(.035,.139,.108); bright=vec3(.258,.377,.176);}
    float broad=noise(p*.092+biome.z*4.);
    float pattern=.65*broad+.35*noise(p*.31);
    if(id==1){
        // 冷杉下深绿，开阔处混入枯黄的草斑，和湖畔地表的干湿变化衔接。
        float straw=smoothstep(.57,.83,broad)*smoothstep(.16,.78,light);
        bright=mix(vec3(.37,.51,.13),vec3(.65,.49,.21),straw);
    }
    float sunPatch=smoothstep(.26,.72,pattern+.185*(light-.64));
    float gust=sin(dot(p,vec2(.61,.32))-weather.x*2.14+.84*sin(p.y*.74+p.x*.18));
    return mix(shade,bright,sunPatch)*(.93+.07*gust);
}
// 每个投影面的切线方向不同，先转到世界空间再混合。
vec3 stoneDetail(vec3 p,vec3 w,vec3 n){
    vec2 x=texture(stoneN,p.zy).rg*2.-1.;
    vec2 y=texture(stoneN,p.xz).rg*2.-1.;
    vec2 z=texture(stoneN,p.xy).rg*2.-1.;
    vec3 b=vec3(0.,x.y,x.x)*w.x+vec3(y.x,0.,y.y)*w.y+vec3(z.x,z.y,0.)*w.z;
    return b-n*dot(b,n);
}
// 枝条、树皮、阔叶各自坐标不同，用局部 UV 导数还原法线方向。
vec3 detailNormal(vec3 geom,vec2 uv,vec2 normalXY){
    vec3 x=dFdx(pos),y=dFdy(pos);
    vec2 a=dFdx(uv),b=dFdy(uv);
    vec3 tx=cross(y,geom),ty=cross(geom,x);
    vec3 tangent=tx*a.x+ty*b.x,bitangent=tx*a.y+ty*b.y;
    float scale=inversesqrt(max(1.e-16,max(dot(tangent,tangent),dot(bitangent,bitangent))));
    return normalize(geom+(normalXY.x*tangent-normalXY.y*bitangent)*scale);
}
/* 旧版五个采样点跟着镜头平移，单个树影就能让光束跳变 20%。
float forestLight(vec3 dir,float dist){
    float align=max(0.,dot(dir,sun));
    if(shadowQuality<2 || align<.32 || eye.y>58. || dist<3.){return 0.;}
    vec3 start=(lightVP*vec4(eye,1.)).xyz*.5+.5;
    vec3 segment=(lightVP*vec4(dir*min(dist,23.),0.)).xyz*.5;
    float light=0.;
    for(int i=0;i<5;i++){
        vec3 q=start+segment*((float(i)+.5)/5.);
        if(max(abs(q.x-.5),abs(q.y-.5))<.498){
            vec2 rg=textureLod(depthTex,q.xy,0.).rg;
            light+=step(q.z-.000055,rg.x+rg.y/255.);
        }
    }
    return light*.2*smoothstep(.32,.91,align)*smoothstep(3.,24.,dist)*(1.-smoothstep(34.,58.,eye.y));
}
*/
// 在光源投影中查找林冠空隙。BA 分别是本层和高一层的透光率。
float forestTransmission(vec2 uv,float height){
    float edge=max(abs(uv.x-.5),abs(uv.y-.5));
    if(edge>=.498){return 0.;}
    float side=forestGrid.x;
    float level=clamp((height-forestGrid.y)*forestGrid.z,0.,side*side);
    float layer=min(floor(level),side*side-1.);
    vec2 tile=vec2(mod(layer,side),floor(layer/side));
    vec2 light=textureLod(depthTex,(tile+uv)/side,0.).ba;
    return mix(light.x,light.y,level-layer)*(1.-smoothstep(.475,.498,edge));
}

float forestLight(vec3 dir,float dist){
    float align=dot(dir,sun);
    if(shadowQuality<2 || forestGrid.x<1. || align<=.32 || eye.y>=58. || dist<=3.){return 0.;}
    float strength=smoothstep(.32,.91,align)*smoothstep(3.,24.,dist)*(1.-smoothstep(34.,58.,eye.y));
    // 最大增亮不足四分之一档 8 位色阶的像素跳过光路采样。
    if(strength<.006){return 0.;}
    vec2 origin=(lightVP*vec4(eye,1.)).xy*.5+.5;
    vec2 delta=(lightVP*vec4(dir,0.)).xy*.5;
    float span=min(dist,23.);
    // 用世界中垂直于阳光的固定平面切分视线。首尾按实际长度计权，
    // 跨过平面时只增减一小段光路，不移动整串采样点。
    const float spacing=1.5;
    float stride=spacing/align;
    float nextPlane=(1.-fract(dot(eye,sun)/spacing))*stride;
    float begin=0.,light=0.;
    // 23 米内最多经过 16 个平面。近景在物体表面停止。
    for(int i=0;i<17;i++){
        float end=min(nextPlane,span);
        float mid=(begin+end)*.5;
        light+=(end-begin)*forestTransmission(origin+delta*mid,eye.y+dir.y*mid);
        if(end>=span){break;}
        begin=end;
        nextPlane+=stride;
    }
    return (light/span)*strength;
}
void main(){
    vec3 n=normalize(norm),v=eye-pos;
    float dist=length(v),time=weather.x,cloud=weather.y,mist=weather.z,wind=weather.w;
    v=normalize(v);
    vec3 w=pow(abs(n),vec3(5.));
    w/=w.x+w.y+w.z;
    /* 旧版随视距缩放世界坐标，移动时岩层会滑动。保留原漫反射和高光公式供对照。
    vec3 p=pos/(3.3+smoothstep(45.,600.,dist)*21.);
    vec3 rock=triplanar(stoneTex,p,w);
    float grain=dot(rock,vec3(.3,.55,.15));
    vec2 uv=pos.xz*.32;
    vec3 snow=texture(snowTex,uv).rgb;
    vec2 ripples=texture(snowN,uv).rg-.5;
    ripples+=.44*(texture(snowN,uv*3.7).rg-.5);
    float crust=noise(pos.xz*.64)+.45*noise(pos.xz*3.)-.72;
    // 背风面和向上的岩面存雪，陡壁露出岩层。
    float threshold=kind==1?.75:.63;
    float cover=smoothstep(threshold-.09,threshold+.09,n.y+n.x*.08+crust*.22+(grain-.4)*.32);
    vec3 bump=triplanar(stoneN,p,w)-.5;
    vec3 rockNormal=normalize(n+.64*vec3(bump.x,bump.y,bump.x-bump.y));
    n=normalize(mix(rockNormal,n+vec3(ripples.x,0,ripples.y)*.68,cover));
    vec3 base=mix(vec3(.095,.099,.104)+rock*vec3(.58,.56,.54),
                  (.64+.38*snow)*vec3(.93,.97,1.)*(1.+crust*.045),cover);
    if(kind==2){base=vec3(.25,.15,.095)*(.75+grain);}
    if(kind==3){base=vec3(.97,.26,.038);}
    if(kind==4){base=vec3(1.,.59,.19);}
    float light=max(0.,dot(n,sun));
    float lit=shadow(pos+normalize(norm)*.059);
    float cloudShade=noise(pos.xz*.018+time*vec2(-.023,.008));
    float direct=lit*light*(1.-.91*cloud)*(.75+.25*cloudShade);
    vec3 ambient=mix(vec3(.44,.55,.72),vec3(.65,.715,.78),cloud)*(.71+.29*max(n.y,0.));
    vec3 c=base*(ambient+direct*vec3(.73,.61,.45));
    c+=cover*direct*.21*pow(max(0.,dot(n,normalize(sun+v))),38.);
    if(kind==4){c=base;}
    */
    vec3 base,c;
    if(kind==13){
        // 圆形竹竿。竖向纤维、蜡质反光和节环使用同一根竹竿的连续坐标。
        vec2 st=vec2(across,marsh);
        float joint=abs(fract(st.y+.5)-.5);
        float aa=clamp(fwidth(st.y),.003,.12);
        float rim=(1.-smoothstep(.012,.025+aa,joint))*(1.-smoothstep(.05,.19,aa));
        float fiber=texture(barkTex,st*vec2(.78,.085)).g-.45;
        float variation=noise(pos.xz*.71+st.y*.042);
        base=mix(vec3(.033,.061,.022),vec3(.146,.193,.062),variation);
        base*=clamp(.98+.81*fiber-.23*rim,.47,1.36)*mix(.51,1.,smoothstep(0.,4.,st.y));
        base+=vec3(.043,.045,.019)*rim*smoothstep(.001,.016,joint);
        float lit=visibility(depthTex,lightVP,pos+vec3(0.,.14,0.),.00011);
        float wrap=clamp(.29+.71*dot(n,sun),0.,1.);
        float sheen=pow(1.-clamp(dot(n,v),0.,1.),3.);
        float gloss=pow(max(dot(n,normalize(v+sun)),0.),27.);
        vec3 bamboo=base*(vec3(.37,.44,.34)+lit*wrap*(1.-.68*cloud)*vec3(.92,.86,.65));
        bamboo+=vec3(.58,.69,.59)*(.055*sheen+.092*lit*gloss)*(1.-rim*.68);
        c=pow(bamboo,vec3(1./2.2));
    }else if(kind==11 || kind==12){
        vec2 uv=vec2(across,marsh);
        vec4 leaves=texture(leafTex,uv);
        // 缩小后的针叶覆盖率低，随距离调低裁剪阈值，减少远处变秃和闪烁。
        float cutoff=mix(.43,.19,smoothstep(6.,62.,dist));
        if(n.y<0.){n=-n;}
        if(dist<34.){
            vec2 xy=texture(leafN,uv).rg*2.-1.;
            n=detailNormal(n,uv,xy*(1.-smoothstep(8.,34.,dist))*.67);
        }
        if(leaves.a<cutoff){discard;}
        vec3 leafColor=leaves.rgb;
        bool bloom=uv.x>.5 && uv.y>.75;
        // 秋林的阔叶和针叶各占图集的一块，保留冷杉的深绿色作为对比。
        bool maple=biome.z==3. && kind==11 && uv.y<.30;
        if(maple){
            float gold=smoothstep(.26,.72,noise(pos.xz*.083+pos.y*.018)+.17*(leafColor.g-.4));
            leafColor=mix(vec3(.81,.205,.061),vec3(1.,.75,.185),gold)*(.34+1.25*leaves.g);
        }
        if(biome.z==3. && kind==12 && !bloom){leafColor*=vec3(1.29,.85,.59);}
        if(biome.z==2. && kind==11){leafColor*=vec3(1.18,1.,.84);}
        if(biome.z==4. && kind==11){leafColor=mix(leafColor,vec3(.64,.74,.76),.25*smoothstep(8.,58.,pos.y));}
        if(kind==11 && uv.x>.7 && uv.y>.5){
            // 静止的枯叶比枝头竹叶略暖。
            leafColor=mix(vec3(.26,.16,.07),vec3(.74,.53,.27),leafColor.g);
        }else if(kind==11 && uv.x>.5 && uv.y>.5){
            // 竹叶迎光偏黄，背光处仍有深绿的叶脉层次。
            leafColor=mix(vec3(.119,.194,.069),vec3(.51,.61,.19),clamp(leafColor.g*1.39-.20,0.,1.));
        }
        if(bloom){
            // 同种花按簇分成浅黄、白色和暖橙色。
            float pale=smoothstep(.39,.65,noise(pos.xz*.33));
            leafColor=mix(leafColor,vec3(1.,.99,.92)*leafColor.r,pale);
        }
        base=pow(leafColor,vec3(2.2));
        if(!bloom){
            if(!maple){base*=biome.z<.5?vec3(.78,1.19,.84):vec3(.70,1.04,.93);}
            base*=.82+.39*noise(pos.xz*.4+pos.y*.12);
        }
        float light=visibility(depthTex,lightVP,pos+vec3(0.,.16,0.),.00010);
        float nl=dot(n,sun);
        float back=pow(max(0.,dot(-v,sun)),4.);
        float incident=(.19+.81*abs(nl))*light*(1.-.88*cloud)*daylightFactor;
        vec3 radiance=base*(vec3(.34,.43,.51)+vec3(1.04,.97,.75)*incident);
        radiance+=base*vec3(.85,1.08,.35)*back*incident;
        radiance+=.085*pow(max(0.,dot(n,normalize(sun+v))),18.)*incident;
        c=pow(max(radiance,vec3(0.))/(1.+.23*radiance),vec3(1./2.2));
    }else if(kind==10){
        vec2 uv=vec2(across,marsh);
        base=pow(texture(barkTex,uv).rgb,vec3(2.2))*.68;
        n=detailNormal(n,uv,(texture(barkN,uv).rg*2.-1.)*.81);
        float moss=biome.z<.5?smoothstep(.39,.72,noise(pos.xz*.79+pos.y*.28)):0.;
        base=mix(base,base*vec3(.37,.88,.26),moss);
        float lit=visibility(depthTex,lightVP,pos+norm*.17,.00010);
        float direct=lit*max(dot(n,sun),0.)*(1.-.87*cloud)*daylightFactor;
        c=pow(base*(vec3(.32,.39,.47)+vec3(1.09,.98,.8)*direct),vec3(1./2.2));
    }else if(kind==9){
        // 根部暗、叶尖透光。远处收敛明暗差，压低细叶随镜头移动时的闪点。
        float lit=visibility(depthTex,lightVP,pos+vec3(0.,.14,0.),.00009);
        float tip=mix(across,.55,smoothstep(16.,53.,dist)*.78);
        float sunlit=lit*max(dot(n,sun),0.)*(1.-.83*cloud);
        base=meadowTone(pos.xz,lit)*(.46+.84*tip)*(.77+.40*marsh);
        // if(biome.z<.5){base*=vec3(.50,.68,.67);}
        if(biome.z<.5){base*=vec3(.68,.65,.56);}
        else if(biome.z<1.5){base*=vec3(.82,.87,1.04);}
        else if(biome.z==2.){base*=vec3(1.32,.97,.68);}
        else if(biome.z==3.){base*=vec3(1.42,.82,.57);}
        else{base*=vec3(.79,.96,1.19);}
        vec3 ambient=mix(vec3(.282,.419,.568),vec3(.458,.54,.62),cloud);
        vec3 leaf=base*(ambient+vec3(1.,.91,.69)*sunlit);
        leaf+=vec3(.11,.154,.017)*sunlit*tip*tip*(.5+marsh);
        c=pow(leaf/(1.+.23*leaf),vec3(1./2.2));
    }else if(kind==8){
        // 溪水沿山势流向营地，湿地水流平缓。用岸线与视角混合浅滩、深水和天空倒影。
        float bank=smoothstep(.64,1.,abs(across));
        float current=(.09+abs(n.z)*2.1)*(1.-.87*marsh);
        // 分别采样缓流和急流再混合，避免速度差随时间拉出条纹。
        vec3 flow=vec3(pos.x*2.,pos.y*.1,pos.z*3.);
        float ripple=mix(filteredField(flow-vec3(0.,0.,time*.24)),
                         filteredField(flow-vec3(0.,0.,time*2.6)),smoothstep(.1,1.,current));
        ripple+=.46*filteredField(flow*2.1+vec3(time*.52,0.,-time*.26));
        float ring=length(pos.xz-eye.xz);
        float wake=sin(ring*15.-time*6.)*(1.-smoothstep(.25,1.8,ring));
        n=normalize(n+vec3(ripple*.18,0.,.06*ripple+.055*wake));
        vec3 shallow=mix(vec3(.26,.62,.59),vec3(.39,.48,.24),marsh);
        vec3 deep=mix(vec3(.045,.265,.34),vec3(.125,.235,.15),marsh);
        float shine=pow(1.-clamp(dot(n,v),0.,1.),3.);
        float shade=visibility(depthTex,lightVP,pos+vec3(0.,.13,0.),.00009);
        /* 旧版后三山的简化水面。现在共用带法线、环境反射和掠射高光的水体。
        if(biome.z>1.5){
            base=mix(deep,shallow,.13+.7*bank+.14*ripple);
            c=mix(base,vec3(.65,.79,.87),.13+.52*shine);
            c*=.69+.31*shade*(1.-.5*cloud);
            float foam=smoothstep(.21,.57,ripple+.16*bank);
            c+=vec3(.56,.67,.7)*foam*min(1.,current+bank*.27);
            c+=vec3(.85,.88,.8)*pow(max(0.,dot(reflect(-sun,n),v)),74.)*shade*(1.-cloud);
        }else */
        {
            bool rainforest=biome.z<.5;
            // 冰沿与水流分离，固定在岸边，避免浮冰纹理随波纹游动。
            float ice=0.;
            if(biome.z>=3.){
                float edge=abs(across)+.24*filteredField(pos*.7)+.075*filteredField(pos*3.);
                ice=smoothstep(.61,.77,edge+(biome.z==4.?.22:0.))*(1.-marsh)*(1.-smoothstep(.1,.42,abs(norm.z)));
                n=normalize(mix(n,vec3(0.,1.,0.),ice*.91));
            }
            // 微波法线扰动球面环境采样，不额外渲染一遍场景。
            vec2 uv=pos.xz*vec2(.29,.57);
            vec2 waves=texture(snowN,uv+time*vec2(.016,-.042)).rg
                      +texture(snowN,uv.yx*.73+time*vec2(.022,.019)).gr-1.;
            float chop=biome.z==3.?.086:biome.z==2.?.31:.208;
            n=normalize(n+vec3(waves.x,0.,waves.y)*chop*(1.-.95*ice));
            vec3 ray=reflect(-v,n);
            vec2 skyUV=vec2(.5+atan(ray.x,-ray.z)*.15915494,.5-asin(clamp(ray.y,-1.,1.))*.31830989);
            vec3 env=textureLod(waterEnv,skyUV,1.2+1.8*cloud).rgb;
            // 银脊山使用线性 HDR 转出的纹理，雨林使用已做色调映射的全景。
            if(!rainforest){env=pow(env,vec3(.53));}
            env=mix(env,vec3(.59,.69,.76),cloud*.52);
            vec3 bottom=rainforest?vec3(.046,.245,.192):vec3(.022,.336,.413);
            vec3 shoal=rainforest?vec3(.35,.47,.27):vec3(.27,.70,.67);
            if(biome.z==2.){
                bottom=vec3(.049,.259,.224); shoal=vec3(.48,.54,.31);
                env*=vec3(1.12,.94,.76);
            }
            if(biome.z==3.){
                bottom=vec3(.046,.173,.251); shoal=mix(vec3(.26,.49,.53),vec3(.39,.37,.14),marsh);
                float trees=1.-smoothstep(.01,.19,ray.y+.095*noise(ray.xz*18.));
                env=mix(env,vec3(.52,.258,.087)*(.62+.69*noise(ray.xz*39.)),trees*.76);
            }
            if(biome.z==4.){bottom=vec3(.105,.46,.53); shoal=vec3(.58,.77,.79);}
            base=mix(bottom,shoal,.16+.72*bank+.10*ripple);
            c=mix(base,env,.14+.66*shine)*(.76+.24*shade);
            c+=vec3(1.,.95,.84)*pow(max(0.,dot(ray,sun)),122.)*shade*(1.-cloud);
            if(biome.z==2.){
                float rapids=smoothstep(.05,.45,ripple+.36*abs(norm.z)+.08*bank);
                c=mix(c,vec3(.84,.89,.81)*(.71+.29*shade),rapids*min(1.,current));
            }
            if(biome.z>=3.){
                float seam=abs(noise((pos.xz+pos.y*vec2(.41,-.73))*.57)-.5);
                float vein=(1.-smoothstep(.005,.022+fwidth(seam),seam))*resolved(pos*.57);
                vec3 frost=vec3(.52,.73,.82)+.21*vein+.19*bank+.18*filteredField(pos*3.);
                c=mix(c,frost*(.62+.34*shade),ice*.91);
            }
            if(rainforest){
                float cascade=smoothstep(.28,.84,abs(norm.z));
                /* 旧版整面陡坡都泛白，从营地看像一块竖直的白板。
                float froth=1.-smoothstep(.24,2.9,abs(pos.z+22.45)+ripple*1.3);
                float streak=filteredField(vec3(pos.x*6.,pos.y*.81+time*4.2,pos.z*.71));
                float spray=clamp(cascade*(.70+streak*.77)+froth*(.41+ripple*.85),0.,1.);
                c=mix(c,vec3(.76,.88,.85)*(.78+.22*shade),spray);
                */
                // 岩槽决定主水束的位置，细流沿高度下落，边缘露出湿润的岩壁。
                float channel=noise(vec2(pos.x*1.73+across*.53,pos.y*.115));
                vec2 flowUV=vec2(pos.x*7.6,pos.y*.83+time*4.6);
                float streak=(noise(flowUV)-.5)*(1.-smoothstep(.35,1.,length(fwidth(flowUV))));
                float stream=(1.-smoothstep(.46,1.,abs(across)+.16*ripple))
                             *smoothstep(.19,.67,channel+.43*streak);
                vec3 wall=texture(edgeTex,pos.xy*.32).rgb*vec3(.47,.55,.50);
                vec3 falling=mix(vec3(.21,.36,.33),vec3(.82,.89,.87),clamp(.32+.47*stream+streak,0.,1.));
                c=mix(c,mix(wall,falling,stream)*(.69+.31*shade),cascade);
                float splash=1.-smoothstep(.05,2.8,abs(pos.z+22.45)+abs(across)*1.86+ripple*1.42);
                c=mix(c,vec3(.73,.83,.79),splash*clamp(.46+1.18*ripple,0.,1.));
            }
        }
    }else if(kind==5 || kind==6){
        int id=int(biome.z);
        const vec3 canopy[5]=vec3[5](vec3(.031,.153,.071),vec3(.105,.209,.066),
            vec3(.041,.124,.118),vec3(.46,.117,.019),vec3(.047,.133,.112));
        const vec3 groundLeaf[5]=vec3[5](vec3(.094,.221,.055),vec3(.235,.327,.062),
            vec3(.135,.182,.089),vec3(.358,.167,.031),vec3(.095,.178,.134));
        const vec3 petal[5]=vec3[5](vec3(.94,.83,.65),vec3(.28,.28,.97),
            vec3(.66,.21,.66),vec3(.98,.49,.035),vec3(.8,.91,.99));
        float leafTone=noise(pos.xz*.47+pos.y*.11);
        if(kind==5){
            base=canopy[id]*(.66+.65*leafTone);
            if(id==3){base=mix(base,vec3(.64,.30,.028),smoothstep(.56,.84,leafTone));}
            float rime=smoothstep(biome.y-.25,biome.y-.065,pos.y/biome.x+.06*leafTone);
            base=mix(base,vec3(.54,.65,.79),rime*smoothstep(.43,.92,n.y));
        }else{
            base=groundLeaf[id]*(.55+.65*leafTone);
            if(plantMaterial==1){base=mix(canopy[id],base,.32+.5*leafTone);}
            if(plantMaterial==2){base=id==1 && leafTone>.49?vec3(.98,.62,.06):petal[id];}
            if(plantMaterial==3){base*=vec3(.65,.57,.36);}
            if(plantMaterial==4){base=vec3(.27,.38,.085)*(.67+.55*leafTone);}
            if(plantMaterial==5){base=vec3(.23,.085,.021);}
            if(plantMaterial==6){base=vec3(1.,.94,.74);}
            if(plantMaterial==7){base=vec3(1.,.37,.036);}
            if(plantMaterial==8){base=vec3(.47,.32,.97);}
            if(plantMaterial==9){base=vec3(.99,.72,.095);}
            if(plantMaterial==10){base=mix(vec3(.33,.051,.19),vec3(.69,.14,.45),leafTone);}
            if(plantMaterial==11){base=vec3(.88,.38,.62);}
            base*=.48+.92*smoothstep(0.,.45,across);
        }
        vec3 point=pos+n*.14;
        float light=visibility(depthTex,lightVP,point,.00009);
        if(dist>58.){light*=mix(1.,visibility(ridgeTex,ridgeVP,pos+n*1.75,.00018),smoothstep(58.,105.,dist));}
        float nl=dot(n,sun);
        // 薄叶背光时保留少量暖色，避免大面积暗黑剪影。
        float direct=light*max(nl,-.32*nl)*(1.-.88*cloud)*mix(.15,1.,daylightFactor);
        vec3 ambient=mix(vec3(.33,.43,.57),vec3(.47,.54,.64),cloud)*(.77+.23*max(0.,n.y));
        vec3 radiance=base*(ambient+vec3(1.09,.946,.78)*direct);
        c=pow(radiance/(1.+.245*radiance),vec3(1./2.2));
    }else{
    vec3 geom=n;
    // 细岩纹和大尺度岩层使用固定世界坐标，视距只改变混合权重。
    vec3 fine=pos/3.3;
    vec3 strata=pos/31.+vec3(.34,.78,.17);
    float broad=smoothstep(12.,155.,dist);
    float variation=filteredField(pos*.038)+.48*filteredField(pos*.119);
    // 草甸和腐殖土完全盖住岩层时跳过两级三向岩石采样。
    float altitude=pos.y/biome.x;
    bool groundOnly=kind==0 && rockRoof<.001 && geom.y>.89 && altitude+.13*variation<biome.y-.30;
    vec3 rock=vec3(.42),relief=vec3(0.);
    if(!groundOnly){
        rock=mix(triplanar(stoneTex,fine,w),triplanar(stoneTex,strata,w),.21+.72*broad);
        relief=mix(stoneDetail(fine,w,n),stoneDetail(strata,w,n),.19+.71*broad);
    }
    float grain=dot(rock,vec3(.3,.55,.15));
    vec2 uv=pos.xz*.32;
    vec3 snow=vec3(.82);
    vec2 ripples=vec2(0.);
    if(kind<=1 && altitude>biome.y-.26){
        snow=texture(snowTex,uv).rgb;
        ripples=texture(snowN,uv).rg*2.-1.;
        ripples+=.37*(texture(snowN,uv*3.7).rg*2.-1.);
    }
    float crust=filteredField(pos*.64)+.45*filteredField(pos*3.);
    float slope=n.y+.085*n.x+.15*crust+.20*variation+.21*(grain-.4);
    // 凹槽积雪比外露岩脊厚。天穹峰沿用冰舌通道。
    float shelter=(kind==0 && biome.z!=4.)?clamp(marsh,0.,1.):0.;
    slope+=.18*shelter;
    float threshold=kind==1?.76:.635;
    float width=.073+min(.16,.65*fwidth(slope))+.045*broad;
    float cover=smoothstep(threshold-width,threshold+width,slope);
    // 以地表海拔控制积雪，岩缝和背风面提前挂雪。
    float frost=smoothstep(biome.y-.145,biome.y+.095,altitude+.105*variation+.04*crust);
    cover*=frost;
    float icefall=(biome.z==4. && kind==0)?marsh:0.;
    cover=max(cover,icefall*smoothstep(.42,.79,geom.y));
    cover*=1.-rockRoof;
    if(kind>=2){cover=0.;}
    vec3 snowDetail=vec3(ripples.x,0,ripples.y)*.36*(1.-broad);
    n=normalize(n+mix(relief*.78,snowDetail,cover));
    vec3 stoneColor=pow(rock,vec3(2.2))*vec3(.57,.61,.64)+.032;
    vec3 iceColor=vec3(.76,.845,.92)*(.79+.24*snow)*(1.+crust*.064);
    if(biome.z==1. && kind<=1){
        // 石层倾角随地层改变，细裂纹在缩成亚像素前逐渐消失。
        float bedding=pos.y+.18*pos.x-.09*pos.z+1.24*variation+.16*crust;
        float line=abs(fract(bedding*.79)-.5);
        float span=fwidth(bedding);
        float joint=(1.-smoothstep(.014,.054+span,line))*(1.-smoothstep(.07,.39,span));
        float weathering=smoothstep(-.31,.33,variation+.28*crust);
        stoneColor*=mix(vec3(.79,.86,.94),vec3(1.27,1.14,.96),weathering)*(1.-.34*joint);
    }
    if(biome.z==2. && kind<=1){
        // 沉积岩层随地质走向微倾。远处带宽不足一个像素时衰减。
        float layer=pos.y+.115*pos.x+.052*pos.z+1.8*variation;
        float footprint=fwidth(pos.y+.115*pos.x+.052*pos.z);
        float lamina=sin(layer*3.4)*(1.-smoothstep(.14,.85,footprint));
        float stripe=.5+.32*sin(layer*.64)*(1.-smoothstep(.8,4.,footprint))+.11*lamina+.2*variation;
        vec3 sandstone=mix(vec3(.89,.61,.42),vec3(1.74,1.07,.64),stripe);
        stoneColor*=mix(sandstone,vec3(1.),smoothstep(.39,.71,altitude));
    }
    if(biome.z==3. && kind<=1){stoneColor*=vec3(.84,.81,.77);}
    if(biome.z==4. && kind<=1){
        // 冰流切出的陡面可见蓝冰和压雪夹层，低处保留深色冰碛石。
        float face=max(icefall,smoothstep(.16,.39,altitude+.08*variation))*(1.-smoothstep(.54,.86,geom.y));
        float band=filteredField(pos*vec3(.063,1.04,.086));
        vec3 blue=mix(vec3(.045,.193,.281),vec3(.48,.71,.79),clamp(.54+variation+.37*band+.21*crust,0.,1.));
        stoneColor=mix(stoneColor*vec3(.68,.8,.94),blue,face*.89);
        iceColor*=vec3(.91,.98,1.06);
    }
    base=mix(stoneColor*(1.+.36*variation),iceColor,cover);
    float groundRoughness=-1.;
    if(biome.z<.5 && kind<=1 && !groundOnly && altitude<.60){
        // 谷底背阴面长苔藓，随海拔过渡至原本的裸岩和雪线。
        float moss=(1.-smoothstep(.24,.58,altitude))*smoothstep(-.27,.26,variation+geom.y*.25);
        vec2 faceUV=w.x>w.z?pos.zy:pos.xy;
        faceUV=mix(faceUV,pos.xz,step(.55,w.y))*.39;
        vec3 lichen=pow(texture(edgeTex,faceUV).rgb,vec3(2.2))*vec3(.48,.71,.42);
        base=mix(base,lichen,moss*.82);
        vec2 micro=(texture(edgeN,faceUV).rg*2.-1.)*(moss*.48);
        n=detailNormal(n,faceUV,micro);
    }
    vec3 turf=mix(vec3(.105,.188,.055),vec3(.23,.23,.064),.5+.44*variation);
    if(biome.z<.5){turf*=vec3(.59,.84,.84);}
    if(abs(biome.z-1.)<.5){turf*=vec3(1.38,1.18,.91);}
    if(abs(biome.z-3.)<.5){turf*=vec3(1.64,.84,.74);}
    if(biome.z>3.5){turf*=vec3(.78,.93,1.25);}
    if(kind==0){
        // vec3 meadow=texture(meadowTex,pos.xz*.105).rgb;
        vec3 meadow=biome.z<.5?vec3(.42):texture(meadowTex,pos.xz*.105).rgb;
        float meadowMask=smoothstep(.56,.88,geom.y)*(1.-smoothstep(biome.y-.29,biome.y-.07,altitude+.13*variation));
        meadowMask*=1.-smoothstep(.02,.35,icefall);
        meadowMask*=1.-rockRoof;
        // vec3 grass=turf*(.36+2.4*meadow.g)*(.85+.3*grain);
        // 细长的叶纹随像素覆盖率衰减，实体草束渐隐后仍有连续的草甸色带。
        vec3 grass=turf;
        if(meadowMask>0.){
            vec2 p=pos.xz;
            vec2 streak=vec2(p.x-.38*p.y,p.y+.38*p.x)*vec2(20.,5.);
            float fiber=filteredField(vec3(streak.x,0.,streak.y));
            float warmth=.52+.48*max(0.,dot(geom,sun));
            vec3 field=meadowTone(p,warmth)*(.82+.15*meadow.g+.26*fiber);
            grass=mix(turf,field,.86)*(.87+.3*grain);
        }
        float plaza=length(pos.xz-vec2(0,24));
        float path=1.-smoothstep(.83,1.32,abs(across)+crust*.39);
        path=max(path,1.-smoothstep(5.8,6.26,plaza));
        // 土路只保留在出发营地附近。
        // path*=1.-smoothstep(.10,biome.y,altitude);
        path*=1.-smoothstep(13.,25.,plaza);
        vec3 gravel=vec3(.34,.263,.176)*(.57+grain+.19*crust);
        if(meadowMask>0.){
            bool forest=biome.z<.5;
            vec2 floorUV=pos.xz*(forest || biome.z==3.?.40:.21);
            vec3 soil=texture(floorTex,floorUV).rgb;
            vec4 surface=texture(floorN,floorUV);
            vec3 albedo=pow(soil,vec3(2.2));
            vec2 micro=surface.rg*2.-1.;
            if(forest){
                grass=mix(albedo*vec3(.79,1.03,.65),grass*.43,clamp(.31+variation*.49,.08,.57));
                gravel=albedo*vec3(1.35,1.12,.94);
                // 实拍石纹沿小径铺设，横缝按排变化，中央错缝只出现在部分石板上。
                float along=24.-pos.z;
                float lane=abs(across)+.091*crust+.047*variation;
                path=(1.-smoothstep(.97,1.11,lane))*smoothstep(-3.,-.5,along)
                    *(1.-smoothstep(22.,29.,along+1.55*crust+1.7*lane));
                if(path>0.){
                    vec2 st=vec2(across,along);
                    float course=along*1.63+.21*sin(along*1.84)+.023*across+.017*crust;
                    float row=floor(course);
                    float split=hash(vec2(row,8.));
                    float gapX=abs(across-(split-.44)*.91+.019*crust);
                    float gapY=abs(fract(course+.5)-.5)*.61;
                    float edge=min(gapY,mix(1.2,gapX,step(.22,split)));
                    edge=min(edge,1.034-lane);
                    float blur=min(.043,.46*length(fwidth(st)));
                    float slab=smoothstep(.004,.025+blur,edge);
                    // 原图是乱石铺装，取单块石材内部，避免把原图拼缝也印到板面上。
                    const vec2 cores[6]=vec2[6](vec2(.298,.09),vec2(.75,.106),vec2(.47,.4),
                                               vec2(.615,.604),vec2(.282,.56),vec2(.228,.395));
                    float halfSlab=step(.22,split)*step((split-.44)*.91-.019*crust,across);
                    float seed=hash(vec2(row,halfSlab));
                    vec2 tile=vec2(across*.075,course*-.063);
                    vec2 uvStone=cores[int(seed*6.)]+vec2(tile.x,(.5-fract(course))*.063);
                    vec4 stone=textureGrad(meadowTex,uvStone,dFdx(tile),dFdy(tile));
                    float value=clamp(.155+.48*stone.a+.039*variation,.11,.56);
                    value*=.8+.31*seed;
                    float moss=smoothstep(.60,1.14,lane+.21*variation+.23*crust);
                    vec3 stoneBase=value*mix(vec3(.84,.90,.865),vec3(.32,.43,.205),moss);
                    gravel=mix(vec3(.026,.031,.016),stoneBase,slab);
                    vec2 edgeNrm=vec2(dFdx(edge),dFdy(edge));
                    vec2 detail=(stone.rg*2.-1.)*.54;
                    vec3 bevel=detailNormal(geom,st,detail);
                    vec3 grad=cross(dFdy(pos),geom)*edgeNrm.x+cross(geom,dFdx(pos))*edgeNrm.y;
                    bevel=normalize(bevel-grad*inversesqrt(dot(grad,grad)+1.e-14)*slab*(1.-slab)*1.85);
                    micro=mix(micro,vec2(bevel.x,-bevel.z)*1.37,path);
                    surface.a=mix(surface.a,.62-.22*slab+.16*moss,path);
                }
            }else{
                grass=mix(albedo*vec3(.79,1.14,.67),grass*.78,.42);
                gravel=pow(texture(edgeTex,pos.xz*.28).rgb,vec3(2.2));
                if(biome.z==1.){
                    // 湖边干草、林下腐殖土和林隙绿草不再使用同一片亮绿色。
                    float dry=smoothstep(.015,.42,variation+.24*crust+.12*geom.x);
                    grass=mix(grass,albedo*vec3(1.16,.87,.49),.64*dry);
                    grass=mix(grass,gravel*vec3(.63,.52,.39),.46*shelter);
                    gravel*=vec3(1.18,1.06,.91);
                }else if(biome.z==2.){
                    grass*=vec3(1.43,.95,.59); gravel*=vec3(1.51,1.02,.73);
                    path=max(path,smoothstep(-.32,.31,variation+.31*crust));
                }else if(biome.z==3.){
                    grass=mix(albedo*vec3(1.39,.77,.39),grass*.68,smoothstep(-.18,.6,variation));
                    gravel*=vec3(1.16,.96,.73);
                }else if(biome.z==4.){
                    path=max(path,smoothstep(-.45,.34,variation+.22*crust+altitude));
                    gravel*=vec3(.73,.86,1.03);
                }
                micro=mix(micro,texture(edgeN,pos.xz*.28).rg*2.-1.,path);
            }
            float strength=meadowMask*(1.-cover);
            n=normalize(mix(n,normalize(geom+vec3(micro.x,0.,-micro.y)*.74),strength));
            groundRoughness=mix(.78,clamp(surface.a*(forest?.89:1.),.39,.97),strength);
        }
        base=mix(base,mix(grass,gravel,path),meadowMask*(1.-cover));
    }
    if(kind==2){base=vec3(.063,.031,.015)*(.75+grain);}
    if(kind==3){base=vec3(.87,.086,.008);}
    /* 针叶、草色在上方植被分支计算。
    if(kind==5){
        vec3 needles=biome.z==3.?vec3(.34,.123,.025):vec3(.026,.106,.049);
        base=needles*(.5+grain+.32*crust+.24*variation);
    }
    if(kind==6){base=turf*(.78+.55*grain);}
    */
    if(kind==7){base=vec3(.24,.058,.026)*(.69+grain);}
    if(kind==2 || kind==7){
        // 栈栏与木屋的分板缝，屋面按坡铺设，远处逐渐滤去窄缝。
        vec2 board=abs(geom.x)>.65?pos.zy:pos.xy;
        if(abs(geom.y)>.55){board=pos.zx;}
        float row=board.y*4.3;
        float seam=smoothstep(.43,.5,abs(fract(row)-.5))*(1.-smoothstep(.09,.48,fwidth(row)));
        vec2 woodUV=board.yx*vec2(.74,.25);
        vec3 wood=texture(barkTex,woodUV).rgb;
        base=(kind==2?vec3(.138,.075,.036):vec3(.122,.045,.025))*(.43+1.46*wood.g)*(1.-.49*seam);
        if(biome.z==2.){base*=vec3(1.53,1.33,1.17);}
        if(biome.z==4.){base=mix(base,vec3(.24,.34,.39)*(.61+grain),kind==7?.94:.41);}
        n=detailNormal(geom,woodUV,(texture(barkN,woodUV).rg*2.-1.)*.23);
    }
    // GGX 微表面反射。法线在相邻像素间变化越快，高光越宽，避免雪晶闪烁。
    vec3 dx=dFdx(n),dy=dFdy(n);
    float variance=min(.18,.22*(dot(dx,dx)+dot(dy,dy)));
    float rough=mix(clamp(.86-.32*grain,.52,.88),.49+.09*crust,cover);
    if(groundRoughness>=0.){rough=mix(groundRoughness,rough,cover);}
    float a2=min(1.,rough*rough*rough*rough+variance);
    vec3 h=normalize(sun+v);
    float nl=max(dot(n,sun),0.),nv=max(dot(n,v),.001);
    float nh=max(dot(n,h),0.),vh=clamp(dot(v,h),0.,1.);
    float denom=nh*nh*(a2-1.)+1.;
    float D=a2/(3.141593*denom*denom);
    float G=.5/max(.001,nl*sqrt(nv*nv*(1.-a2)+a2)+nv*sqrt(nl*nl*(1.-a2)+a2));
    float f0=mix(.041,.021,cover);
    float F=f0+(1.-f0)*pow(1.-vh,5.);
    vec3 face=normalize(cross(dFdx(pos),dFdy(pos)));
    float lit=visibility(depthTex,lightVP,pos+face*(.11+biome.x*.00063),.00009);
    // 近处远山阴影的权重为零，省去第二轮 9 点采样。
    if(dist>58.){
        float ridge=visibility(ridgeTex,ridgeVP,pos+face*1.75,.00018);
        lit*=mix(1.,ridge,smoothstep(58.,105.,dist));
    }
    float cloudShade=noise(pos.xz*.018+time*vec2(-.023,.008));
    float direct=lit*nl*(1.-.94*cloud)*(.81+.19*cloudShade)*smoothstep(-.08,.16,dot(geom,sun));
    vec3 ambient=mix(vec3(.225,.32,.49),vec3(.43,.51,.625),cloud)*(.57+.43*max(n.y,0.));
    if(biome.z==1. || biome.z==2.){ambient*=1.-.54*shelter;}
    // 晴天只提亮间接光，树冠背光面额外补光，保留雪面高光。
    float clearDay=(1.-smoothstep(.15,.68,cloud))*daylightFactor;
    ambient*=1.+clearDay*(kind==5?.32:.075);
    ambient*=1.-.76*rockRoof;
    if(kind==5){base+=vec3(.005,.012,.006)*clearDay;}
    direct*=mix(.15,1.,daylightFactor);
    vec3 radiance=base*ambient+((1.-F)*base+3.141593*D*G*F)*direct*vec3(1.09,.946,.78);
    if(kind==0 && (biome.z<.5 || biome.z==3.)){
        // 林床接触阴影和潮湿铺装的天光反射，叶荫下也能辨认板面。
        float wet=1.-smoothstep(.4,.64,rough);
        float skyReflection=.023+.17*pow(1.-min(1.,nv),3.);
        radiance+=wet*vec3(.73,.85,.84)*skyReflection*(.58+.42*lit)*daylightFactor;
        radiance*=1.-.61*clamp(marsh,0.,1.);
    }
    // 背光雪缘的透光与掠射角天空反射。
    radiance+=cover*vec3(.12,.16,.19)*pow(max(0.,dot(-v,sun)),5.)*lit*(1.-cloud);
    radiance+=ambient*(f0+.19*pow(1.-min(nv,1.),5.))*(1.-rough);
    c=pow(radiance/(1.+.245*radiance),vec3(1./2.2));
    // 只让阳光直射的亮雪轻微泛白，接近反光方向时稍强，保留雪纹。
    const float snowGlare=.045;
    float facing=smoothstep(.45,.98,dot(reflect(-sun,geom),v));
    float glare=cover*smoothstep(.28,.79,direct)*(.58+.42*facing);
    c+=glare*min(vec3(snowGlare),max(vec3(0.),1.-c)*.36);
    // 出阴影时亮雪最明显，限制接近纯白的区域，保留表面细节。
    float brightSnow=cover*smoothstep(.15,.64,direct);
    c+=min(c*eyeBoost*(.18+.82*brightSnow),max(vec3(0.),1.-c)*.42);
    if(kind==4){c=vec3(1.,.59,.19);}
    if(kind==4){
        vec3 glass=vec3(.29,.43,.48)+.15*max(0.,reflect(-v,geom).y);
        c=mix(vec3(1.,.66,.27),glass,.78*daylightFactor);
    }
    }
    // 日落转暖，夜间保留轮廓。雾与地形同步变暗，灯光和引导仪单独保留。
    float twilight=4.*daylightFactor*(1.-daylightFactor)*(1.-cloud);
    vec3 lightTint=mix(vec3(.31,.40,.57),vec3(1.),daylightFactor);
    lightTint*=mix(vec3(1.),vec3(1.15,.96,.84),twilight);
    if(kind!=4){c*=lightTint;}
    // 头灯从眼位投射，中心聚光、边缘柔化，随后仍受雾和风雪遮挡。
    float alignment=dot(-v,lampDirection);
    if(alignment>.86 && dist<32. && kind!=4){
        float cone=.35*smoothstep(.86,.975,alignment)+.65*smoothstep(.946,.995,alignment);
        float falloff=(1.-smoothstep(18.,32.,dist))/(1.+.0045*dist*dist);
        float diffuse=.28+.72*max(dot(n,v),0.);
        vec3 reflected=sqrt(max(base,vec3(.012)))*vec3(1.,.96,.84);
        c+=reflected*cone*falloff*diffuse*1.55*max(vec3(0.),1.-c);
    }
    // 队友的光锥以对方额头为原点。先按距离剔除，多灯重叠时压住高光。
    if(partyCount>0 && kind!=4 && dist<112.){
        float illumination=0.;
        for(int i=0;i<partyCount;i++){
            vec3 ray=pos-partyLights[i].xyz;
            float d2=dot(ray,ray);
            if(d2>1024. || d2<.04) continue;
            vec3 dir=ray*inversesqrt(d2);
            float aim=dot(dir,partyDirs[i]);
            if(aim<=.86) continue;
            float cone=.35*smoothstep(.86,.975,aim)+.65*smoothstep(.946,.995,aim);
            float falloff=(1.-smoothstep(18.,32.,sqrt(d2)))/(1.+.0045*d2);
            illumination+=partyLights[i].w*cone*falloff*(.28+.72*max(dot(n,-dir),0.));
        }
        c+=sqrt(max(base,vec3(.012)))*vec3(1.,.96,.84)*min(1.55*illumination,1.65)*max(vec3(0.),1.-c);
    }
    // 火光只影响近处材质，夜间更明显，依旧受后续雾和风雪遮挡。
    if(fireCount>0 && kind!=4 && dist<40.){
        float warmth=0.;
        for(int i=0;i<fireCount;i++){
            vec3 delta=fireLights[i].xyz-pos;
            float d2=dot(delta,delta);
            if(d2>=16.) continue;
            float diffuse=max(0.,dot(n,delta)*inversesqrt(max(.01,d2)));
            warmth+=fireLights[i].w*(.35+.65*diffuse)*(1.-smoothstep(.25,16.,d2))/(1.+.42*d2);
        }
        c+=vec3(1.,.48,.12)*min(1.,warmth)*mix(.93,.47,daylightFactor)*max(vec3(0.),1.-c);
    }
    // 直接给地形片元着色，箭头随坡面起伏，不会悬空或与地面争抢深度。
    // 密草会盖住地面，引导仪开启时也在叶片上延续同一处投影。
    if((kind==0 || kind==8 || kind==9) && dot(groundArrow.zw,groundArrow.zw)>.5 &&
       abs(pos.y-guideHeight)<1.8 && (kind!=0 || norm.y>.15)){
        vec2 offset=pos.xz-groundArrow.xy;
        float along=dot(offset,groundArrow.zw);
        float side=abs(dot(offset,vec2(-groundArrow.w,groundArrow.z)));
        float shaft=max(side-.095,max(-1.3-along,along-.45));
        float head=max(.42-along,side-(1.35-along)*.54);
        float edge=min(shaft,head);
        float aa=max(.003,.6*fwidth(edge));
        float mask=1.-smoothstep(-aa,aa,edge);
        // 原固定红色和不透明度改由设置页控制。
        // c=mix(c,vec3(.96,.16,.18),.22*mask);
        c=mix(c,guideTint.rgb,guideTint.a*mask);
    }
    // 低于山脊的云海与近地吹雪分别计算，山谷被遮住时仍保留峰顶。
    vec2 below=eye.xz-v.xz*min(dist,(eye.y+62.)/max(v.y,.01));
    below.x-=time*1.4;
    // 斜看远处云海时，单个像素可能跨过许多细纹。保留云层移动及平均密度。
    float bankPixel=length(fwidth(below));
    // 云海只出现在谷底，高处不需要为每个像素计算三层噪声。
    float bank=0.;
    if(pos.y< -24. && dist>25.){
        // bank=noise(below*.009)+.34*noise(below*.038)+.14*noise(below*.096);
        vec3 frequency=vec3(.009,.038,.096);
        vec3 detail=vec3(noise(below*.009),noise(below*.038),noise(below*.096));
        vec3 fade=smoothstep(vec3(.35),vec3(1.),frequency*bankPixel);
        bank=dot(mix(detail,vec3(.5),fade),vec3(1.,.34,.14));
    }
    float sea=(1.-smoothstep(-103.,-24.,pos.y+bank*46.))*smoothstep(25.,120.,dist);
    /* 原本按整段视距叠加贴地吹雪，远处陡壁会产生竖条。
    float drift=noise(vec2(pos.x*.23-time*1.9,pos.z*.49+time*.57));
    float fog=1.-exp(-dist*(.00094+.0008*cloud+.046*mist+.028*wind*drift));
    */
    float drift=.5+filteredField(pos*vec3(.23,.17,.49)+vec3(-time*1.9,0.,time*.57));
    float localSnow=wind*(1.-smoothstep(18.,92.,dist));
    // 原轻雾沿整段视距累积，远山容易变成一片蓝白色。
    // float fog=1.-exp(-dist*(.00094+.0008*cloud+.046*mist)-.028*min(dist,24.)*localSnow*drift);
    float density=dist*(.00094+.0008*cloud+.046*mist);
    // 轻雾从中远景逐渐显现，限制最远处的遮盖比例。浓雾和风雪仍按天气衰减。
    float distant=mountainHaze*smoothstep(85.,420.,dist)*(1.-exp(-density*.55));
    float weatherFog=mix(distant,1.-exp(-density),smoothstep(.065,.18,mist));
    float fog=1.-(1.-weatherFog)*exp(-.028*min(dist,24.)*localSnow*drift);
    vec3 haze=mix(vec3(.69,.8,.92),vec3(.76,.81,.86),cloud);
    float valley=(1.-smoothstep(14.,82.,max(eye.y,pos.y)))*smoothstep(9.,115.,dist)*(1.-fog);
    if(biome.z==2.){c=mix(c,vec3(.88,.69,.49)*lightTint,valley*.18);}
    if(biome.z==3.){c=mix(c,vec3(.86,.86,.82)*lightTint,valley*(.21+.09*cloud));}
    if(biome.z==4.){haze*=vec3(.91,.98,1.05);}
    c=mix(c,(vec3(.69,.75,.83)+bank*.19)*lightTint,sea);
    c=mix(c,haze*lightTint,fog);
    if(biome.z<.5){
        // 湿空气只积在林谷，近景保留对比，离开雨林或登上山脊后自然散去。
        float lengthInGrove=min(dist,85.)*(1.-smoothstep(12.,64.,max(pos.y,eye.y))*.76);
        float humidity=.023+.008*cloud+.011*mist;
        float woodlandFog=grove*(1.-exp(-max(lengthInGrove-3.,0.)*humidity))*(1.-fog);
        vec3 scatter=mix(vec3(.465,.556,.495),vec3(.78,.843,.807),smoothstep(-.22,.45,-v.y));
        float luma=dot(c,vec3(.24,.68,.08));
        c=mix(c,vec3(luma),.18*grove);
        c=mix(c,scatter*lightTint,woodlandFog);
        // 潭面水雾只出现在谷底，避免把整座远山染白。
        float layer=(1.-smoothstep(3.,23.,pos.y))*smoothstep(8.,56.,dist);
        float spray=(1.-smoothstep(2.,12.,length(pos.xz-vec2(6.,-22.))))*(1.-smoothstep(2.,11.,pos.y));
        c=mix(c,vec3(.63,.78,.70)*lightTint,(.115*layer+.19*spray)*(1.-fog)*daylightFactor);
        if(daylightFactor>.12 && cloud<.8){
            float rays=forestLight(-v,dist)*daylightFactor*(1.-cloud)*(1.-fog);
            c+=vec3(.16,.145,.082)*rays*(1.-min(c,vec3(1.)));
        }
    }
    c+=localSnow*.055*drift*smoothstep(2.,16.,dist)*lightTint;
    color=vec4(c,1.);
}

