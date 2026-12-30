#version 330
in vec3 ray;
out vec4 result;
uniform sampler2D sceneDepth;
uniform sampler3D cloudNoise;
uniform vec2 clipPlanes;
uniform vec4 sizes;
uniform vec3 eye,sun;
uniform vec4 layer,flow;
uniform float billow;

// 在固定的山地坐标内采样。两层纹理在风偏移绕回时均跨整数个周期。
vec3 cloudPoint(vec3 p)
{
    vec2 xz=p.xz*flow.zw-flow.xy;
    return vec3(xz.x,.37+.21*(p.y-layer.x)/layer.y,xz.y);
}

void main()
{
    result=vec4(0.);
    float rayScale=length(ray);
    vec3 d=ray/rayScale;
    float dy=abs(d.y)>.00001?d.y:(d.y<0.?-.00001:.00001);
    vec2 bounds=(vec2(layer.x-layer.y,layer.x+layer.y)-eye.y)/dy;
    float start=max(0.,min(bounds.x,bounds.y));
    float stop=min(1350.,max(bounds.x,bounds.y));
    if(stop<=start) return;
    ivec2 pixel=ivec2(gl_FragCoord.xy*sizes.xy/sizes.zw);
    float depth=texelFetch(sceneDepth,pixel,0).r;
    float opaque=rayScale*clipPlanes.x/mix(1.,clipPlanes.x/clipPlanes.y,depth);
    float finish=min(stop,opaque);
    if(finish<=start) return;

    // 步长由云层边界决定，地形只截断末段。前景移动不会改变其余采样位置。
    float span=stop-start;
    float focus=smoothstep(2.,11.,span/layer.y);
    float t=start;
    float transmission=1.;
    float lighting=0.,distanceSum=0.;
    vec3 towardLight=sun*inversesqrt(max(.001,dot(sun,sun)));
    towardLight.xz*=2.*smoothstep(-.16,.16,towardLight.y)-1.;
    towardLight.y=abs(towardLight.y);
    vec3 slope=vec3(flow.z,.21/layer.y,flow.w);
    float frequency=length(d*slope)*64.;
    const int steps=16;
    for(int i=1;i<=steps;++i)
    {
        float u=float(i)/float(steps);
        float end=min(finish,start+span*mix(u,u*u,focus));
        float stepLength=end-t;
        float mid=t+.5*stepLength;
        vec3 p=eye+d*mid;
        float h=(p.y-layer.x)/layer.y;
        vec3 q=cloudPoint(p);
        // 远处和擦过云面的长步长使用平滑的 mip 层，避免逐帧抖动和条带。
        float lod=max(0.,log2(max(.01,frequency*stepLength*.52+mid/sizes.w*.24)));
        float mass=textureLod(cloudNoise,q,lod).r;
        vec3 twist=vec3(3.125*q.x+1.875*q.z,2.4*q.y-billow,3.125*q.z-1.875*q.x);
        float detail=textureLod(cloudNoise,twist,lod+1.05).r;
        float shape=(mass-.5)*1.65+(detail-.5)*.65+layer.z-.52*h*h;
        float density=smoothstep(-.135,.235,shape)*(1.-smoothstep(.72,1.,abs(h)));
        density*=smoothstep(0.,4.,mid)*(1.-smoothstep(680.,1350.,mid));
        if(density>.001)
        {
            // 朝阳侧另取一个粗采样，形成有明暗层次的云冠和背光阴影。
            vec3 probe=q+towardLight*slope*layer.y*.86;
            float shade=textureLod(cloudNoise,probe,lod+.8).r;
            float top=smoothstep(-.68,.76,h);
            float lit=clamp(.19+.59*top+1.34*(mass-shade)+.20*(1.-density),.04,1.);
            float absorb=1.-exp(-density*stepLength*layer.w);
            float weight=transmission*absorb;
            lighting+=lit*weight;
            distanceSum+=mid*weight;
            transmission*=1.-absorb;
            if(transmission<.012) break;
        }
        if(end>=finish) break;
        t=end;
    }
    // 光照和距离均按不透明度加权，最后一个通道保存可见路径长度供全分辨率合成。
    result=vec4(lighting,1.-transmission,distanceSum,finish-start);
}
