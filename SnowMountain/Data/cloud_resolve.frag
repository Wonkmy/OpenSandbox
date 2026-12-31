#version 330
in vec3 ray;
out vec4 color;
uniform sampler2D sceneDepth,cloudField;
uniform vec2 origin,clipPlanes,light;
uniform vec4 sizes,layer;
uniform vec3 eye,sun;
uniform int mountainId;

// 与 cloud_volume.frag 一致，近处比较的是渐入后的有效雾程。
float fogPath(float t)
{
    if(t>=4.) return t-2.;
    return t*t*t*(8.-t)/128.;
}

// 优先混合与本像素可见云层厚度接近的邻居，防止背景颜色晕到山脊和枝叶上。
vec4 gatherCloud(ivec2 pos,float weight,float path)
{
    vec4 value=texelFetch(cloudField,clamp(pos,ivec2(0),ivec2(sizes.zw)-1),0);
    // float delta=(value.w-path)/(1.6+.12*path); // 近处过宽，树干容易混入后方山坡的浓雾。
    float delta=(value.w-path)/(.65+.12*path);
    weight/=1.+delta*delta;
    // 原来只削弱比当前像素远的样本，斜坡上每隔一行会偏暗。相近深度双向补偿，
    // 遇到明显的前后景遮挡仍沿用原来的单向限制。
    // float mask=min(1.,path/max(value.w,.001));
    float ratio=path/max(value.w,.0001);
    float similar=1.-smoothstep(.05,.30,abs(ratio-1.));
    float mask=mix(min(1.,ratio),1.+(ratio-1.)*(1.-value.y),similar);
    return vec4(value.xyz*mask,1.)*weight;
}

void main()
{
    color=vec4(0.);
    float rayScale=length(ray);
    vec3 d=ray/rayScale;
    float dy=abs(d.y)>.00001?d.y:(d.y<0.?-.00001:.00001);
    vec2 bounds=(vec2(layer.x-layer.y,layer.x+layer.y)-eye.y)/dy;
    float start=max(0.,min(bounds.x,bounds.y));
    float stop=min(1350.,max(bounds.x,bounds.y));
    if(stop<=start) return;

    vec2 pixel=gl_FragCoord.xy-origin;
    float depth=texelFetch(sceneDepth,ivec2(pixel),0).r;
    float opaque=rayScale*clipPlanes.x/mix(1.,clipPlanes.x/clipPlanes.y,depth);
    // float path=min(stop,opaque)-start; // 旧版没有扣除近景渐入区。
    float finish=min(stop,opaque);
    if(finish<=start) return;
    float path=fogPath(finish)-fogPath(start);
    if(path<=.0001) return;
    vec2 pos=pixel*sizes.zw/sizes.xy-.5;
    ivec2 base=ivec2(floor(pos));
    vec2 f=fract(pos);
    vec4 fog=gatherCloud(base,(1.-f.x)*(1.-f.y),path)
            +gatherCloud(base+ivec2(1,0),f.x*(1.-f.y),path)
            +gatherCloud(base+ivec2(0,1),(1.-f.x)*f.y,path)
            +gatherCloud(base+ivec2(1,1),f.x*f.y,path);
    if(fog.y<=.0001*fog.w) return;
    float alpha=clamp(fog.y/fog.w,0.,1.);
    float lit=fog.x/fog.y;
    float dist=fog.z/fog.y;

    // 色温沿用天空的昼夜过渡。雨林偏青，峡谷和冰湖晨昏带暖色，冰川偏蓝。
    float day=light.x,cloud=light.y;
    float dusk=4.*day*(1.-day)*(1.-cloud*.68);
    float facing=max(0.,dot(d,sun));
    float halo=facing*facing;
    halo*=halo;
    vec3 shade=mix(vec3(.135,.19,.29),vec3(.55,.66,.76),day);
    vec3 bright=mix(vec3(.28,.36,.49),vec3(.99,.985,.96),day);
    vec3 c=mix(shade,bright,lit);
    c*=1.-cloud*(.12+.13*day);
    c+=vec3(.10,.083,.055)*halo*lit*day*(1.-cloud);
    if(mountainId==0)
    {
        c*=vec3(.96,1.,.965);
        // 雾杉峰的林雾已经在地表着色时混入。仅在镜头处于云中时缓和近景叠加，
        // 远山、天空、林间光束和其它山的色调保持原样。
        float grove=1.-smoothstep(14.,51.,eye.y);
        float inside=1.-smoothstep(.45,1.,abs(eye.y-layer.x)/layer.y);
        alpha*=1.-.14*grove*inside*(1.-smoothstep(6.,24.,opaque));
    }
    if(mountainId==2) c*=vec3(1.04,1.,.955);
    if(mountainId==3) c*=vec3(1.045,1.015,.94);
    if(mountainId==4) c*=vec3(.93,.98,1.04);
    c=mix(c,vec3(.83,.46,.38)+lit*vec3(.22,.30,.18),dusk*(.39+.45*halo));
    vec3 horizon=mix(vec3(.21,.29,.44),vec3(.71,.8,.91),day);
    c=mix(c,horizon,smoothstep(160.,1100.,dist)*.61);
    color=vec4(c,alpha);
}
