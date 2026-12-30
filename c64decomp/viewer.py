"""Eigenstaendige HTML-Seite, um Zeichen, Sprites und Bitmaps im Speicher zu suchen."""
from __future__ import annotations

import base64
import html
import json

from .gfx import PALETTE

PAGE = r"""<!DOCTYPE html>
<html lang="de"><head><meta charset="utf-8"><title>Grafik: __TITLE__</title>
<style>
body{font:14px system-ui,sans-serif;margin:0;display:flex;height:100vh;background:#1c1f24;color:#e4e6ea}
form{width:250px;padding:16px;box-sizing:border-box;overflow:auto;background:#262a31;flex:none}
label{display:block;margin:0 0 10px}input,select,button{width:100%;box-sizing:border-box;font:inherit;padding:4px;
background:#1c1f24;color:inherit;border:1px solid #59606c;border-radius:4px}input[type=range]{padding:0}
main{flex:1;overflow:auto;padding:16px}canvas{image-rendering:pixelated;background:#000}
h1{font-size:15px;margin:0 0 12px;overflow-wrap:anywhere}p{color:#aeb4bf;font-size:12px}
#pal{display:flex;flex-wrap:wrap;margin:0 0 10px}#pal i{width:20px;height:20px}
</style></head><body>
<form onsubmit="return false"><h1>__TITLE__</h1>
<label>Adresse (hex)<input id="off" value="0"></label>
<label>Position<input id="pos" type="range" min="0" step="1" value="0"></label>
<label>Art<select id="kind"><option value="s">Sprites 24×21</option><option value="c">Zeichen 8×8</option><option value="b">Bitmap (Kacheln in Leserichtung)</option></select></label>
<label>Spalten<input id="w" type="number" min="1" max="64" value="8"></label>
<label>Reihen<input id="h" type="number" min="1" max="64" value="8"></label>
<label><input id="m" type="checkbox" style="width:auto"> Mehrfarbig</label>
<label>Farben: Hintergrund, 01, 10 oder gesetzt, 11</label><div id="pal"></div>
<label>Zoom<input id="z" type="number" min="1" max="8" value="2"></label>
<button id="save" type="button">PNG speichern</button>
<p>Tasten (außerhalb der Felder): Pfeil auf/ab = eine Reihe, Bild auf/ab = eine Seite, Pfeil links/rechts = 1 Byte. Klick auf eine Farbe: nächste Farbe.</p>
<p id="cmd"></p></form><main><canvas id="c"></canvas></main>
<script>
const D=Uint8Array.from(atob("__DATA__"),c=>c.charCodeAt(0)),P=__PALS__,col=[0,11,1,15];
const $=i=>document.getElementById(i),num=(i,a,b)=>Math.min(b,Math.max(a,parseInt($(i).value)||a));
$("pos").max=D.length-1;let off=__START__;
const form=()=>$("kind").value=="s"?[3,21,64]:[1,8,8];
function draw(){
 const [bw,bh,size]=form(),cols=num("w",1,64),rows=num("h",1,64),gap=$("kind").value=="b"?0:1,m=$("m").checked,c=$("c");
 const pw=bw*8+gap,ph=bh+gap;c.width=cols*pw;c.height=rows*ph;c.style.width=c.width*num("z",1,8)+"px";
 const g=c.getContext("2d"),im=g.createImageData(c.width,c.height);
 for(let o=0;o<im.data.length;o+=4){im.data[o]=60;im.data[o+1]=66;im.data[o+2]=120;im.data[o+3]=255}
 for(let i=0;i<cols*rows;i++)for(let y=0;y<bh;y++)for(let x=0;x<bw*8;x++){
  const v=D[off+i*size+y*bw+(x>>3)]||0,k=x&7,n=m?v>>(6-(k&6))&3:(v>>(7-k)&1)*2,q=P[col[n]];
  const o=(((i/cols|0)*ph+y)*c.width+i%cols*pw+x)*4;im.data[o]=q[0];im.data[o+1]=q[1];im.data[o+2]=q[2]}
 g.putImageData(im,0,0);
 $("pal").innerHTML=col.map((n,i)=>`<i data-i="${i}" style="background:rgb(${P[n]})"></i>`).join("");
 $("cmd").textContent=`c64decomp gfx DATEI --at 0x${off.toString(16)} --art ${$("kind").value=="s"?"sprites":"zeichen"} --count ${cols*rows}`+(m?" --multi":"")+" -o ORDNER";
}
function go(n){off=Math.max(0,Math.min(D.length-1,n));$("off").value=off.toString(16);$("pos").value=off;draw()}
$("off").onchange=()=>go(parseInt($("off").value,16)||0);$("pos").oninput=()=>go(+$("pos").value);
["w","h","m","z"].forEach(i=>$(i).oninput=draw);
$("kind").oninput=()=>{$("w").value={s:8,c:32,b:40}[$("kind").value];$("h").value={s:8,c:16,b:25}[$("kind").value];draw()};
$("pal").onclick=e=>{const i=e.target.dataset.i;if(i!=null){col[i]=(col[i]+1)%16;draw()}};
$("save").onclick=()=>{const a=document.createElement("a");a.href=$("c").toDataURL();a.download="grafik_"+off.toString(16)+".png";a.click()};
addEventListener("keydown",e=>{if(/INPUT|SELECT/.test(e.target.tagName))return;
 const row=num("w",1,64)*form()[2],n={ArrowDown:row,ArrowUp:-row,PageDown:row*num("h",1,64),PageUp:-row*num("h",1,64),ArrowRight:1,ArrowLeft:-1}[e.key];
 if(n){go(off+n);e.preventDefault()}});
go(off);
</script></body></html>
"""


def build(mem: bytes, title: str, start: int = 0) -> str:
    colors = [[c >> 16, c >> 8 & 255, c & 255] for c in PALETTE]
    # DATA zuletzt ersetzen, damit nichts in den Nutzdaten ersetzt wird
    return (PAGE.replace("__TITLE__", html.escape(title)).replace("__START__", str(start)).replace("__PALS__", json.dumps(colors))
            .replace("__DATA__", base64.b64encode(mem).decode()))
