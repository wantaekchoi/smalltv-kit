#include "web_page.h"
#include "features_gen.h"   // FACES_*: the built-in faces (tools/features.py, face_rotate.h kFaces)
#include "ui_tokens.h"     // UI_PAGE_VARS (tools/tokens.py)

// Shared by every page (sendPage, portal.cpp): the colour roles, type steps and spacing of docs/reference/design-tokens.ko.md
// (UI_PAGE_VARS, generated), light or dark as the phone asks. Controls are 44 px tall for a finger.
const char kPageHead[] PROGMEM =
"<!DOCTYPE html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><style>" UI_PAGE_VARS
R"CSS(body{margin:0 auto;max-width:30em;padding:0 var(--ui-s4);font:var(--ui-text)/1.5 system-ui,sans-serif;word-break:keep-all;background:var(--ui-bg);color:var(--ui-fg)}
h1{font-size:var(--ui-text-l);margin:var(--ui-s5) 0 var(--ui-s2)}h2{font-size:var(--ui-text);margin:var(--ui-s5) 0 0;padding-top:var(--ui-s4);border-top:1px solid var(--ui-line)}
label{display:block;margin:var(--ui-s4) 0 var(--ui-s1)}small,.n{display:block;margin-top:var(--ui-s1);font-size:var(--ui-text-s);color:var(--ui-muted)}
input,select,button{font:inherit;color:inherit;min-height:44px;box-sizing:border-box;padding:0 var(--ui-s3);border:1px solid var(--ui-line);border-radius:8px;background:var(--ui-raised)}
input,select{width:100%}input[type=range]{padding:0;border:0;background:none;accent-color:var(--ui-accent)}input[type=file]{padding:var(--ui-s2)}
button{margin:var(--ui-s2) var(--ui-s2) 0 0;cursor:pointer}button[aria-pressed=true]{border-color:var(--ui-accent);color:var(--ui-accent)}
.p{background:var(--ui-accent);border-color:var(--ui-accent);color:var(--ui-on-accent);font-weight:600}button:disabled{opacity:.5}
.r{display:flex;gap:var(--ui-s2);align-items:center}.r input{flex:1;min-width:0}
.bar{position:sticky;bottom:0;display:flex;gap:var(--ui-s3);align-items:center;padding:var(--ui-s3) 0;background:var(--ui-bg)}.bar button{margin:0}
b{display:block;font-weight:400;font-size:var(--ui-text-s);color:var(--ui-err)}a{color:var(--ui-accent)}
.c{display:flex;flex-wrap:wrap;gap:0 var(--ui-s4)}.c label{display:flex;align-items:center;gap:var(--ui-s2);margin:0;min-height:44px}.c input{width:20px;height:20px;min-height:0;margin:0;accent-color:var(--ui-accent)}
.w{border:1px solid var(--ui-warn);border-radius:8px;padding:0 var(--ui-s4);margin-top:var(--ui-s4)}:focus-visible{outline:2px solid var(--ui-accent);outline-offset:2px}
</style>)CSS";

void sendPage(ESP8266WebServer& s, const char* page, const char* then) {
  s.setContentLength(CONTENT_LENGTH_UNKNOWN);
  s.send(200, "text/html", "");
  s.sendContent_P(kPageHead);
  s.sendContent_P(page);
  if (then) s.sendContent_P(then);
}

