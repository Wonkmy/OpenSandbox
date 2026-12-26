#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform float brightness;
uniform int fxaa;
uniform vec2 viewSize;
out vec4 finalColor;

// FXAA 在有效视口边界内采样，避免读到降分辨率后外围未使用的像素。
vec3 sceneColor(vec2 uv){
    vec2 px=1./vec2(textureSize(texture0,0));
    return texture(texture0,clamp(uv,px*.5,(viewSize-.5)*px)).rgb;
}
float luma(vec2 uv){
    return dot(sceneColor(uv),vec3(.299,.587,.114));
}

void main(){
    vec2 uv=fragTexCoord;
    vec3 c=sceneColor(uv);
    // FXAA 只处理场景的高反差边缘，HUD 在后续单独绘制。
    if(fxaa!=0){
        vec2 px=1./vec2(textureSize(texture0,0));
        float nw=luma(uv-px),ne=luma(uv+px*vec2(1,-1));
        float sw=luma(uv+px*vec2(-1,1)),se=luma(uv+px);
        float mid=dot(c,vec3(.299,.587,.114));
        float lo=min(mid,min(min(nw,ne),min(sw,se)));
        float hi=max(mid,max(max(nw,ne),max(sw,se)));
        if(hi-lo>max(.04,hi*.125)){
            vec2 dir=vec2(sw+se-nw-ne,nw+sw-ne-se);
            float reduce=max((nw+ne+sw+se)*.03125,.0078125);
            dir=clamp(dir/(min(abs(dir.x),abs(dir.y))+reduce),-8.,8.)*px;
            vec3 a=.5*(sceneColor(uv-dir/6.)+sceneColor(uv+dir/6.));
            vec3 b=.5*a+.25*(sceneColor(uv-dir*.5)+sceneColor(uv+dir*.5));
            float lum=dot(b,vec3(.299,.587,.114));
            c=(lum<lo || lum>hi)?a:b;
        }
    }
    finalColor=vec4(pow(max(c,vec3(0.)),vec3(1./brightness)),1.);
}
