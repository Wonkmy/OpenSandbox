#version 330
in vec3 pos;
in vec3 normal;
in vec3 pigment;
in vec2 uv;
flat in int surfaceKind;
uniform sampler2D texture0;
uniform sampler2D texture1;
uniform sampler2D texture2;
uniform vec3 eye;
uniform vec3 sun;
uniform vec3 lamp;
uniform vec4 climate; // 日照、云量、雾量、林间湿度
uniform vec4 stove;   // 火光中心和亮度
out vec4 finalColor;

void main()
{
    vec3 n=normalize(normal);
    vec3 delta=pos-eye;
    float dist=max(.001,length(delta));
    float day=climate.x;
    float direct=max(dot(n,sun),0.)*day*(1.-.66*climate.y);
    vec3 wood=texture(texture0,uv*vec2(.22,.73)).rgb;
    vec3 rock=texture(texture1,uv*.78).rgb;
    vec3 snow=texture(texture2,uv*.50).rgb;
    vec3 albedo=pigment;
    if(surfaceKind==0) albedo*=.68+1.12*wood;
    else if(surfaceKind==1) albedo*=.53+rock;
    else if(surfaceKind==3) albedo*=.60+.50*snow;
    else albedo*=.94+.13*rock;

    vec3 d=pos-stove.xyz;
    float inside=(1.-smoothstep(4.7,5.23,abs(d.x)))*(1.-smoothstep(3.7,4.24,abs(d.z-1.60)))
                *(1.-smoothstep(2.1,3.2,d.y));
    vec3 light=mix(vec3(.16,.21,.30),vec3(.71,.76,.80),day)*(.93+.12*n.y);
    light+=vec3(1.,.92,.78)*direct*.54;
    light*=1.-.40*inside;
    light+=vec3(1.,.53,.19)*stove.w*inside*2.2/(1.+.38*dot(d,d));
    float aim=smoothstep(.80,.97,dot(delta/dist,lamp));
    light+=vec3(1.,.94,.82)*aim*(1.-smoothstep(1.,18.,dist))*max(.18,dot(n,-delta/dist));
    vec3 c=albedo*light;
    if(surfaceKind==5) c=max(c,albedo*vec3(1.,.90,.74));
    float fog=1.-exp(-max(0.,dist-2.)*(.001+.046*climate.z+.012*climate.w));
    vec3 air=mix(vec3(.70,.8,.9),vec3(.55,.65,.59),climate.w)*mix(.22,1.,day);
    finalColor=vec4(mix(c,air,fog),1.);
}
