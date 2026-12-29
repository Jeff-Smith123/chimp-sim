"""See the forest floor's paint from any place, without Unreal.

    python tools/floor_preview.py out.png X,HEIGHT,Z YAW,PITCH [--fov 65] [--bare] [--flat]

Runs the text of FloorHerbs.inl in a browser (WebGL) over the baked terrain.
Position as in forest_preview.py. --bare leaves the plants out, --flat gives the
plain colour of the floor for forest_preview.py --floor. The rest of the floor
is a stand-in, so judge the pattern here and the colour in the game.
Needs playwright and tools/valley.py's output.
"""
import argparse
import base64
import io
import re
import struct
import sys
import zlib
from pathlib import Path

import cv2
import numpy as np
from playwright.sync_api import sync_playwright

root = Path(__file__).resolve().parents[1]
baked = root/'unreal/Intermediate/Valley'

common = """#version 300 es
precision highp float; precision highp sampler2D;
#define float2 vec2
#define float3 vec3
#define float4 vec4
#define lerp mix
#define frac fract
#define saturate(x) clamp(x,0.,1.)
#define Texture2DSampleLevel(t,s,u,m) textureLod(t,u,m)
uniform sampler2D Sheet,LandMap,ContactMap,Leaves,Mud,Dry,HeightMap;
uniform vec3 Eye,Ahead,Side,Up; uniform vec2 Size; uniform float Lens,Bare,Flat;
out vec4 Out;
float ground(vec2 p){ // Unreal cm to height in cm, bilinear as the mesh
    vec2 g=(vec2(-p.y,p.x)*.01+192.)/1.5; vec2 i=floor(g),t=g-i; ivec2 c=ivec2(i);
    #define H(a,b) texelFetch(HeightMap,clamp(c+ivec2(a,b),ivec2(0),ivec2(256)),0).r
    return 100.*mix(mix(H(0,0),H(1,0),t.x),mix(H(0,1),H(1,1),t.x),t.y); }
vec3 lin(vec3 c){ return pow(c,vec3(2.2)); }
vec4 herbs(vec4 Point,vec4 Eye,vec4 Land,vec4 Contacts,vec4 Path,vec3 Mixes,vec3 Pool){
"""
rest = """
}
void main(){
    vec2 s=(gl_FragCoord.xy/Size*2.-1.)*vec2(1.,Size.y/Size.x)*Lens;
    vec3 ray=normalize(Ahead+Side*s.x+Up*s.y); float t=0.,step1=20.; bool hit=false;
    for(int i=0;i<900;++i){ vec3 p=Eye+ray*t; float d=p.z-ground(p.xy); if(d<0.){hit=true;break;} step1=clamp(d*.4,2.,150.); t+=step1; if(t>16000.) break; }
    if(hit){ float lo=t-step1,hi=t; for(int i=0;i<12;++i){ float m=(lo+hi)*.5; vec3 p=Eye+ray*m; if(p.z<ground(p.xy)) hi=m; else lo=m; } t=hi; }
    vec3 air=vec3(.50,.60,.55); vec3 c=air;
    if(hit){
        vec3 P=Eye+ray*t; vec2 u=P.xy*.01; vec2 m=vec2(-u.y,u.x);
        vec4 land=textureLod(LandMap,(m*(7./1.5)+1024.5)/2048.,0.), con=texture(ContactMap,m/384.+.5);
        float foot=t*.0008/sqrt(max(.12,-ray.z)); float lod=max(0.,log2(foot*.0047*2048.));
        vec3 a=lin(textureLod(Leaves,vec2(u.x*.47+u.y*.19,u.y*.47-u.x*.19),lod).rgb),b=lin(textureLod(Mud,u*.39,lod).rgb);
        float n=sin(u.x*.91+sin(u.y*1.4))+sin(u.y*1.87+sin(u.x*2.4))+sin(dot(u,vec2(.27,.51)))*1.3;
        vec3 base=mix(b*vec3(.78,.74,.69),a*1.18,smoothstep(-2.3,.5,n));
        base=mix(vec3(dot(base,vec3(.33,.45,.22))),base,.62)*vec3(.36,.325,.276)*con.r*2.1;
        vec2 e=vec2(75.,0.); vec3 N=normalize(vec3(ground(P.xy-e)-ground(P.xy+e),ground(P.xy-e.yx)-ground(P.xy+e.yx),150.));
        vec4 h=Bare>.5?vec4(0.,0.,0.,1.):herbs(vec4(P,1.),vec4(Eye,1.),land,con,vec4(0.),vec3(0.,0.,clamp((.92-N.z)*3.,0.,1.)),vec3(0.));
        c=base*h.a+h.rgb;
        if(Flat<.5){
            float sun=smoothstep(.5,1.6,sin(u.x*.5+sin(u.y*.37))+sin(u.y*.61+1.3*sin(u.x*.29))+.4*sin(u.x*2.1-u.y*1.7));
            c*=vec3(2.1,2.35,2.2)+sun*vec3(9.,7.9,5.9)*max(0.,dot(N,normalize(vec3(-.22,.82,.53))));
            c=mix(air,c,exp(-t/3600.));
        }
    }
    Out=vec4(pow(c/(Flat>.5?1.:(1.+.18*c.g)),vec3(1./2.2)),1.);
}"""


def heights(path):
    """The terrain, 257 by 257 in metres."""
    stream = io.BytesIO(zlib.decompress(path.read_bytes()[4:]))
    stream.read(4)
    block = lambda: stream.read(struct.unpack('<I', stream.read(4))[0])
    block()
    return np.frombuffer(block(), '<f4').reshape(257, 257)


