"use strict";
// One orthographic transform for the GPU, picking, the 2D fallback and overlays.
const bound = (x, lo, hi) => Math.max(lo, Math.min(hi, x));
function unpack(text, type) {
    const bytes = atob(text), a = new Uint8Array(bytes.length);
    for (let i = 0; i < a.length; i++) a[i] = bytes.charCodeAt(i);
    return new type(a.buffer);
}
class Terrain {
    constructor(canvas) {
        this.el = canvas;
        this.gl = canvas.getContext('webgl2', {alpha:true, antialias:true});
        if (!this.gl) this.ctx = canvas.getContext('2d',{willReadFrequently:true});
        this.resize();
        if (this.gl) this.init();
    }
    init() {
        const g = this.gl, p = this.program = g.createProgram();
        function add(type, source) {
            const shader = g.createShader(type);
            g.shaderSource(shader, '#version 300 es\nprecision highp float;\n'+source);
            g.compileShader(shader);
            if (!g.getShaderParameter(shader,g.COMPILE_STATUS)) throw Error(g.getShaderInfoLog(shader));
            g.attachShader(p,shader);
        }
        add(g.VERTEX_SHADER, [
            'layout(location=0) in vec4 node;',
            'layout(location=1) in vec4 corner;',
            'uniform mat3 axes;',
            'uniform vec3 origin, scale;',
            'uniform float pointSize;',
            'uniform vec4 extent, colors;',
            'out vec3 color;',
            'void main(){',
            '  gl_PointSize=pointSize;',
            '  if(abs(node.y-extent.x)>extent.y){gl_Position=vec4(2.,2.,2.,1.);return;}',
            '  vec3 pos=node.xyz-origin+corner.xyz*vec3(extent.z,extent.w,extent.z);',
            '  gl_Position=vec4((pos*axes)*scale,1.);',
            '  float h=clamp((node.y-colors.x)/colors.y,0.,1.);',
            '  color=mix(vec3(.12,.20,.27),vec3(.34,.49,.59),h);',
            '  if(colors.w>0.){',
            '    float r=clamp((node.w-colors.z)/colors.w,0.,1.)*2.;',
            '    color=r<1.?mix(vec3(.14,.42,.44),vec3(.85,.69,.39),r):mix(vec3(.85,.69,.39),vec3(.95,.34,.26),r-1.);',
            '  }',
            '  color*=corner.w;',
            '}'
        ].join('\n'));
        add(g.FRAGMENT_SHADER,'in vec3 color;out vec4 frag;void main(){frag=vec4(color,1.);}');
        g.linkProgram(p);
        if (!g.getProgramParameter(p,g.LINK_STATUS)) throw Error(g.getProgramInfoLog(p));
        g.useProgram(p);
        this.loc = name => g.getUniformLocation(p,name);
        const shape = [], points = [[-1,-1],[1,-1],[1,1],[-1,1]];
        function quad(a,b,c,d,k) {
            for (const i of [a,b,c,a,c,d]) shape.push(points[i%4][0],i>=4?-1:0,points[i%4][1],k);
        }
        quad(0,1,2,3,1);
        for(let i=0;i<4;i++){
            const j=(i+1)%4;
            quad(i,j,j+4,i+4,i%2?.43:.57);
        }
        function buffer(i) {
            const b=g.createBuffer();
            g.bindBuffer(g.ARRAY_BUFFER,b);
            g.enableVertexAttribArray(i);
            g.vertexAttribPointer(i,4,g.FLOAT,false,0,0);
            return b;
        }
        buffer(1);
        g.bufferData(g.ARRAY_BUFFER,new Float32Array(shape),g.STATIC_DRAW);
        this.nodes = buffer(0);
        g.vertexAttribDivisor(0,1);
        g.enable(g.DEPTH_TEST);
    }
    resize() {
        this.w=this.el.clientWidth;
        this.h=this.el.clientHeight;
        this.dpr=Math.min(window.devicePixelRatio||1,2);
        this.lastView=null;
        this.el.width=this.w*this.dpr;
        this.el.height=this.h*this.dpr;
    }
    load(data) {
        this.lastView=null;
        this.map=data;
        this.xyz=unpack(data.xyz, Float32Array);
        this.links=unpack(data.links,Int16Array);
        this.risk=data.risk ? unpack(data.risk,Float32Array) : null;
        delete data.xyz; delete data.links; delete data.risk;
        this.band=Infinity; this.floor=data.mid; this.risky=false;
        if(this.gl){
            const g=this.gl, nodes=new Float32Array(data.n*4);
            for(let i=0;i<data.n;i++){
                nodes.set(this.xyz.subarray(3*i,3*i+3),4*i);
                if(this.risk) nodes[4*i+3]=this.risk[i];
            }
            g.bindBuffer(g.ARRAY_BUFFER,this.nodes);
            g.bufferData(g.ARRAY_BUFFER,nodes,g.STATIC_DRAW);
        }
        this.home();
    }
    home() {
        const {hi,lo,mid}=this.map;
        this.center=[(hi[0]+lo[0])/2,mid,(hi[2]+lo[2])/2];
        const x=hi[0]-lo[0], z=hi[2]-lo[2];
        this.yaw=x>=z?.22:1.36; this.pitch=.91;
        this.scale=.86*Math.min(this.w/(Math.max(x,z)+.22*Math.min(x,z)),
            this.h/(.8*(Math.min(x,z)+.22*Math.max(x,z))+.9*(hi[1]-lo[1])));
        this.scale=bound(this.scale,.04,36);
        this.transform();
    }
    transform() {
        const c=this.c=Math.cos(this.yaw),s=this.s=Math.sin(this.yaw);
        const p=this.p=Math.sin(this.pitch),q=this.q=Math.cos(this.pitch);
        this.axes=[c,0,-s,s*p,-q*1.5,c*p,s*q,p*1.5,c*q];
    }
    project([x,y,z]) {
        x-=this.center[0]; y=(y-this.center[1])*1.5; z-=this.center[2];
        const d=this.s*x+this.c*z;
        return [this.w/2+this.scale*(this.c*x-this.s*z),
                this.h/2+this.scale*(this.p*d-this.q*y),this.q*d+this.p*y];
    }
    pan(dx,dy) {
        this.center[0]-=(dx*this.c+dy*this.s/this.p)/this.scale;
        this.center[2]-=(-dx*this.s+dy*this.c/this.p)/this.scale;
    }
    zoom(f,x=this.w/2,y=this.h/2) {
        const old=this.scale;
        this.scale=bound(old*f,.04,85);
        this.pan((x-this.w/2)*(1-this.scale/old),(y-this.h/2)*(1-this.scale/old));
    }
    point(i) {return [this.xyz[i*3],this.xyz[i*3+1],this.xyz[i*3+2]];}
    visible(y) {return Math.abs(y-this.floor)<=this.band;}
    nearest([x,y,z]) {
        // Match grid.nearest(..., radius=2, height=.8) used for training pairs.
        let id=-1, best=Infinity;
        const data=this.xyz;
        for(let i=0;i<data.length;i+=3){
            const dy=data[i+1]-y;
            if(Math.abs(dy)>.8)continue;
            const d=(data[i]-x)**2+(data[i+2]-z)**2;
            if(d>4||d+dy*dy>=best)continue;
            best=d+dy*dy;id=i/3;
        }
        return id;
    }
    pick(x,y) {
        // First choose the topmost projected tile. Snap to a nearby center in a gap.
        let id=-1, near=-1, best=-Infinity, gap=12;
        const half=this.map.step*this.scale*.5;
        for(let i=0;i<this.map.n;i++){
            if(!this.visible(this.xyz[3*i+1]))continue;
            const [u,v,d]=this.project(this.point(i));
            const a=x-u,b=(y-v)/this.p;
            if(Math.max(Math.abs(this.c*a+this.s*b),Math.abs(this.c*b-this.s*a))<=half && d>best){
                best=d; id=i;
            }
            const dist=Math.hypot(a,y-v);
            if(dist<gap){gap=dist;near=i;}
        }
        return id>=0?id:near;
    }
    draw() {
        const view=[...this.center,this.yaw,this.pitch,this.scale,this.risky,this.band,this.floor].join(',');
        if(view===this.lastView)return;
        this.lastView=view;
        const g=this.gl,{n,step,low,high,mid,riskBounds}=this.map;
        const extent=Math.max(4,high-low), first=mid-extent/2;
        const [lo,hi]=riskBounds||[0,1];
        const half=step*(this.scale*step>9?.488:.501);
        if(!g){
            const ctx=this.ctx,list=[];
            ctx.setTransform(this.dpr,0,0,this.dpr,0,0);
            ctx.clearRect(0,0,this.w,this.h);
            const r=half*this.scale;
            for(let i=0;i<n;i++){
                const pos=this.point(i);
                if(!this.visible(pos[1]))continue;
                const [x,y,d]=this.project(pos);
                if(x<-2*r||x>this.w+2*r||y<-2*r||y>this.h+2*r)continue;
                list.push([d,x,y,i]);
            }
            const a=r*this.c, b=r*this.s;
            for(const [,x,y,i] of list.sort((l,r)=>l[0]-r[0])){
                const t=bound((this.xyz[3*i+1]-first)/extent,0,1);
                ctx.fillStyle=this.risky?'hsl('+(175-170*bound((this.risk[i]-lo)/Math.max(hi-lo,.001),0,1))+' 56% 47%)':
                    'hsl(205 27% '+(19+27*t)+'%)';
                ctx.beginPath();
                for(const [u,v] of [[1,1],[-1,1],[-1,-1],[1,-1]])ctx.lineTo(x+a*u-b*v,y+this.p*(b*u+a*v));
                ctx.fill();
            }
            return;
        }
        g.viewport(0,0,this.el.width,this.el.height);
        g.clear(g.COLOR_BUFFER_BIT|g.DEPTH_BUFFER_BIT);
        g.uniformMatrix3fv(this.loc('axes'),false,this.axes);
        g.uniform3fv(this.loc('origin'),this.center);
        g.uniform3f(this.loc('scale'),2*this.scale/this.w,-2*this.scale/this.h,-.0001);
        g.uniform4f(this.loc('extent'),this.floor,Number.isFinite(this.band)?this.band:1e6,half,.62);
        g.uniform4f(this.loc('colors'),first,extent,lo,this.risky?Math.max(hi-lo,.001):0);
        // Small cells in a whole-map overview cost just one vertex each.
        const pixels=this.scale*step;
        if(pixels<3){
            g.uniform1f(this.loc('pointSize'),Math.max(1,pixels*this.dpr*1.1));
            g.vertexAttribDivisor(0,0);
            g.disableVertexAttribArray(1);
            g.vertexAttrib4f(1,0,0,0,1);
            g.drawArrays(g.POINTS,0,n);
            g.vertexAttribDivisor(0,1);
            g.enableVertexAttribArray(1);
        }else{
            g.drawArraysInstanced(g.TRIANGLES,0,this.pitch===Math.PI/2?6:30,n);
        }
    }
    distance(i,j) {
        const p=this.xyz; i*=3;j*=3;
        return Math.hypot(p[i]-p[j],p[i+1]-p[j+1],p[i+2]-p[j+2]);
    }
    plan(start,end,weight) {
        // A* over directed NAV5 neighbors. Never add a reverse edge to a drop.
        const n=this.map.n, cost=new Float64Array(n).fill(Infinity);
        const back=new Int32Array(n).fill(-1), q=[[0,start,0]];
        cost[start]=0;
        while(q.length){
            const [,i,value]=q[0],last=q.pop();
            if(q.length){
                let k=0;
                while(k*2+1<q.length){
                    let j=k*2+1;
                    if(j+1<q.length&&q[j+1][0]<q[j][0])j++;
                    if(q[j][0]>=last[0])break;
                    q[k]=q[j]; k=j;
                }
                q[k]=last;
            }
            if(i===end){
                const route=[];
                for(let v=i;v>=0;v=back[v])route.push(v);
                return route.reverse();
            }
            if(value>cost[i])continue;
            for(let k=i*8;k<i*8+8;k++){
                if(!this.links[k])continue;
                const j=i+this.links[k];
                const d=value+this.distance(i,j)*(1+(weight&&this.risk?weight*this.risk[j]:0));
                if(d>=cost[j])continue;
                cost[j]=d; back[j]=i;
                const f=d+this.distance(j,end);
                let b=q.length;
                while(b&&q[(b-1)>>1][0]>f){
                    q[b]=q[(b-1)>>1]; b=(b-1)>>1;
                }
                q[b]=[f,j,d];
            }
        }
        return [];
    }
}