// Face buttons PUT one of the built-in screen files (T5 Ruling 3); the JSON comes from the same files the
// generated face table does, so the page cannot drift from the firmware's faces. The current face is the pressed one.
// Brightness is shown as a percent in 5% steps on a log scale, as the eye sees it: L[p/5] is 0, then 1 (5%) to 255
// (100%): one level a step up to 40%, about a third brighter a step above (a stored level reads as the nearest step)
// and night hours as HH:00 times; the API keeps its 0-255 and 0-23 integers.
// 화면 자동 전환 (rotate_min) and its face checkboxes (rotate_faces: all checked is sent as "" = every face, the last
// one cannot be unchecked; they come checked and disabled until /api/state fills them, so a tap while it loads or after
// it failed cannot save a smaller set), 시각 표시 (h12), 테마 (theme) and the brightness sliders save on change; the rest with 저장.
// Only fields whose value differs from what /api/state gave are sent; an error from the API is shown
// next to its field (night_from and night_to share "night"). The save bar (button and message) stays in view.
const char kSettingsPage[] PROGMEM =
R"HTML(<title>SmallTV 설정</title>
<h1>SmallTV 설정</h1>
<h2>보여 줄 화면</h2>
<small>지금 화면: <strong id=f></strong></small>)HTML" FACES_BUTTONS FACES_NOTES R"HTML(
<label for=rotate_min>화면 자동으로 넘기기</label><select id=rotate_min><option value=0>끔<option value=255>30초마다<option value=1>1분마다<option value=5>5분마다<option value=10>10분마다<option value=30>30분마다</select><b id=e_rotate_min></b>
<div class=c role=group aria-label='자동으로 넘길 화면'>)HTML" FACES_CHECKS R"HTML(</div><input type=hidden id=rotate_faces><b id=e_rotate_faces></b>
<small>체크한 화면이 이 순서로 나와요. 하나만 체크하면 그 화면만 나와요. 비행기 화면이 떠 있을 때와 밤 시간에는 넘어가지 않아요. 끄면 위에서 고른 화면만 나와요.</small>
<label for=h12>시각 표시</label><select id=h12><option value=0>24시간 (13:05)<option value=1>12시간 (1:05)</select><b id=e_h12></b>
<label for=theme>화면 색</label><select id=theme><option value=0>자동 (낮에는 밝게, 밤에는 어둡게)<option value=1>어두움<option value=2>밝음</select><b id=e_theme></b>
<small>해파리·오로라·불꽃·레니아는 늘 어둡게 나와요.</small>
<form onsubmit="return save()">
<h2>밝기</h2>
<label for=bri>평소 밝기 <output id=o_bri></output></label><input type=range id=bri min=0 max=100 step=5><b id=e_bri></b>
<label for=night_bri>밤 밝기 <output id=o_night_bri></output></label><input type=range id=night_bri min=0 max=100 step=5><b id=e_night_bri></b>
<label for=night_from>밤 시간</label>
<div class=r><input type=time id=night_from step=3600 required> 부터 <input type=time id=night_to step=3600 required aria-label='밤 시간 끝'> 까지</div><b id=e_night></b>
<h2>위치와 시간대</h2>
<small>날씨와 비행기를 찾는 기준이에요.</small>
<label for=tzs>시간대</label><select id=tzs><option value=KST-9>대한민국<option value=JST-9>일본<option value=CST-8>중국·대만<option value=UTC0>세계 표준시<option value=GMT0BST,M3.5.0/1,M10.5.0>영국<option value=CET-1CEST,M3.5.0,M10.5.0/3>유럽 중부<option value=EST5EDT,M3.2.0,M11.1.0>미국 동부<option value=PST8PDT,M3.2.0,M11.1.0>미국 서부<option value=x>직접 입력 (고급)</select>
<input id=tz maxlength=47 required hidden aria-label='시간대 직접 입력 (예: KST-9)'><b id=e_tz></b>
<label for=lat>위도</label><input type=number id=lat min=-90 max=90 step=any inputmode=decimal required><b id=e_lat></b>
<label for=lon>경도</label><input type=number id=lon min=-180 max=180 step=any inputmode=decimal required><b id=e_lon></b>
<div class=bar><button class=p>저장</button><span id=m role=status></span></div></form>
<p class=n><a href=/update>펌웨어 업데이트</a>
<script>
var F={)HTML" FACES_JS R"HTML(},N={)HTML" FACES_NAMES R"HTML(},O={},
K=['bri','night_bri','night_from','night_to','tz','lat','lon','rotate_min','h12','theme','rotate_faces'],T={},L=[0];
for(var i=0;i<20;i++)L.push(Math.max(L[i]+1,Math.round(Math.pow(255,i/19))));
function $(i){return document.getElementById(i)}
function tzv(){var s=$('tzs');s.value=$('tz').value;if(s.value!==$('tz').value)s.value='x';$('tz').hidden=s.value!='x'}
function say(t){$('m').textContent=t}
function api(m,u,b){return fetch(u,{method:m,headers:{'X-SmallTV':'1'},body:b}).then(function(r){
return r.json().then(function(j){j.ok=r.ok;return j})})}
function out(k){var o=$('o_'+k);if(o)o.textContent=$(k).value+(k=='bri'||k=='night_bri'?($(k).value=='0'?'% = 꺼짐':'%'):'%')}
function fill(s){K.forEach(function(k){var v=s[k];if(k=='lat'||k=='lon')v=v/1e6;
if(k=='bri'||k=='night_bri'){for(var i=0,n=0;i<21;i++)if(Math.abs(L[i]-v)<Math.abs(L[n]-v))n=i;v=n*5}
if(k=='night_from'||k=='night_to')v=(v<10?'0':'')+v+':00';
$(k).value=v;O[k]=$(k).value;out(k)});tzv();var a=(s.rotate_faces||'').split(',');
for(var k in F){$('rf_'+k).checked=!s.rotate_faces||a.indexOf(k)>=0;$('rf_'+k).disabled=false}}
function val(k){var v=$(k).value;if(v==='')return v;if(k=='lat'||k=='lon')return Math.round(v*1e6);
if(k=='bri'||k=='night_bri')return L[v/5];return k=='night_from'||k=='night_to'?parseInt(v,10):v}
function save(){var p=new URLSearchParams,n=0;
document.querySelectorAll('b').forEach(function(e){e.textContent=''});
K.forEach(function(k){if($(k).value!==O[k]){p.set(k,val(k));n++}});
if(!n){say('바뀐 것이 없어요');return false}
api('POST','/api/settings',p).then(function(j){
if(j.ok){K.forEach(function(k){O[k]=$(k).value});say(j.saved?'저장했어요':'바뀐 것이 없어요')}
else{var e=$('e_'+j.error);if(e){e.textContent='값을 확인해 주세요';say('')}else say('저장하지 못했어요')}
}).catch(function(){say('기기가 답하지 않아요')});return false}
function one(k){clearTimeout(T[k]);T[k]=setTimeout(function(){var v=$(k).value;if(v===O[k])return;
var p=new URLSearchParams;p.set(k,val(k));api('POST','/api/settings',p).then(function(j){
if(j.ok){O[k]=v;say('저장했어요')}else say('저장하지 못했어요')}).catch(function(){say('기기가 답하지 않아요')})},400)}
function now(k){$('f').textContent=N[k]||'직접 만든 화면';document.querySelectorAll('button[onclick]').forEach(function(b){
b.setAttribute('aria-pressed',b.getAttribute('onclick')=="face('"+k+"')")})}
function face(k){api('PUT','/api/screen',F[k]).then(function(j){if(j.ok)now(k);say(j.ok?'화면을 바꿨어요':'화면을 바꾸지 못했어요')})
.catch(function(){say('기기가 답하지 않아요')})}
fetch('/api/screen').then(function(r){return r.text()}).then(function(t){t=t.trim();var m='';
for(var k in F)if(F[k]===t)m=k;now(m)}).catch(function(){});
['bri','night_bri'].forEach(function(k){$(k).oninput=function(){out(k)};$(k).onchange=function(){one(k)}});
$('rotate_min').onchange=function(){one('rotate_min')};
for(var k in F)$('rf_'+k).onchange=function(){var v=[];for(var k in F)if($('rf_'+k).checked)v.push(k);
if(!v.length){this.checked=true;say('화면을 하나는 남겨 두세요');return}
$('rotate_faces').value=v.length==Object.keys(F).length?'':v.join(',');one('rotate_faces')};$('h12').onchange=function(){one('h12')};$('theme').onchange=function(){one('theme')};
fetch('/api/state').then(function(r){return r.json()}).then(fill).catch(function(){say('기기가 답하지 않아요')});
$('tzs').onchange=function(){if(this.value!='x')$('tz').value=this.value;$('tz').hidden=this.value!='x'};
</script>
)HTML";

