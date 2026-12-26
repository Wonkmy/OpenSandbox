#version 330
in vec3 pos;
in vec3 norm;
in float across;
in float marsh;
flat in int plantMaterial;
uniform sampler2D meadowTex;
uniform vec3 biome; // 山体高差、雪线比例、山峰编号
out vec4 color;
uniform sampler2D snowTex,snowN,stoneTex,stoneN,depthTex;
uniform vec3 eye,sun;
uniform vec3 lampDirection;
uniform vec4 weather; // 时间、阴云、雾、风雪
uniform mat4 lightVP,ridgeVP;
uniform sampler2D ridgeTex;
// uniform int kind; // 每个三角形使用所属物体的材质。
flat in int kind;
uniform int shadowQuality;
uniform float eyeBoost;
uniform vec4 groundArrow; // 中心 XZ、指向山路的单位向量
uniform vec4 guideTint;
uniform float mountainHaze;
uniform float daylightFactor;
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
    vec3 shade=vec3(.027,.192,.125),bright=vec3(.38,.59,.068);
    int id=int(biome.z);
    if(id==1){shade=vec3(.062,.229,.102); bright=vec3(.54,.67,.085);}
    if(id==2){shade=vec3(.035,.143,.117); bright=vec3(.235,.375,.112);}
    if(id==3){shade=vec3(.124,.164,.049); bright=vec3(.557,.337,.059);}
    if(id==4){shade=vec3(.035,.139,.108); bright=vec3(.258,.377,.176);}
    float broad=noise(p*.092+biome.z*4.);
    float pattern=.65*broad+.35*noise(p*.31);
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
    if(kind==9){
        // 根部暗、叶尖透光。远处收敛明暗差，压低细叶随镜头移动时的闪点。
        float lit=visibility(depthTex,lightVP,pos+vec3(0.,.14,0.),.00009);
        float tip=mix(across,.55,smoothstep(16.,53.,dist)*.78);
        float sunlit=lit*max(dot(n,sun),0.)*(1.-.83*cloud);
        base=meadowTone(pos.xz,lit)*(.46+.84*tip)*(.77+.40*marsh);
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
        base=mix(deep,shallow,.13+.7*bank+.14*ripple);
        c=mix(base,vec3(.65,.79,.87),.13+.52*shine);
        c*=.69+.31*shade*(1.-.5*cloud);
        float foam=smoothstep(.21,.57,ripple+.16*bank);
        c+=vec3(.56,.67,.7)*foam*min(1.,current+bank*.27);
        c+=vec3(.85,.88,.8)*pow(max(0.,dot(reflect(-sun,n),v)),74.)*shade*(1.-cloud);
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
    vec3 rock=mix(triplanar(stoneTex,fine,w),triplanar(stoneTex,strata,w),.21+.72*broad);
    float grain=dot(rock,vec3(.3,.55,.15));
    vec3 relief=mix(stoneDetail(fine,w,n),stoneDetail(strata,w,n),.19+.71*broad);
    vec2 uv=pos.xz*.32;
    vec3 snow=texture(snowTex,uv).rgb;
    vec2 ripples=texture(snowN,uv).rg*2.-1.;
    ripples+=.37*(texture(snowN,uv*3.7).rg*2.-1.);
    float crust=filteredField(pos*.64)+.45*filteredField(pos*3.);
    float slope=n.y+.085*n.x+.15*crust+.20*variation+.21*(grain-.4);
    float threshold=kind==1?.76:.635;
    float width=.073+min(.16,.65*fwidth(slope))+.045*broad;
    float cover=smoothstep(threshold-width,threshold+width,slope);
    // 以地表海拔控制积雪，岩缝和背风面提前挂雪。
    float altitude=pos.y/biome.x;
    float frost=smoothstep(biome.y-.145,biome.y+.095,altitude+.105*variation+.04*crust);
    cover*=frost;
    if(kind>=2){cover=0.;}
    vec3 snowDetail=vec3(ripples.x,0,ripples.y)*.36*(1.-broad);
    n=normalize(n+mix(relief*.78,snowDetail,cover));
    vec3 stoneColor=pow(rock,vec3(2.2))*vec3(.57,.61,.64)+.032;
    vec3 iceColor=vec3(.76,.845,.92)*(.79+.24*snow)*(1.+crust*.064);
    base=mix(stoneColor*(1.+.36*variation),iceColor,cover);
    vec3 turf=mix(vec3(.105,.188,.055),vec3(.23,.23,.064),.5+.44*variation);
    if(biome.z<.5){turf*=vec3(.59,.84,.84);}
    if(abs(biome.z-1.)<.5){turf*=vec3(1.38,1.18,.91);}
    if(abs(biome.z-3.)<.5){turf*=vec3(1.64,.84,.74);}
    if(biome.z>3.5){turf*=vec3(.78,.93,1.25);}
    if(kind==0){
        vec3 meadow=texture(meadowTex,pos.xz*.105).rgb;
        float meadowMask=smoothstep(.56,.88,geom.y)*(1.-smoothstep(biome.y-.29,biome.y-.07,altitude+.13*variation));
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
    // GGX 微表面反射。法线在相邻像素间变化越快，高光越宽，避免雪晶闪烁。
    vec3 dx=dFdx(n),dy=dFdy(n);
    float variance=min(.18,.22*(dot(dx,dx)+dot(dy,dy)));
    float rough=mix(clamp(.86-.32*grain,.52,.88),.49+.09*crust,cover);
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
    // 晴天只提亮间接光，树冠背光面额外补光，保留雪面高光。
    float clearDay=(1.-smoothstep(.15,.68,cloud))*daylightFactor;
    ambient*=1.+clearDay*(kind==5?.32:.075);
    if(kind==5){base+=vec3(.005,.012,.006)*clearDay;}
    direct*=mix(.15,1.,daylightFactor);
    vec3 radiance=base*ambient+((1.-F)*base+3.141593*D*G*F)*direct*vec3(1.09,.946,.78);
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
    // 直接给地形片元着色，箭头随坡面起伏，不会悬空或与地面争抢深度。
    // 密草会盖住地面，引导仪开启时也在叶片上延续同一处投影。
    if((kind==0 || kind==8 || kind==9) && dot(groundArrow.zw,groundArrow.zw)>.5){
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
    // 云海只出现在谷底，高处不需要为每个像素计算三层噪声。
    float bank=0.;
    if(pos.y< -24. && dist>25.){
        bank=noise(below*.009)+.34*noise(below*.038)+.14*noise(below*.096);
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
    c=mix(c,(vec3(.69,.75,.83)+bank*.19)*lightTint,sea);
    c=mix(c,haze*lightTint,fog);
    c+=localSnow*.055*drift*smoothstep(2.,16.,dist)*lightTint;
    color=vec4(c,1.);
}

