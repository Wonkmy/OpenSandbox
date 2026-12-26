#version 330
in vec3 ray;
out vec4 color;
uniform vec3 sun;
uniform vec4 weather;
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
void main(){
    vec3 d=normalize(ray);
    float h=max(d.y,0.),cloud=weather.y;
    vec3 horizon=mix(vec3(.69,.8,.92),vec3(.76,.81,.86),cloud);
    vec3 sky=mix(horizon,mix(vec3(.085,.26,.52),vec3(.34,.41,.5),cloud),smoothstep(0.,.73,pow(h,.66)));
    vec2 p=d.xz/(h+.075)*vec2(1.1,1.6)-weather.x*vec2(.014,.004)*(1.+weather.w*3.);
    float density=0.,amp=.53;
    for(int i=0;i<6;i++){
        density+=noise(p)*amp;
        p=mat2(1.72,1.18,-1.18,1.72)*p+17.5;
        amp*=.5;
    }
    float s=max(dot(d,sun),0.);
    vec3 clouds=mix(vec3(.96,.935,.91),vec3(.47,.53,.62),clamp(cloud*.58+density-.44,0.,1.));
    sky=mix(sky,clouds,smoothstep(.39,.64,density+cloud*.38)*smoothstep(0.,.15,h));
    // 白天日轮和夜间月光共享轨迹，阴云与浓雾遮挡天体。
    // sky+=vec3(1.,.85,.62)*(pow(s,16.)*.27+pow(s,420.)*.52+pow(s,6000.))*(1.-cloud);
    // color=vec4(mix(sky,horizon,weather.z*.86),1.);
    float night=1.-daylightFactor;
    float dusk=4.*night*daylightFactor*(1.-cloud);
    vec3 tint=mix(vec3(.31,.40,.57),vec3(1.),daylightFactor);
    tint*=mix(vec3(1.),vec3(1.15,.96,.84),dusk);
    sky*=tint*mix(1.,.46,night*smoothstep(.02,.55,h));
    sky+=vec3(.44,.16,.045)*dusk*exp(-h*5.)*(.35+.65*s);
    sky+=vec3(1.,.85,.62)*(pow(s,16.)*.27+pow(s,420.)*.52+pow(s,6000.))*(1.-cloud)*daylightFactor;
    float moon=max(0.,dot(d,-sun));
    sky+=vec3(.66,.78,1.)*(.16*pow(moon,110.)+.8*smoothstep(.99964,.99982,moon))*night*(1.-cloud);
    color=vec4(mix(sky,horizon*tint,weather.z*.86),1.);
}
