#version 330
out vec4 color;
void main(){
    float d=gl_FragCoord.z*255.;
    color=vec4(floor(d)/255.,fract(d),0.,1.);
}
