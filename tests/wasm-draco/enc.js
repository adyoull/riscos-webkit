// makes encoded meshes like glTF's: position, normal, uv, colour
const d3=require('draco3d');const fs=require('fs');
(async()=>{const M=await d3.createEncoderModule({});const out={};
function mesh(n){const p=[],nn=[],uv=[],ix=[];for(let y=0;y<=n;y++)for(let x=0;x<=n;x++){const u=x/n,v=y/n,a=u*6.283,b=v*3.1416;const q=[Math.cos(a)*Math.sin(b),Math.cos(b),Math.sin(a)*Math.sin(b)];const r=1+.2*Math.sin(5*a)*Math.sin(4*b);p.push(q[0]*r*3,q[1]*r*2,q[2]*r);nn.push(...q);uv.push(u,v);}
for(let y=0;y<n;y++)for(let x=0;x<n;x++){const i=y*(n+1)+x;ix.push(i,i+1,i+n+1,i+1,i+n+2,i+n+1);}return{p:new Float32Array(p),nn:new Float32Array(nn),uv:new Float32Array(uv),ix:new Uint32Array(ix)};}
for(const [name,n,method,speed] of [['eb7',14,1,7],['eb0',14,1,0],['eb5',30,1,5],['eb3',20,1,3],['seq',14,0,5],['seq10',14,0,10]]){const m=mesh(n);
const e=new M.Encoder(),b=new M.MeshBuilder(),k=new M.Mesh();b.AddFacesToMesh(k,m.ix.length/3,m.ix);const nv=m.p.length/3;
b.AddFloatAttributeToMesh(k,M.POSITION,nv,3,m.p);b.AddFloatAttributeToMesh(k,M.NORMAL,nv,3,m.nn);b.AddFloatAttributeToMesh(k,M.TEX_COORD,nv,2,m.uv);
e.SetEncodingMethod(method?M.MESH_EDGEBREAKER_ENCODING:M.MESH_SEQUENTIAL_ENCODING);e.SetSpeedOptions(speed,speed);e.SetAttributeQuantization(M.POSITION,14);e.SetAttributeQuantization(M.NORMAL,10);e.SetAttributeQuantization(M.TEX_COORD,12);
const a=new M.DracoInt8Array(),l=e.EncodeMeshToDracoBuffer(k,a);const o=Buffer.alloc(l);for(let i=0;i<l;i++)o[i]=a.GetValue(i);out[name]=o.toString('base64');console.log(name,nv,l);}
fs.writeFileSync('meshes.json',JSON.stringify(out));})();
