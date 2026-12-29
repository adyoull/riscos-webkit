// decode one mesh; returns a text result with hashes
function b64(s){var b=atob(s),a=new Uint8Array(b.length);for(var i=0;i<a.length;i++)a[i]=b.charCodeAt(i);return a;}
function h32(a){var h=0x811c9dc5|0;for(var i=0;i<a.length;i++){h^=a[i];h=Math.imul(h,16777619);}return (h>>>0).toString(16);}
function newDecoder(bytes,extra){return new Promise(function(ok,bad){var c={onModuleLoaded:function(m){ok(m);},instantiateWasm:function(im,cb){if(extra)for(var k in extra)im.a[k]=extra[k];WebAssembly.instantiate(bytes,im).then(function(r){cb(r.instance);},bad);return{};}};DracoDecoderModule(c);});}
function decode(M,data){var d=new M.Decoder(),b=new M.DecoderBuffer();b.Init(new Int8Array(data.buffer),data.length);
 var t=d.GetEncodedGeometryType(b),g=new M.Mesh(),s=d.DecodeBufferToMesh(b,g);
 if(!s.ok())return 'type '+t+': '+s.error_msg();
 var r='points '+g.num_points()+' faces '+g.num_faces();
 for(var i=0;i<g.num_attributes();i++){var at=d.GetAttribute(g,i),n=g.num_points()*at.num_components(),sz=n*4,p=M._malloc(sz);d.GetAttributeDataArrayForAllPoints(g,at,M.DT_FLOAT32,sz,p);r+=' a'+i+' '+h32(new Uint8Array(M.HEAPF32.buffer,p,sz));M._free(p);}
 var n=g.num_faces()*3,p=M._malloc(n*4);d.GetTrianglesUInt32Array(g,n*4,p);r+=' ix '+h32(new Uint8Array(M.HEAPF32.buffer,p,n*4));M._free(p);return r;}

var T=new Int32Array(6000000),Tn=0;var tracer={log_execution:function(i){if(Tn<T.length)T[Tn++]=i;}};
function blocks(){var o=[];for(var i=0;i<Tn;i+=1024){var h=17;for(var j=i;j<i+1024&&j<Tn;j++)h=(Math.imul(h,31)+T[j])|0;o.push(h);}return o;}
