// p4_fichiers_page.h - SD card explorer page (served by port 8080, in flash)
#pragma once
#include <pgmspace.h>

static const char PAGE_FICHIERS[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="fr"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Fichiers SD</title>
<style>
:root{--f:#0f1726;--p:#18233a;--p2:#202d48;--l:#2c3b5c;--t:#e8eefb;--t2:#98a6c4;--c:#38bdf8;--a:#f59e0b;--r:#ef4444;--v:#22c55e}
*{box-sizing:border-box}body{margin:0;background:var(--f);color:var(--t);font:14px system-ui,Segoe UI,Roboto,sans-serif;height:100vh;display:flex;flex-direction:column}
button{background:var(--p2);color:var(--t);border:1px solid var(--l);border-radius:8px;padding:6px 10px;font:inherit;cursor:pointer;display:inline-flex;gap:6px;align-items:center}
button:hover:not(:disabled){border-color:var(--c)}button:disabled{opacity:.4;cursor:default}button.on{background:var(--c);color:#06121f;border-color:var(--c)}
#haut{display:flex;align-items:center;gap:10px;padding:8px 12px;background:var(--p);border-bottom:1px solid var(--l);flex-wrap:wrap}
#haut h1{font-size:16px;margin:0 8px 0 0;font-weight:600}
.lang button{padding:4px 8px}
#prot{display:flex;gap:6px;align-items:center;padding:4px 10px;border-radius:8px;border:1px solid var(--v);color:var(--v)}#prot.off{border-color:var(--a);color:var(--a)}
#cmd{display:flex;gap:6px;padding:8px 12px;flex-wrap:wrap;border-bottom:1px solid var(--l)}
.sep{width:1px;background:var(--l);margin:0 4px}
#adr{display:flex;gap:6px;padding:6px 12px;align-items:center;border-bottom:1px solid var(--l)}
#fil{flex:1;background:var(--p);border:1px solid var(--l);border-radius:8px;padding:6px 10px;display:flex;gap:4px;flex-wrap:wrap;min-height:32px}
#fil span{cursor:pointer;color:var(--c)}#fil span:hover{text-decoration:underline}
#corps{flex:1;display:flex;min-height:0}
#arbre{width:240px;overflow:auto;border-right:1px solid var(--l);padding:6px 0;background:#121b2d}
.nd{padding:4px 6px;cursor:pointer;white-space:nowrap;border-radius:6px;margin:0 6px;display:flex;align-items:center;gap:4px}
.nd:hover{background:var(--p2)}.nd.sel{background:#1e3a5f}.tg{width:14px;color:var(--t2);display:inline-block;text-align:center}
#liste{flex:1;overflow:auto;position:relative}
table{width:100%;border-collapse:collapse}th{position:sticky;top:0;background:var(--p);text-align:left;font-weight:500;color:var(--t2);padding:6px 8px;border-bottom:1px solid var(--l);cursor:pointer}
td{padding:5px 8px;border-bottom:1px solid #1a2640;white-space:nowrap}tr.sel td{background:#1e3a5f}tr:hover td{background:#18263f}tr.sel:hover td{background:#23467a}
td.n{max-width:420px;overflow:hidden;text-overflow:ellipsis}.ic{width:18px;display:inline-block}
#bas{padding:6px 12px;color:var(--t2);background:var(--p);border-top:1px solid var(--l);display:flex;gap:16px;flex-wrap:wrap}
#menu{position:fixed;display:none;background:var(--p);border:1px solid var(--l);border-radius:10px;padding:4px;z-index:9;min-width:180px;box-shadow:0 8px 24px #0008}
#menu div{padding:7px 12px;border-radius:6px;cursor:pointer}#menu div:hover{background:var(--p2)}#menu div.x{opacity:.4;pointer-events:none}
#msg{position:fixed;bottom:44px;left:50%;transform:translateX(-50%);background:var(--p2);border:1px solid var(--c);padding:8px 14px;border-radius:10px;display:none;z-index:10}
#depot{position:absolute;inset:0;border:3px dashed var(--c);background:#38bdf822;display:none;align-items:center;justify-content:center;font-size:18px}
.vide{padding:30px;text-align:center;color:var(--t2)}
@media(max-width:700px){#arbre{display:none}td.m,th.m,td.ty,th.ty{display:none}}
</style></head><body>
<div id="haut"><h1 data-t>Fichiers de la carte SD</h1>
<span class="lang"><button id="lfr" onclick="langue('fr')">&#127467;&#127479; FR</button><button id="len" onclick="langue('en')">&#127468;&#127463; EN</button></span>
<label id="prot"><input type="checkbox" id="protc" checked onchange="protection()"> <span id="protl"></span></label>
<span style="flex:1"></span><span id="libre" style="color:var(--t2)"></span></div>
<div id="cmd">
<button onclick="nouveau()" id="bNouv">&#128193;+ <span data-t>Nouveau dossier</span></button>
<button onclick="$('env').click()" id="bEnv">&#11014; <span data-t>Envoyer</span></button><input type="file" id="env" multiple style="display:none" onchange="envoyer(this.files)">
<span class="sep"></span>
<button onclick="presse('couper')" id="bCou">&#9986; <span data-t>Couper</span></button>
<button onclick="presse('copier')" id="bCop">&#10697; <span data-t>Copier</span></button>
<button onclick="coller()" id="bCol">&#128203; <span data-t>Coller</span></button>
<button onclick="renommer()" id="bRen">&#9998; <span data-t>Renommer</span></button>
<button onclick="supprimer()" id="bSup">&#128465; <span data-t>Supprimer</span></button>
<span class="sep"></span>
<button onclick="telecharger()" id="bTel">&#11015; <span data-t>Télécharger</span></button>
<button onclick="annuler()" id="bAnn">&#8630; <span data-t>Annuler</span></button>
<span id="cmdCorb" style="display:none;gap:6px"><span class="sep"></span>
<button onclick="restaurer()" id="bRes">&#8634; <span data-t>Restaurer</span></button>
<button onclick="detruire()" id="bDet">&#10006; <span data-t>Supprimer définitivement</span></button>
<button onclick="vider()" id="bVid">&#128465; <span data-t>Vider la corbeille</span></button></span>
</div>
<div id="adr"><button onclick="arriere()" title="">&#8592;</button><button onclick="monter()">&#8593;</button><div id="fil"></div><button onclick="ouvrir(D)">&#10227;</button></div>
<div id="corps"><div id="arbre"></div><div id="liste"><table><thead id="th"></thead><tbody id="tb"></tbody></table><div id="depot" data-t>Lâche les fichiers ici pour les envoyer</div></div></div>
<div id="bas"><span id="sNb"></span><span id="sSel"></span><span id="sPp"></span></div>
<div id="menu"></div><div id="msg"></div>
<script>
const $=i=>document.getElementById(i);
const EN={"Fichiers de la carte SD":"SD card files","Nouveau dossier":"New folder","Envoyer":"Upload","Couper":"Cut","Copier":"Copy","Coller":"Paste","Renommer":"Rename","Supprimer":"Delete","Télécharger":"Download","Annuler":"Undo","Restaurer":"Restore","Supprimer définitivement":"Delete permanently","Vider la corbeille":"Empty recycle bin","Lâche les fichiers ici pour les envoyer":"Drop files here to upload",
"Protection contre la suppression":"Delete protection","Protection désactivée : Supprimer envoie à la corbeille":"Protection off: Delete moves to the recycle bin","Carte SD":"SD card","Corbeille":"Recycle bin","Nom":"Name","Modifié":"Modified","Type":"Type","Taille":"Size","Emplacement d'origine":"Original location","Dossier":"Folder","Fichier":"File",
"élément(s)":"item(s)","sélectionné(s)":"selected","Presse-papiers":"Clipboard","copie":"copy","déplacement":"move","Dossier vide":"Empty folder","La corbeille est vide":"The recycle bin is empty","Nom du nouveau dossier :":"New folder name:","Nouveau nom :":"New name:","Ouvrir":"Open",
"Protection active : décoche la case pour supprimer":"Protection is on: untick the box to delete","Supprimer (vers la corbeille) ?":"Delete (to the recycle bin)?","Supprimer définitivement ? Impossible à annuler.":"Delete permanently? This cannot be undone.","Vider la corbeille ? Impossible à annuler.":"Empty the recycle bin? This cannot be undone.",
"Rien à annuler":"Nothing to undo","Annulé":"Undone","Envoi":"Uploading","Envoyé":"Uploaded","Erreur":"Error","Collé":"Pasted","Supprimé : restaurable depuis la corbeille":"Deleted: can be restored from the recycle bin","Restauré":"Restored","Corbeille vidée":"Recycle bin emptied","Pas de carte SD":"No SD card","Chargement…":"Loading…","libres":"free"};
let L=(new URLSearchParams(location.search).get('l')||localStorage.getItem('kiwi_l')||'fr');
const t=s=>L=='en'&&EN[s]?EN[s]:s;
let D='/',H=[],E=[],SEL=new Set(),ANC=-1,PP=null,PILE=[],CORB=false,TRI='n',INV=false,OUV=new Set(['/']);
function langue(l){L=l;localStorage.setItem('kiwi_l',l);document.documentElement.lang=l;textes();rendre();arbre();}
function textes(){document.querySelectorAll('[data-t]').forEach(e=>{if(!e.dataset.fr)e.dataset.fr=e.textContent;e.textContent=t(e.dataset.fr)});$('lfr').className=L=='fr'?'on':'';$('len').className=L=='en'?'on':'';protection(true);document.title=t('Fichiers de la carte SD');}
function protection(q){const p=$('protc').checked;$('prot').className=p?'':'off';$('protl').textContent=p?t('Protection contre la suppression'):t('Protection désactivée : Supprimer envoie à la corbeille');if(!q)etat();}
function msg(s,e){const m=$('msg');m.textContent=s;m.style.borderColor=e?'var(--r)':'var(--c)';m.style.display='block';clearTimeout(msg.t);msg.t=setTimeout(()=>m.style.display='none',3500);}
function taille(o){if(o<1024)return o+(L=='en'?' B':' o');const u=L=='en'?['KB','MB','GB']:['Ko','Mo','Go'];let i=-1;do{o/=1024;i++}while(o>=1024&&i<2);return o.toFixed(o<10?1:0)+' '+u[i];}
function date(s){if(!s||s<1e8)return'';return new Date(s*1000).toLocaleString(L=='en'?'en-GB':'fr-FR',{dateStyle:'short',timeStyle:'short'});}
function joindre(d,n){return d=='/'?'/'+n:d+'/'+n}
function parent(p){const i=p.lastIndexOf('/');return i>0?p.slice(0,i):'/'}
function base(p){return p.slice(p.lastIndexOf('/')+1)}
function ext(n){const i=n.lastIndexOf('.');return i>0?n.slice(i+1).toUpperCase():''}
function icone(e){if(e.t)return'&#128193;';const x=ext(e.n||e.id);return /JPG|JPEG|PNG|BMP/.test(x)?'&#128444;':/WAV|MP3/.test(x)?'&#127925;':/TXT|CSV|LOG|JSON/.test(x)?'&#128196;':'&#128462;'}
async function api(u,o){const r=await fetch(u,o);const x=await r.text();if(!r.ok)throw new Error(x||r.status);return x}
function op(p){const f=new URLSearchParams(p);return api('/api/sd/op',{method:'POST',body:f})}
async function ouvrir(d,pas){if(!pas&&d!=D)H.push(D);CORB=d=='/Corbeille';D=d;SEL.clear();ANC=-1;$('tb').innerHTML='<tr><td class="vide" colspan=4>'+t('Chargement…')+'</td></tr>';
 try{if(CORB){const j=JSON.parse(await api('/api/sd/corbeille'));E=j.e;}else{const j=JSON.parse(await api('/api/sd/liste?d='+encodeURIComponent(d)));E=j.e;if(d=='/')E=E.filter(e=>!(e.t&&e.n=='Corbeille'));$('libre').textContent=L=='en'?String(j.libre).replace(/ Go libres sur /,' GB free of ').replace(/ Go/g,' GB').replace(/ Mo/g,' MB'):j.libre}}catch(e){E=[];msg(t('Erreur')+' : '+e.message,1)}
 let p='/';OUV.add('/');d.split('/').filter(x=>x).forEach(x=>{p=joindre(p,x);OUV.add(p)});rendre();arbre();}
function trier(){const k=TRI;E.sort((a,b)=>(b.t-a.t)||((k=='s'?a.s-b.s:k=='m'?a.m-b.m:(a.n||a.id).localeCompare(b.n||b.id,undefined,{numeric:true,sensitivity:'base'}))*(INV?-1:1)))}
function rendre(){trier();const th=CORB?['n:Nom','o:Emplacement d\'origine','m:Modifié','s:Taille']:['n:Nom','m:Modifié','ty:Type','s:Taille'];
 $('th').innerHTML='<tr>'+th.map(x=>{const[k,n]=x.split(':');return'<th class="'+k+'" onclick="triPar(\''+k+'\')">'+t(n)+(TRI==k?(INV?' ▼':' ▲'):'')+'</th>'}).join('')+'</tr>';
 if(!E.length){$('tb').innerHTML='<tr><td class="vide" colspan=4>'+t(CORB?'La corbeille est vide':'Dossier vide')+'</td></tr>'}
 else $('tb').innerHTML=E.map((e,i)=>'<tr data-i="'+i+'" class="'+(SEL.has(i)?'sel':'')+'"><td class="n"><span class="ic">'+icone(e)+'</span> '+esc(CORB?e.id.slice(10):e.n)+'</td>'+(CORB?'<td>'+esc(e.o||'')+'</td>':'')+'<td class="m">'+date(e.m)+'</td>'+(CORB?'':'<td class="ty">'+(e.t?t('Dossier'):(ext(e.n)||t('Fichier')))+'</td>')+'<td>'+(e.t?'':taille(e.s))+'</td></tr>').join('');
 const f=$('fil');f.innerHTML='';const s=document.createElement('span');s.textContent=CORB?'🗑 '+t('Corbeille'):'💾 '+t('Carte SD');s.onclick=()=>ouvrir(CORB?'/Corbeille':'/');f.appendChild(s);
 if(!CORB){let p='/';D.split('/').filter(x=>x).forEach(x=>{p=joindre(p,x);f.appendChild(document.createTextNode(' › '));const a=document.createElement('span');a.textContent=x;const q=p;a.onclick=()=>ouvrir(q);f.appendChild(a)})}
 etat();}
function esc(s){return String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
function triPar(k){if(TRI==k)INV=!INV;else{TRI=k;INV=false}SEL.clear();rendre()}
function choisis(){return[...SEL].map(i=>E[i]).filter(Boolean)}
function chemin(e){return CORB?joindre('/Corbeille',e.id):joindre(D,e.n)}
function etat(){const n=SEL.size,p=$('protc').checked,c=CORB;
 $('bNouv').disabled=c;$('bEnv').disabled=c;$('bCou').disabled=c||!n;$('bCop').disabled=c||!n;$('bCol').disabled=c||!PP;$('bRen').disabled=c||n!=1;$('bSup').disabled=c||!n||p;$('bTel').disabled=n!=1||choisis()[0].t;$('bAnn').disabled=!PILE.length;
 $('cmdCorb').style.display=c?'inline-flex':'none';$('bRes').disabled=!n;$('bDet').disabled=!n||p;$('bVid').disabled=!E.length||p;
 $('sNb').textContent=E.length+' '+t('élément(s)');$('sSel').textContent=n?n+' '+t('sélectionné(s)'):'';$('sPp').textContent=PP?t('Presse-papiers')+' : '+PP.items.length+' ('+t(PP.mode=='copier'?'copie':'déplacement')+')':'';}
// selection : clic, Ctrl, Maj ; double clic = ouvrir
$('tb').addEventListener('click',ev=>{const tr=ev.target.closest('tr[data-i]');if(!tr)return;const i=+tr.dataset.i;
 if(ev.shiftKey&&ANC>=0){SEL.clear();for(let k=Math.min(ANC,i);k<=Math.max(ANC,i);k++)SEL.add(k)}else if(ev.ctrlKey||ev.metaKey||matchMedia('(pointer:coarse)').matches){SEL.has(i)?SEL.delete(i):SEL.add(i);ANC=i}else{SEL.clear();SEL.add(i);ANC=i}rendreSel()});
$('tb').addEventListener('dblclick',ev=>{const tr=ev.target.closest('tr[data-i]');if(tr)entrer(E[+tr.dataset.i])});
$('liste').addEventListener('click',ev=>{if(!ev.target.closest('tr')){SEL.clear();rendreSel()}});
function rendreSel(){document.querySelectorAll('#tb tr[data-i]').forEach(r=>r.classList.toggle('sel',SEL.has(+r.dataset.i)));etat()}
function entrer(e){if(CORB)return;if(e.t)ouvrir(joindre(D,e.n));else window.open('/api/sd/fichier?p='+encodeURIComponent(joindre(D,e.n)),'_blank')}
function arriere(){if(H.length)ouvrir(H.pop(),true)}
function monter(){if(CORB)ouvrir('/');else if(D!='/')ouvrir(parent(D))}
// right-click menu
$('liste').addEventListener('contextmenu',ev=>{ev.preventDefault();const tr=ev.target.closest('tr[data-i]');if(tr){const i=+tr.dataset.i;if(!SEL.has(i)){SEL.clear();SEL.add(i);ANC=i;rendreSel()}}
 const n=SEL.size,p=$('protc').checked,m=$('menu');const it=CORB?[['Restaurer',restaurer,!n],['Supprimer définitivement',detruire,!n||p]]:
 [['Ouvrir',()=>entrer(choisis()[0]),n!=1],['Couper',()=>presse('couper'),!n],['Copier',()=>presse('copier'),!n],['Coller',coller,!PP],['Renommer',renommer,n!=1],['Supprimer',supprimer,!n||p],['Télécharger',telecharger,n!=1||choisis()[0].t],['Nouveau dossier',nouveau,false]];
 m.innerHTML='';it.forEach(([l,f,x])=>{const d=document.createElement('div');d.textContent=t(l);if(x)d.className='x';d.onclick=()=>{m.style.display='none';f()};m.appendChild(d)});
 m.style.left=Math.min(ev.clientX,innerWidth-200)+'px';m.style.top=Math.min(ev.clientY,innerHeight-300)+'px';m.style.display='block'});
document.addEventListener('click',ev=>{if(!ev.target.closest('#menu'))$('menu').style.display='none'});
// clavier : Ctrl+C / X / V / Z, F2, Suppr, Entree, Retour arriere
document.addEventListener('keydown',ev=>{if(ev.target.tagName=='INPUT')return;const c=ev.ctrlKey||ev.metaKey;
 if(c&&ev.key=='c')presse('copier');else if(c&&ev.key=='x')presse('couper');else if(c&&ev.key=='v')coller();else if(c&&ev.key=='z')annuler();
 else if(c&&ev.key=='a'){ev.preventDefault();E.forEach((e,i)=>SEL.add(i));rendreSel()}else if(ev.key=='F2')renommer();else if(ev.key=='Delete')supprimer();
 else if(ev.key=='Enter'&&SEL.size==1)entrer(choisis()[0]);else if(ev.key=='Backspace')monter();else return;ev.preventDefault()});
// operations
function presse(mode){if(CORB||!SEL.size)return;PP={mode,items:choisis().map(chemin)};msg(t('Presse-papiers')+' : '+PP.items.length);etat()}
async function coller(){if(!PP||CORB)return;let n=0;for(const a of PP.items){try{const p=await op({op:PP.mode=='copier'?'copier':'deplacer',a,b:D});n++;PILE.push(PP.mode=='copier'?{k:'copie',p}:{k:'dep',a:p,b:parent(a)})}catch(e){msg(t('Erreur')+' : '+e.message,1)}}
 if(PP.mode=='couper')PP=null;if(n)msg(t('Collé')+' : '+n);ouvrir(D,true)}
async function nouveau(){if(CORB)return;const n=prompt(t('Nom du nouveau dossier :'),t('Nouveau dossier'));if(!n)return;try{const p=await op({op:'mkdir',a:D,b:n.trim()});PILE.push({k:'copie',p});ouvrir(D,true)}catch(e){msg(t('Erreur')+' : '+e.message,1)}}
async function renommer(){if(CORB||SEL.size!=1)return;const e=choisis()[0];const n=prompt(t('Nouveau nom :'),e.n);if(!n||n==e.n)return;try{const p=await op({op:'renommer',a:joindre(D,e.n),b:n.trim()});PILE.push({k:'ren',a:p,b:e.n});ouvrir(D,true)}catch(x){msg(t('Erreur')+' : '+x.message,1)}}
async function supprimer(){if(CORB||!SEL.size)return;if($('protc').checked){msg(t('Protection active : décoche la case pour supprimer'),1);return}
 if(!confirm(t('Supprimer (vers la corbeille) ?')+'\n'+choisis().map(e=>e.n).join('\n')))return;
 for(const e of choisis()){try{const id=await op({op:'supprimer',a:joindre(D,e.n)});PILE.push({k:'sup',id})}catch(x){msg(t('Erreur')+' : '+x.message,1)}}msg(t('Supprimé : restaurable depuis la corbeille'));ouvrir(D,true)}
function telecharger(){const e=choisis()[0];if(!e||e.t)return;location.href='/api/sd/fichier?dl=1&p='+encodeURIComponent(chemin(e))}
async function restaurer(){for(const e of choisis()){try{await op({op:'restaurer',a:joindre('/Corbeille',e.id)})}catch(x){msg(t('Erreur')+' : '+x.message,1)}}msg(t('Restauré'));ouvrir(D,true)}
async function detruire(){if($('protc').checked){msg(t('Protection active : décoche la case pour supprimer'),1);return}if(!confirm(t('Supprimer définitivement ? Impossible à annuler.')))return;
 for(const e of choisis()){try{await op({op:'detruire',a:joindre('/Corbeille',e.id),confirme:1})}catch(x){msg(t('Erreur')+' : '+x.message,1)}}PILE=PILE.filter(u=>u.k!='sup');ouvrir(D,true)}
async function vider(){if($('protc').checked){msg(t('Protection active : décoche la case pour supprimer'),1);return}if(!confirm(t('Vider la corbeille ? Impossible à annuler.')))return;
 try{await op({op:'vider',confirme:1});PILE=PILE.filter(u=>u.k!='sup');msg(t('Corbeille vidée'))}catch(x){msg(t('Erreur')+' : '+x.message,1)}ouvrir(D,true)}
async function annuler(){const u=PILE.pop();if(!u){msg(t('Rien à annuler'));return}
 try{if(u.k=='sup')await op({op:'restaurer',a:joindre('/Corbeille',u.id)});else if(u.k=='ren')await op({op:'renommer',a:u.a,b:u.b});
 else if(u.k=='dep')await op({op:'deplacer',a:u.a,b:u.b});else if(u.k=='copie')await op({op:'supprimer',a:u.p});msg(t('Annulé'))}catch(x){msg(t('Erreur')+' : '+x.message,1)}ouvrir(D,true)}
async function envoyer(fs){if(CORB||!fs||!fs.length)return;let n=0;for(const f of fs){msg(t('Envoi')+' : '+f.name+' ('+taille(f.size)+')');const fd=new FormData();fd.append('f',f,f.name);
 try{await api('/api/sd/envoi?d='+encodeURIComponent(D),{method:'POST',body:fd});n++}catch(x){msg(t('Erreur')+' : '+f.name+' : '+x.message,1)}}$('env').value='';if(n)msg(t('Envoyé')+' : '+n);ouvrir(D,true)}
// drag and drop of files from the computer
['dragenter','dragover'].forEach(k=>$('liste').addEventListener(k,ev=>{if(CORB||!ev.dataTransfer.types.includes('Files'))return;ev.preventDefault();$('depot').style.display='flex'}));
['dragleave','drop'].forEach(k=>$('liste').addEventListener(k,ev=>{$('depot').style.display='none';if(k=='drop'&&!CORB){ev.preventDefault();envoyer(ev.dataTransfer.files)}}));
// folder tree (folders only, opened on demand)
const SOUS={};
async function sous(p){if(SOUS[p])return SOUS[p];try{const j=JSON.parse(await api('/api/sd/liste?d='+encodeURIComponent(p)));SOUS[p]=j.e.filter(e=>e.t&&e.n!='Corbeille').map(e=>e.n).sort((a,b)=>a.localeCompare(b,undefined,{sensitivity:'base'}))}catch(e){SOUS[p]=[]}return SOUS[p]}
async function arbre(){const a=$('arbre');const h=[];async function nd(p,nom,niv,ic){const o=OUV.has(p);h.push('<div class="nd'+(!CORB&&p==D?' sel':'')+'" style="padding-left:'+(6+niv*14)+'px" data-p="'+esc(p)+'"><span class="tg" data-tg="'+esc(p)+'">'+(o?'▾':'▸')+'</span>'+ic+' '+esc(nom)+'</div>');
 if(o)for(const s of await sous(p))await nd(joindre(p,s),s,niv+1,'&#128193;')}
 await nd('/',t('Carte SD'),0,'&#128190;');h.push('<div class="nd'+(CORB?' sel':'')+'" data-p="/Corbeille"><span class="tg"></span>&#128465; '+t('Corbeille')+'</div>');a.innerHTML=h.join('')}
$('arbre').addEventListener('click',ev=>{const g=ev.target.closest('[data-tg]');if(g){const p=g.dataset.tg;OUV.has(p)?OUV.delete(p):OUV.add(p);delete SOUS[p];arbre();return}const n=ev.target.closest('.nd');if(n)ouvrir(n.dataset.p)});
textes();ouvrir('/',true);
</script></body></html>)HTML";