def shader():
    text = (root/'unreal/Source/Primal/FloorHerbs.inl').read_text()
    code = re.search(r'TEXT\(R"\((.*?)\)"\)', text, re.S).group(1)
    return common+re.sub(r'\[(branch|unroll)\]', '', code)+rest


def picture(path, big=2048):
    image = cv2.imread(str(path), cv2.IMREAD_UNCHANGED)
    if max(image.shape) > big: image = cv2.resize(image, (big, big), interpolation=cv2.INTER_AREA)
    return 'data:image/png;base64,'+base64.b64encode(cv2.imencode('.png', image)[1]).decode()


page_code = """async a=>{
 const c=document.createElement('canvas'); c.width=a.w; c.height=a.h; const g=c.getContext('webgl2',{preserveDrawingBuffer:true,alpha:false});
 const p=g.createProgram(); for(const [k,s] of [[g.VERTEX_SHADER,'#version 300 es\\nvoid main(){vec2 p=vec2(gl_VertexID%2,gl_VertexID/2)*4.-1.;gl_Position=vec4(p,0,1);}'],[g.FRAGMENT_SHADER,a.shader]]){
  const o=g.createShader(k); g.shaderSource(o,s); g.compileShader(o); if(!g.getShaderParameter(o,g.COMPILE_STATUS)) return 'ERROR '+g.getShaderInfoLog(o); g.attachShader(p,o);} g.linkProgram(p); g.useProgram(p);
 let n=0; for(const [name,url,srgb] of a.maps){ const i=new Image(); i.src=url; await i.decode(); const b=await createImageBitmap(i,{premultiplyAlpha:'none',colorSpaceConversion:'none'});
  g.activeTexture(g.TEXTURE0+n); g.bindTexture(g.TEXTURE_2D,g.createTexture()); g.texImage2D(g.TEXTURE_2D,0,srgb?g.SRGB8_ALPHA8:g.RGBA8,g.RGBA,g.UNSIGNED_BYTE,b); g.generateMipmap(g.TEXTURE_2D); g.texParameteri(g.TEXTURE_2D,g.TEXTURE_MIN_FILTER,g.LINEAR_MIPMAP_LINEAR); g.uniform1i(g.getUniformLocation(p,name),n++); }
 g.activeTexture(g.TEXTURE0+n); g.bindTexture(g.TEXTURE_2D,g.createTexture()); g.texImage2D(g.TEXTURE_2D,0,g.R32F,257,257,0,g.RED,g.FLOAT,new Float32Array(a.height)); for(const k of [g.TEXTURE_MIN_FILTER,g.TEXTURE_MAG_FILTER]) g.texParameteri(g.TEXTURE_2D,k,g.NEAREST); g.uniform1i(g.getUniformLocation(p,'HeightMap'),n);
 for(const [k,v] of Object.entries(a.set)) g['uniform'+v.length+'fv'](g.getUniformLocation(p,k),v);
 g.viewport(0,0,a.w,a.h); g.drawArrays(g.TRIANGLES,0,3); return c.toDataURL('image/png'); }"""


def render(jobs, folder=baked):
    """Each job: out path, eye (source metres, height absolute), yaw, pitch, fov, bare, flat, size."""
    H = heights(folder/'scene.bin')
    forest = root/'assets/forest'
    maps = [['Sheet', picture(folder/'Herbs.png'), True], ['LandMap', picture(folder/'Land.png'), False], ['ContactMap', picture(folder/'Contacts.png', 4096), False],
            ['Leaves', picture(forest/'forest_leaves_03_Diffuse.jpg'), False], ['Mud', picture(forest/'brown_mud_leaves_01_Diffuse.jpg'), False]]
    with sync_playwright() as play:
        browser = play.chromium.launch(args=['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'])
        for out, (x, y, z), yaw, pitch, fov, bare, flat, (w, h) in jobs:
            tab = browser.new_page()
            yaw, pitch = np.radians([yaw, pitch])
            # Source X, Y up, Z is Unreal's -Y, Z, X.
            turn = lambda v: [float(v[2]), float(-v[0]), float(v[1])]
            ahead = np.array([np.sin(yaw)*np.cos(pitch), np.sin(pitch), np.cos(yaw)*np.cos(pitch)])
            # On the right of the view, as in forest_preview.py.
            side = np.array([-np.cos(yaw), 0, np.sin(yaw)])
            up = np.cross(side, ahead)
            values = {'Eye': [100*v for v in turn((x, y, z))], 'Ahead': turn(ahead), 'Side': turn(side), 'Up': turn(up),
                      'Size': [w, h], 'Lens': [float(np.tan(np.radians(fov)/2))], 'Bare': [float(bare)], 'Flat': [float(flat)]}
            got = tab.evaluate(page_code, dict(w=w, h=h, shader=shader(), maps=maps, height=H.ravel().tolist(), set=values))
            if got.startswith('ERROR'): sys.exit(got)
            Path(out).write_bytes(base64.b64decode(got.split(',')[1]))
            print(out, flush=True)
            tab.close()
        browser.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('out'), parser.add_argument('at'), parser.add_argument('look')
    parser.add_argument('--fov', type=float, default=65)
    parser.add_argument('--size', default='1280x720')
    parser.add_argument('--bare', action='store_true')
    parser.add_argument('--flat', action='store_true')
    args = parser.parse_args()
    x, up, z = map(float, args.at.split(','))
    yaw, pitch = map(float, args.look.split(','))
    H = heights(baked/'scene.bin')
    up += H[int(round(z/1.5+128)), int(round(x/1.5+128))]
    render([(args.out, (x, up, z), yaw, pitch, args.fov, args.bare, args.flat, tuple(map(int, args.size.split('x'))))])


if __name__ == '__main__':
    main()