// GET /update in normal mode: a browser form for the same POST /update lan-update.sh sends (ADR-0010).
// The user picks firmware.bin and the firmware.manifest tools/make_manifest.py wrote next to it (line 1
// the manifest, line 2 the board); fetch() adds X-SmallTV, X-Manifest and X-Board, which a plain form
// cannot. A file whose board is not the device's /api/diag board is not sent. The device checks again.
// Like lan-update.sh: a 4xx is a refusal (show /api/diag again); anything else (200, 5xx, no answer:
// the device may restart before its 200 arrives) polls /api/diag every 3 s for up to 90 s and
// compares fw_seq with the manifest seq (bytes 8-11, little-endian) and the fw_seq before.
// An inline onsubmit sees the form's controls by id as names (test/page/form_scope.mjs): a button id=go
// made `go` the button there, so the handler threw and the browser sent the form as a GET.
const char kUpdatePage[] PROGMEM =
R"HTML(<p class=n>지금 펌웨어 번호 <span id=s>?</span> · 이 기기 종류 <strong id=b>?</strong> · 고른 파일의 기기 종류 <strong id=fb>-</strong>
<form onsubmit="return go()">
<label for=bin>firmware.bin</label><input type=file id=bin accept=.bin required>
<label for=man>firmware.manifest</label><input type=file id=man accept=.manifest required>
<div class=bar><button id=send class=p>올리기</button><span id=m role=status></span></div></form>
<p><small id=r></small>
<script>
var S0,B0,E={seq:'기기에 같거나 더 새 펌웨어가 있어요',hash:'firmware.bin 이 firmware.manifest 와 짝이 아니에요',size:'firmware.bin 의 크기가 firmware.manifest 와 달라요',
host:'기기 IP 나 smalltv-xxxx.local 주소로 이 페이지를 여세요',header:'헤더가 없어요',board:'다른 기기의 펌웨어예요'};
function $(i){return document.getElementById(i)}
function say(t){$('m').textContent=t}
function diag(){return fetch('/api/diag',{signal:AbortSignal.timeout(3000)}).then(function(r){return r.json()})}
function show(d){$('s').textContent=d.fw_seq+' (마지막 결과 '+d.upd_last+')';$('b').textContent=d.board;return d}
function mseq(m){var b=atob(m);if(b.length!=52)throw 0;
return(b.charCodeAt(8)|b.charCodeAt(9)<<8|b.charCodeAt(10)<<16|b.charCodeAt(11)<<24)>>>0}
function go(){var f=$('bin').files[0],g=$('man').files[0];if(!f||!g){say('두 파일을 모두 고르세요');return false}
g.text().then(function(t){var l=t.trim().split(/\s+/),m=l[0],fb=l[1]||'',n;try{n=mseq(m)}catch(e){say('firmware.manifest 파일이 아니에요');return}
$('fb').textContent=fb||'없음';if(fb!==B0){say('다른 기기의 펌웨어예요: 이 기기는 '+(B0||'?')+', 파일은 '+(fb||'기기 종류 없음')+'. 이 기기 env 로 다시 만드세요');return}
$('send').disabled=true;$('r').textContent='';say('올리는 중 (번호 '+S0+' → '+n+'). 전원을 끄지 마세요');
var b=new FormData;b.append('firmware',f,'firmware.bin');
return fetch('/update',{method:'POST',headers:{'X-SmallTV':'1','X-Manifest':m,'X-Board':fb},body:b}).then(function(r){
return r.text().then(function(t){$('r').textContent='기기 답: '+r.status+' '+t;var j={};try{j=JSON.parse(t)}catch(e){}
if(r.status>=400&&r.status<500){say('거절: '+(E[j.error]||j.error||r.status));$('send').disabled=false;return diag().then(show,function(){})}
wait(n)})}).catch(function(){wait(n)})});return false}
function wait(n){var t=0;say('설치 중일 수 있어요. 전원을 끄지 마세요 (최대 90초 기다림)');
(function p(){setTimeout(function(){t+=3;diag().then(function(d){show(d);$('send').disabled=false;
say(d.fw_seq==n?'설치했어요 (펌웨어 번호 '+n+')':d.fw_seq==S0?'설치되지 않았어요. 예전 펌웨어가 돌고 있어요':'예상하지 못한 펌웨어 번호 '+d.fw_seq)},
function(){if(t<90)p();else say('90초 동안 답이 없어요. 아직 복사 중일 수 있으니 몇 분 더 전원을 두고 /api/diag 를 확인하세요')})},3000)})()}
diag().then(function(d){S0=d.fw_seq;B0=d.board;show(d)},function(){say('기기가 답하지 않아요')});
</script>
)HTML";

// Before kUpdatePage on the ESP8266 boards (src/net/lan_update.cpp): the way back is recovery mode.
const char kUpdateWarn[] PROGMEM =
R"HTML(<title>SmallTV 펌웨어 업데이트</title>
<h1>펌웨어 업데이트</h1>
<div class=w><p><strong>올리는 동안 전원을 끄지 마세요.</strong> 실패해서 기기가 켜지지 않으면 전원을 빠르게 세 번 껐다 켜세요. 와이파이 <code>SmallTV-Recovery</code> 가 뜨고 화면에 접속 QR 이 나와요. 거기 접속해 <code>192.168.4.1/update</code> 에 알려진 좋은 <code>firmware.bin</code> 을 올리세요.
<p lang=en><strong>Do not cut the power while uploading.</strong> If it fails: power-cycle 3 times quickly; the access point <code>SmallTV-Recovery</code> starts and the screen shows its QR. Join it and upload a known-good <code>firmware.bin</code> at <code>192.168.4.1/update</code>.
<p><small>서명하지 않은 업데이트예요. 직접 빌드한 파일만 올리세요. / Unsigned: upload only images you built.</small></div>
)HTML";
