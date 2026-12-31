// Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
// RegExpBuiltinExec's own loop: V8's scan for u and v tries places between the halves of a pair
(function(){var orig=RegExp.prototype.exec,cache=new Map();
RegExp.prototype.exec=function(s){s=String(s);if(this.sticky||!(this.unicode||this.unicodeSets))return orig.call(this,s);
var g=this.global,q=g?Math.trunc(Number(this.lastIndex))||0:0;if(q<0)q=0;if(q>s.length){this.lastIndex=0;return null}
var tr=function(i){return i>0&&i<s.length&&(s.charCodeAt(i)&0xfc00)==0xdc00&&(s.charCodeAt(i-1)&0xfc00)==0xd800};if(tr(q))q++;
var k=this.flags+"/"+this.source,c=cache.get(k);if(!c)cache.set(k,c=new RegExp(this.source,this.flags+"y"));
for(;q<=s.length;q+=tr(q+1)?2:1){c.lastIndex=q;var m=orig.call(c,s);if(m){if(g)this.lastIndex=c.lastIndex;return m}}
if(g)this.lastIndex=0;return null}
// V8's slow paths step by one after an empty match when the flag is v
var esc=function(r){return r.unicodeSets};
var adv=function(s,i){return i+1<s.length&&(s.charCodeAt(i)&0xfc00)==0xd800&&(s.charCodeAt(i+1)&0xfc00)==0xdc00?i+2:i+1};
var all=function(re,s){var out=[],m;re.lastIndex=0;while((m=re.exec(s))){out.push(m);if(!re.global)break;if(m[0]==="")re.lastIndex=adv(s,re.lastIndex)}return out};
var oR=String.prototype.replace,oM=String.prototype.match,oA=String.prototype.matchAll,oS=String.prototype.split;
var isV=function(r){return r instanceof RegExp&&r.unicodeSets};
String.prototype.replace=function(re,w){if(!isV(re)||w!=="<$&>")return oR.call(this,re,w);var s=String(this),o="",p=0;all(re,s).forEach(function(m){if(m.index>=p){o+=s.slice(p,m.index)+"<"+m[0]+">";p=m.index+m[0].length}});return o+s.slice(p)};
String.prototype.match=function(re){if(!isV(re)||!re.global)return oM.call(this,re);var a=all(re,String(this)).map(function(m){return m[0]});return a.length?a:null};
String.prototype.matchAll=function(re){if(!isV(re))return oA.call(this,re);var c=new RegExp(re.source,re.flags),s=String(this),l=re.lastIndex,out=[],m;c.lastIndex=l;while((m=c.exec(s))){out.push(m);if(!c.global)break;if(m[0]==="")c.lastIndex=adv(s,c.lastIndex)}return out};
String.prototype.split=function(re,n){if(!isV(re)||n!==undefined)return oS.call(this,re,n);var s=String(this),c=new RegExp(re.source,re.flags.includes("y")?re.flags:re.flags+"y"),A=[],p=0,q=0;if(!s.length)return c.exec(s)?[]:[s];while(q<s.length){c.lastIndex=q;var m=c.exec(s),e;if(!m||(e=Math.min(c.lastIndex,s.length))===p)q=adv(s,q);else{A.push(s.slice(p,q));p=e;for(var i=1;i<m.length;i++)A.push(m[i]);q=p}}A.push(s.slice(p));return A};
})();
