#version 330
in float across;
in float marsh;
flat in int kind;
uniform sampler2D leafTex;
out vec4 color;
void main(){
    if(kind==11 || kind==12){
        if(texture(leafTex,vec2(across,marsh)).a<.32){discard;}
    }
    float d=gl_FragCoord.z*255.;
    color=vec4(floor(d)/255.,fract(d),0.,1.);
}
